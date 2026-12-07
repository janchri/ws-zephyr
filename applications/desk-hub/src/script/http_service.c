/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "http_service.h"
#include "http_client.h"
#include "script_memory.h"

#include <errno.h>
#include <ctype.h>
#include <lauxlib.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/kernel.h>

#define HTTP_URL_MAX    512
#define HTTP_BODY_MAX   (32 * 1024)
#define HTTP_TIMEOUT_MS 15000

enum request_state {
	REQUEST_IDLE,
	REQUEST_RUNNING,
	REQUEST_DONE
};

static K_MUTEX_DEFINE(request_lock);
static enum request_state state;
static uint32_t request_id;
static char request_host[HTTP_URL_MAX];
static char request_path[HTTP_URL_MAX];
static char response_body[HTTP_BODY_MAX + 1] SCRIPT_RAM;
static char json_string_buffer[HTTP_BODY_MAX] SCRIPT_RAM;
static size_t response_length;
static int response_status;
static int response_error;
static K_THREAD_STACK_DEFINE(request_stack, 6144);
static struct k_thread request_thread;

struct json_parser {
	const char *pos;
	const char *end;
	unsigned depth;
};

static void json_space(struct json_parser *p)
{
	while (p->pos < p->end &&
	       (*p->pos == ' ' || *p->pos == '\n' || *p->pos == '\r' || *p->pos == '\t')) {
		p->pos++;
	}
}

static int json_hex(char c)
{
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'a' && c <= 'f') {
		return c - 'a' + 10;
	}
	if (c >= 'A' && c <= 'F') {
		return c - 'A' + 10;
	}
	return -1;
}

static int json_string(struct json_parser *p, lua_State *L)
{
	if (p->pos == p->end || *p->pos++ != '"') {
		return -EINVAL;
	}
	char *out = json_string_buffer;
	size_t used = 0;
	while (p->pos < p->end && *p->pos != '"') {
		unsigned char c = *p->pos++;
		if (c == '\\') {
			if (p->pos == p->end) {
				return -EINVAL;
			}
			c = *p->pos++;
			switch (c) {
			case '"':
			case '\\':
			case '/':
				break;
			case 'b':
				c = '\b';
				break;
			case 'f':
				c = '\f';
				break;
			case 'n':
				c = '\n';
				break;
			case 'r':
				c = '\r';
				break;
			case 't':
				c = '\t';
				break;
			case 'u': {
				if (p->end - p->pos < 4) {
					return -EINVAL;
				}
				unsigned cp = 0;
				for (int i = 0; i < 4; i++) {
					int h = json_hex(*p->pos++);
					if (h < 0) {
						return -EINVAL;
					}
					cp = cp * 16 + h;
				}
				if (cp >= 0xd800 && cp <= 0xdfff) {
					cp = '?';
				}
				if (cp < 0x80) {
					if (used + 1 > HTTP_BODY_MAX) {
						return -E2BIG;
					}
					out[used++] = cp;
				} else if (cp < 0x800) {
					if (used + 2 > HTTP_BODY_MAX) {
						return -E2BIG;
					}
					out[used++] = 0xc0 | (cp >> 6);
					out[used++] = 0x80 | (cp & 0x3f);
				} else {
					if (used + 3 > HTTP_BODY_MAX) {
						return -E2BIG;
					}
					out[used++] = 0xe0 | (cp >> 12);
					out[used++] = 0x80 | ((cp >> 6) & 0x3f);
					out[used++] = 0x80 | (cp & 0x3f);
				}
				continue;
			}
			default:
				return -EINVAL;
			}
		}
		if (used == HTTP_BODY_MAX) {
			return -E2BIG;
		}
		out[used++] = c;
	}
	if (p->pos == p->end) {
		return -EINVAL;
	}
	p->pos++;
	lua_pushlstring(L, out, used);
	return 0;
}

static int json_value(struct json_parser *p, lua_State *L)
{
	json_space(p);
	if (p->pos == p->end || p->depth >= 16) {
		return -EINVAL;
	}
	if (*p->pos == '"') {
		return json_string(p, L);
	}
	if (*p->pos == '{' || *p->pos == '[') {
		bool object = *p->pos++ == '{';
		char close = object ? '}' : ']';
		int table = lua_gettop(L) + 1;
		lua_newtable(L);
		p->depth++;
		json_space(p);
		lua_Integer index = 1;
		while (p->pos < p->end && *p->pos != close) {
			if (object) {
				if (json_string(p, L)) {
					goto invalid;
				}
				json_space(p);
				if (p->pos == p->end || *p->pos++ != ':') {
					goto invalid;
				}
				json_space(p);
			}
			if (json_value(p, L)) {
				goto invalid;
			}
			if (object) {
				lua_rawset(L, table);
			} else {
				lua_rawseti(L, table, index++);
			}
			json_space(p);
			if (p->pos < p->end && *p->pos == ',') {
				p->pos++;
				json_space(p);
				if (p->pos == p->end || *p->pos == close) {
					goto invalid;
				}
			} else {
				break;
			}
		}
		if (p->pos == p->end || *p->pos++ != close) {
			goto invalid;
		}
		p->depth--;
		return 0;
invalid:
		return -EINVAL;
	}
	if (p->end - p->pos >= 4 && !memcmp(p->pos, "true", 4)) {
		p->pos += 4;
		lua_pushboolean(L, true);
		return 0;
	}
	if (p->end - p->pos >= 5 && !memcmp(p->pos, "false", 5)) {
		p->pos += 5;
		lua_pushboolean(L, false);
		return 0;
	}
	if (p->end - p->pos >= 4 && !memcmp(p->pos, "null", 4)) {
		p->pos += 4;
		lua_pushnil(L);
		return 0;
	}
	char number[64];
	const char *start = p->pos;
	while (p->pos < p->end && strchr("-+0123456789.eE", *p->pos)) {
		p->pos++;
	}
	size_t n = p->pos - start;
	if (n == 0 || n >= sizeof(number)) {
		return -EINVAL;
	}
	memcpy(number, start, n);
	number[n] = 0;
	char *end;
	if (!strchr(number, '.') && !strchr(number, 'e') && !strchr(number, 'E')) {
		errno = 0;
		long long integer = strtoll(number, &end, 10);
		if (*end || errno == ERANGE) {
			return -EINVAL;
		}
		lua_pushinteger(L, (lua_Integer)integer);
		return 0;
	}
	double value = strtod(number, &end);
	if (*end) {
		return -EINVAL;
	}
	lua_pushnumber(L, value);
	return 0;
}

static int json_fail(lua_State *L, bool recoverable, const char *message)
{
	if (recoverable) {
		lua_pushnil(L);
		lua_pushstring(L, message);
		return 2;
	}
	return luaL_error(L, "%s", message);
}

static int json_decode(lua_State *L)
{
	size_t length;
	const char *source = luaL_checklstring(L, 1, &length);
	bool recoverable = lua_toboolean(L, 2);
	if (length > HTTP_BODY_MAX) {
		if (recoverable) {
			lua_pushnil(L);
			lua_pushfstring(L, "JSON exceeds %d bytes", HTTP_BODY_MAX);
			return 2;
		}
		return luaL_error(L, "JSON exceeds %d bytes", HTTP_BODY_MAX);
	}
	struct json_parser parser = {.pos = source, .end = source + length};
	int base = lua_gettop(L);
	if (json_value(&parser, L)) {
		lua_settop(L, base);
		return json_fail(L, recoverable, "invalid or deeply nested JSON");
	}
	json_space(&parser);
	if (parser.pos != parser.end) {
		lua_settop(L, base);
		return json_fail(L, recoverable, "trailing data after JSON");
	}
	return 1;
}

static void request_worker(void *a, void *b, void *c)
{
	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);
	int status = 0;
	size_t length = 0;
	int error =
		desk_hub_http_client_get(request_host, request_path, HTTP_TIMEOUT_MS, response_body,
					 sizeof(response_body), &length, &status);
	k_mutex_lock(&request_lock, K_FOREVER);
	response_error = error;
	response_status = status;
	response_length = length;
	state = REQUEST_DONE;
	k_mutex_unlock(&request_lock);
}

static int http_get(lua_State *L)
{
	size_t length;
	const char *url = luaL_checklstring(L, 1, &length);
	const char prefix[] = "https://";
	if (length <= sizeof(prefix) - 1 || length >= HTTP_URL_MAX ||
	    memcmp(url, prefix, sizeof(prefix) - 1) != 0) {
		lua_pushnil(L);
		lua_pushliteral(L, "URL must be an HTTPS URL shorter than 512 bytes");
		return 2;
	}
	const char *host = url + sizeof(prefix) - 1;
	const char *slash = memchr(host, '/', length - (host - url));
	if (slash == NULL || slash == host || memchr(host, '@', slash - host) != NULL ||
	    memchr(host, ':', slash - host) != NULL) {
		lua_pushnil(L);
		lua_pushliteral(
			L, "URL must include a hostname and path; custom ports are unsupported");
		return 2;
	}
	for (const char *p = host; p < slash; p++) {
		if (!isalnum((unsigned char)*p) && *p != '.' && *p != '-') {
			lua_pushnil(L);
			lua_pushliteral(L, "invalid hostname");
			return 2;
		}
	}
	for (const char *p = slash; p < url + length; p++) {
		if ((unsigned char)*p <= 0x20 || (unsigned char)*p == 0x7f || *p == '#') {
			lua_pushnil(L);
			lua_pushliteral(L, "URL path contains an invalid character");
			return 2;
		}
	}
	k_mutex_lock(&request_lock, K_FOREVER);
	if (state == REQUEST_RUNNING) {
		k_mutex_unlock(&request_lock);
		lua_pushnil(L);
		lua_pushliteral(L, "an HTTP request is already running");
		return 2;
	}
	size_t host_length = slash - host;
	memcpy(request_host, host, host_length);
	request_host[host_length] = 0;
	memcpy(request_path, slash, length - (slash - url));
	request_path[length - (slash - url)] = 0;
	request_id++;
	if (request_id == 0) {
		request_id++;
	}
	state = REQUEST_RUNNING;
	k_mutex_unlock(&request_lock);
	k_tid_t thread = k_thread_create(&request_thread, request_stack,
					 K_THREAD_STACK_SIZEOF(request_stack), request_worker, NULL,
					 NULL, NULL, CONFIG_MAIN_THREAD_PRIORITY, 0, K_NO_WAIT);
	if (thread == NULL) {
		k_mutex_lock(&request_lock, K_FOREVER);
		state = REQUEST_IDLE;
		k_mutex_unlock(&request_lock);
		lua_pushnil(L);
		lua_pushliteral(L, "could not start the HTTP worker");
		return 2;
	}
	lua_pushinteger(L, request_id);
	return 1;
}

static int http_poll(lua_State *L)
{
	uint32_t id = (uint32_t)luaL_checkinteger(L, 1);
	k_mutex_lock(&request_lock, K_FOREVER);
	if (id != request_id || state == REQUEST_IDLE) {
		k_mutex_unlock(&request_lock);
		lua_pushnil(L);
		lua_pushliteral(L, "unknown HTTP request id");
		return 2;
	}
	if (state == REQUEST_RUNNING) {
		k_mutex_unlock(&request_lock);
		lua_pushnil(L);
		return 1;
	}
	int error = response_error;
	int status = response_status;
	size_t length = response_length;
	state = REQUEST_IDLE;
	k_mutex_unlock(&request_lock);
	lua_newtable(L);
	if (error != 0) {
		lua_pushinteger(L, error);
		lua_setfield(L, -2, "error");
	} else {
		lua_pushinteger(L, status);
		lua_setfield(L, -2, "status");
		lua_pushlstring(L, response_body, length);
		lua_setfield(L, -2, "body");
	}
	return 1;
}

void script_http_register(lua_State *L)
{
	lua_newtable(L);
	lua_pushcfunction(L, http_get);
	lua_setfield(L, -2, "get");
	lua_pushcfunction(L, http_poll);
	lua_setfield(L, -2, "poll");
	lua_pushcfunction(L, json_decode);
	lua_setfield(L, -2, "json_decode");
	lua_setfield(L, -2, "http");
}
