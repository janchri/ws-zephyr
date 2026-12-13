/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define _POSIX_C_SOURCE 200809L
#include "web.h"
#include "avatar_store.h"
#ifdef CONFIG_HTTP_CLIENT
#include "http_service.h"
#endif
#include "hub_config.h"
#include "script.h"
#include "store.h"
#include "battery.h"
#include "network.h"
#include "platform.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include <zephyr/app_version.h>
#include <zephyr/fs/fs.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/clock.h>

#define APPS_DIR "/data/apps"
#define LIB_DIR  "/data/lib"

static bool template_filename(const char *name)
{
	size_t n = strlen(name);
	if (n <= 4 || n > 63 || strcasecmp(name + n - 4, ".lua")) {
		return false;
	}
	for (size_t i = 0; i < n - 4; ++i) {
		char c = name[i];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
		      c == '_' || c == '-')) {
			return false;
		}
	}
	return true;
}

static int read_lua_file(const char *dir, const char *name, char *response, size_t capacity)
{
	if (!template_filename(name)) {
		return -EINVAL;
	}
	char path[96];
	snprintk(path, sizeof(path), "%s/%.63s", dir, name);
	struct fs_dirent info;
	int ret = fs_stat(path, &info);
	if (ret) {
		return ret;
	}
	if (info.type != FS_DIR_ENTRY_FILE || info.size > SCRIPT_SOURCE_MAX ||
	    info.size >= capacity) {
		return -EFBIG;
	}
	struct fs_file_t file;
	fs_file_t_init(&file);
	ret = fs_open(&file, path, FS_O_READ);
	if (ret) {
		return ret;
	}
	ssize_t n = fs_read(&file, response, info.size);
	ret = n < 0 ? (int)n : (size_t)n != info.size ? -EIO : 0;
	if (!ret && memchr(response, 0, info.size)) {
		ret = -EINVAL;
	}
	if (!ret) {
		response[info.size] = 0;
	}
	int close_ret = fs_close(&file);
	return ret ? ret : close_ret;
}

static int write_lua_file(const char *dir, const char *name, const char *body, size_t length)
{
	if (!template_filename(name) || length > SCRIPT_SOURCE_MAX ||
	    (length && (!body || memchr(body, 0, length)))) {
		return -EINVAL;
	}
	int ret = fs_mkdir(dir);
	if (ret && ret != -EEXIST) {
		return ret;
	}
	char path[96];
	snprintk(path, sizeof(path), "%s/%.63s", dir, name);
	if (!length) {
		struct fs_dirent info;
		return fs_stat(path, &info) == 0 ? fs_unlink(path) : -ENOENT;
	}
	return script_store_write_file_atomic(path, body, length);
}

static int list_lua_dir(const char *dir_path, bool with_names, char *response, size_t capacity)
{
	struct fs_dir_t dir;
	struct fs_dirent entry;
	fs_dir_t_init(&dir);
	int ret = fs_opendir(&dir, dir_path);
	if (ret == -ENOENT) {
		snprintk(response, capacity, "[]");
		return 0;
	}
	if (ret) {
		return ret;
	}
	size_t pos = 0;
	response[pos++] = '[';
	while (!(ret = fs_readdir(&dir, &entry)) && entry.name[0]) {
		if (entry.type != FS_DIR_ENTRY_FILE || !template_filename(entry.name) ||
		    entry.size > SCRIPT_SOURCE_MAX) {
			continue;
		}
		int written;
		if (with_names) {
			char path[96], header[49] = {0};
			snprintk(path, sizeof(path), "%s/%.63s", dir_path, entry.name);
			struct fs_file_t file;
			fs_file_t_init(&file);
			if (fs_open(&file, path, FS_O_READ)) {
				continue;
			}
			ssize_t n = fs_read(&file, header, sizeof(header) - 1);
			(void)fs_close(&file);
			if (n < 0) {
				continue;
			}
			char *title = !strncmp(header, "-- Name: ", 9) ? header + 9 : entry.name;
			size_t length = MIN(strcspn(title, "\r\n"), SCRIPT_NAME_MAX - 1);
			char label[SCRIPT_NAME_MAX];
			for (size_t j = 0; j < length; ++j) {
				unsigned char c = title[j];
				label[j] = c >= 32 && c < 127 && c != '"' && c != '\\' ? c : '?';
			}
			label[length] = 0;
			written = snprintk(response + pos, capacity - pos,
					   "%s{\"name\":\"%s\",\"file\":\"%s\"}",
					   pos > 1 ? "," : "", label, entry.name);
		} else {
			written = snprintk(response + pos, capacity - pos, "%s\"%s\"",
					   pos > 1 ? "," : "", entry.name);
		}
		if (written < 0 || (size_t)written >= capacity - pos - 1) {
			ret = -ENOSPC;
			break;
		}
		pos += written;
	}
	int close_ret = fs_closedir(&dir);
	if (!ret) {
		ret = close_ret;
	}
	if (!ret) {
		response[pos++] = ']';
		response[pos] = 0;
	}
	return ret;
}

static int handle_lua_dir(const char *method, const char *sub, const char *dir_path,
			  bool with_names, const char *body, size_t length, char *response,
			  size_t capacity, const char **content_type)
{
	if (!script_store_available()) {
		snprintk(response, capacity, "App storage unavailable");
		return 503;
	}
	if (!strcmp(method, "GET") && !sub[0]) {
		*content_type = "application/json";
		return list_lua_dir(dir_path, with_names, response, capacity) ? 500 : 200;
	}
	if (sub[0] != '/') {
		return 404;
	}
	const char *name = sub + 1;
	if (!strcmp(method, "GET")) {
		int ret = read_lua_file(dir_path, name, response, capacity);
		if (ret) {
			snprintk(response, capacity, "File unavailable");
			return ret == -ENOENT ? 404 : 400;
		}
		return 200;
	}
	if (!strcmp(method, "PUT") || !strcmp(method, "DELETE")) {
		size_t len = !strcmp(method, "DELETE") ? 0 : length;
		int ret = write_lua_file(dir_path, name, body, len);
		if (ret) {
			snprintk(response, capacity,
				 "Could not update file (invalid name, too large, or missing)");
			return ret == -ENOENT ? 404 : 400;
		}
		snprintk(response, capacity, "%s", len ? "Saved" : "Deleted");
		return 200;
	}
	return 405;
}

static int slot_path(const char *path, const char *prefix)
{
	size_t n = strlen(prefix);
	return strncmp(path, prefix, n) == 0 && path[n] >= '0' && path[n] < '0' + SCRIPT_SLOTS &&
			       path[n + 1] == 0
		       ? path[n] - '0'
		       : -1;
}

static int list_avatars_json(char *response, size_t capacity)
{
	char names[AVATAR_LIST_MAX][AVATAR_NAME_MAX];
	char active[AVATAR_NAME_MAX] = {0};
	size_t count = avatar_store_list(names, ARRAY_SIZE(names));
	(void)avatar_store_get_active(active, sizeof(active));
	bool calm = avatar_store_get_calm();
	int pos = snprintf(response, capacity, "{\"active\":\"%s\",\"calm\":%s,\"avatars\":[",
			   active, calm ? "true" : "false");
	if (pos < 0 || (size_t)pos >= capacity) {
		return 500;
	}
	for (size_t i = 0; i < count; ++i) {
		int n = snprintf(response + pos, capacity - pos, "%s\"%s\"", i ? "," : "",
				 names[i]);
		if (n < 0 || (size_t)n >= capacity - pos) {
			return 500;
		}
		pos += n;
	}
	int end = snprintf(response + pos, capacity - pos, "]}");
	return (end < 0 || (size_t)end >= capacity - pos) ? 500 : 200;
}

static bool extract_form_value(const char *body, const char *key, char *out, size_t cap)
{
	size_t klen = strlen(key);
	const char *p = body;
	while (p && *p) {
		const char *amp = strchr(p, '&');
		size_t seg = amp ? (size_t)(amp - p) : strlen(p);
		if (seg > klen && !strncmp(p, key, klen) && p[klen] == '=') {
			size_t vlen = seg - klen - 1;
			if (vlen >= cap) {
				return false;
			}
			memcpy(out, p + klen + 1, vlen);
			out[vlen] = 0;
			return true;
		}
		p = amp ? amp + 1 : NULL;
	}
	return false;
}

static int list_apps(char *response, size_t capacity)
{
	struct script_slot_info slots[SCRIPT_SLOTS];
	script_store_list(slots);
	size_t pos = 0;
	pos += snprintf(response + pos, capacity - pos, "[");
	for (unsigned i = 0; i < SCRIPT_SLOTS; ++i) {
		int written = snprintf(response + pos, capacity - pos,
				       "%s{\"id\":%u,\"name\":\"%s\",\"used\":%s}", i ? "," : "", i,
				       slots[i].name, slots[i].used ? "true" : "false");
		if (written < 0 || (size_t)written >= capacity - pos) {
			return 500;
		}
		pos += written;
	}
	snprintf(response + pos, capacity - pos, "]");
	return 200;
}

static void format_utc_now(char *buf, size_t cap)
{
	struct timespec now;
	struct tm utc;
	if (sys_clock_gettime(SYS_CLOCK_REALTIME, &now) == 0 && gmtime_r(&now.tv_sec, &utc) &&
	    strftime(buf, cap, "%Y-%m-%dT%H:%M:%SZ", &utc) > 0) {
		return;
	}
	buf[0] = '\0';
}

static int system_status_json(char *response, size_t capacity)
{
	struct desk_hub_network_status net;
	desk_hub_network_status(&net);
	bool synced = false;
	int64_t age_sec = -1;
	desk_hub_network_clock_status(&synced, &age_sec);
	char utc[24];
	format_utc_now(utc, sizeof(utc));

	unsigned long fs_total_kb = 0, fs_free_kb = 0;
	if (script_store_available()) {
		struct fs_statvfs stat;
		if (fs_statvfs("/data", &stat) == 0) {
			fs_total_kb =
				(unsigned long)(((uint64_t)stat.f_blocks * stat.f_frsize) / 1024U);
			fs_free_kb =
				(unsigned long)(((uint64_t)stat.f_bfree * stat.f_frsize) / 1024U);
		}
	}
	struct desk_hub_battery_status bat;
	desk_hub_battery_status(&bat);
	int n = snprintf(response, capacity,
			 "{\"version\":\"%s\",\"uptime_sec\":%lld,\"wifi_enabled\":%s,"
			 "\"ap_mode\":%s,\"connected\":%s,\"ssid\":\"%s\",\"ip\":\"%s\","
			 "\"rssi\":%d,\"clock_synced\":%s,\"clock_age_sec\":%lld,"
			 "\"utc\":\"%s\",\"fs_total_kb\":%lu,\"fs_free_kb\":%lu,"
			 "\"battery_available\":%s,\"battery_mv\":%d,\"battery_pct\":%d}",
			 APP_VERSION_STRING, (long long)(k_uptime_get() / 1000),
			 net.wifi_enabled ? "true" : "false", net.ap_mode ? "true" : "false",
			 net.connected ? "true" : "false", net.ssid, net.ip, (int)net.rssi,
			 synced ? "true" : "false", (long long)age_sec, utc, fs_total_kb,
			 fs_free_kb, bat.available ? "true" : "false", (int)bat.voltage_mv,
			 (int)bat.soc_pct);
	return (n < 0 || (size_t)n >= capacity) ? 500 : 200;
}

int web_request(const char *method, const char *path, const char *body, size_t length,
		char *response, size_t capacity, const char **content_type)
{
	*content_type = "text/plain; charset=utf-8";
	if (capacity < WEB_RESPONSE_MAX) {
		if (capacity) {
			response[0] = 0;
		}
		return 500;
	}
	response[0] = 0;
	if (!strcmp(method, "GET") && !strcmp(path, "/api/device")) {
		*content_type = "application/json";
		snprintf(response, capacity, "{\"wifi\":%s,\"firmware\":%s}",
			 desk_hub_platform_has_wifi_settings() ? "true" : "false",
			 IS_ENABLED(CONFIG_DESK_HUB_FIRMWARE_UPDATE) ? "true" : "false");
		return 200;
	}
	if (!strcmp(method, "GET") && !strcmp(path, "/api/system")) {
		*content_type = "application/json";
		return system_status_json(response, capacity);
	}
	if (!strcmp(method, "POST") && !strcmp(path, "/api/clock/sync")) {
		*content_type = "application/json";
		int ret = desk_hub_network_sync_clock(true);
		bool synced = false;
		int64_t age_sec = -1;
		desk_hub_network_clock_status(&synced, &age_sec);
		char utc[24];
		format_utc_now(utc, sizeof(utc));
		if (ret != 0) {
			snprintf(response, capacity,
				 "{\"ok\":false,\"error\":\"Clock sync failed (%d)\","
				 "\"clock_synced\":%s,\"utc\":\"%s\"}",
				 ret, synced ? "true" : "false", utc);
			return ret == -ENETDOWN ? 503 : 502;
		}
		snprintf(response, capacity,
			 "{\"ok\":true,\"clock_synced\":%s,\"clock_age_sec\":%lld,\"utc\":\"%s\"}",
			 synced ? "true" : "false", (long long)age_sec, utc);
		return 200;
	}
	if (!strcmp(path, "/api/wifi") || !strcmp(path, "/api/wifi/scan") ||
	    !strcmp(path, "/api/wifi/connect")) {
		if (desk_hub_platform_has_wifi_settings() && !strcmp(method, "GET") &&
		    !strcmp(path, "/api/wifi")) {
			*content_type = "application/json";
		}
		return desk_hub_network_web_request(method, path, body, length, response, capacity);
	}
	if (!strcmp(method, "GET") && !strcmp(path, "/api/status")) {
		script_get_error(response, capacity);
		return 200;
	}
	if (!strncmp(path, "/api/library", 12) && (path[12] == 0 || path[12] == '/')) {
		return handle_lua_dir(method, path + 12, APPS_DIR, true, body, length, response,
				      capacity, content_type);
	}
	if (!strncmp(path, "/api/lib", 8) && (path[8] == 0 || path[8] == '/')) {
		return handle_lua_dir(method, path + 8, LIB_DIR, false, body, length, response,
				      capacity, content_type);
	}
	if (!strncmp(path, "/api/memories/", 14)) {
		if (!script_store_available()) {
			snprintk(response, capacity, "App storage unavailable");
			return 503;
		}
#ifdef CONFIG_HTTP_CLIENT
		const char *req = path + 14;
		size_t n = strlen(req);
		char name[AVATAR_NAME_MAX];
		if (n > 3 && !strcasecmp(req + n - 3, ".md")) {
			n -= 3;
		}
		if (!n || n >= sizeof(name)) {
			snprintk(response, capacity, "Invalid companion name");
			return 400;
		}
		memcpy(name, req, n);
		name[n] = 0;
		if (!strcmp(method, "GET")) {
			int ret = avatar_store_memory_read(name, response, capacity);
			if (ret) {
				snprintk(response, capacity, "Memory unavailable");
				return 400;
			}
			return 200;
		}
		if (!strcmp(method, "PUT")) {
			int ret = avatar_store_memory_write(name, body, length);
			if (ret) {
				snprintk(response, capacity,
					 "Could not save memory (max 2048 bytes)");
				return 400;
			}
			snprintk(response, capacity, "Saved");
			return 200;
		}
		if (!strcmp(method, "DELETE")) {
			int ret = avatar_store_memory_reset(name, response, capacity);
			if (ret) {
				snprintk(response, capacity, "Could not reset memory");
				return 400;
			}
			return 200;
		}
		return 405;
#else
		snprintk(response, capacity, "Companion AI unavailable");
		return 501;
#endif
	}
	if (!strncmp(path, "/api/avatars", 12)) {
		if (!script_store_available()) {
			snprintk(response, capacity, "App storage unavailable");
			return 503;
		}
		if (!strcmp(method, "GET") && !strcmp(path, "/api/avatars")) {
			*content_type = "application/json";
			return list_avatars_json(response, capacity);
		}
		if (!strcmp(method, "PUT") && !strcmp(path, "/api/avatars")) {
			char val[AVATAR_NAME_MAX];
			if (extract_form_value(body, "active", val, sizeof(val))) {
				int ret = avatar_store_set_active(val);
				if (ret) {
					snprintk(response, capacity, "Unknown avatar");
					return 400;
				}
			}
			if (extract_form_value(body, "calm", val, sizeof(val))) {
				bool calm = !strcmp(val, "1") || !strcmp(val, "true");
				(void)avatar_store_set_calm(calm);
			}
			*content_type = "application/json";
			return list_avatars_json(response, capacity);
		}
		if (path[12] == '/') {
			const char *req = path + 13;
			size_t n = strlen(req);
			char name[AVATAR_NAME_MAX];
			if (n > 4 && !strcasecmp(req + n - 4, ".lua")) {
				n -= 4;
			}
			if (!n || n >= sizeof(name)) {
				snprintk(response, capacity, "Invalid avatar name");
				return 400;
			}
			memcpy(name, req, n);
			name[n] = 0;
			if (!strcmp(method, "GET")) {
				int ret = avatar_store_read(name, response, capacity);
				if (ret) {
					snprintk(response, capacity, "Avatar unavailable");
					return ret == -ENOENT ? 404 : 400;
				}
				return 200;
			}
			if (!strcmp(method, "PUT") || !strcmp(method, "DELETE")) {
				size_t len = !strcmp(method, "DELETE") ? 0 : length;
				int ret = avatar_store_write(name, body, len);
				if (ret) {
					snprintk(response, capacity,
						 "Could not update avatar (invalid name, too "
						 "large, or missing)");
					return ret == -ENOENT ? 404 : 400;
				}
				snprintk(response, capacity, "%s", len ? "Saved" : "Deleted");
				return 200;
			}
			return 405;
		}
		return 405;
	}
	if (!strcmp(path, "/api/config")) {
		if (!script_store_available()) {
			snprintk(response, capacity, "App storage unavailable");
			return 503;
		}
		if (!strcmp(method, "GET")) {
			*content_type = "application/json";
			return hub_config_to_json(response, capacity) ? 500 : 200;
		}
		if (!strcmp(method, "PUT")) {
			int ret = hub_config_update_form(body);
			if (ret) {
				snprintk(response, capacity, "Could not save config");
				return 400;
			}
			*content_type = "application/json";
			return hub_config_to_json(response, capacity) ? 500 : 200;
		}
		return 405;
	}
#ifdef CONFIG_HTTP_CLIENT
	if (!strcmp(method, "POST") && !strcmp(path, "/api/ai/test")) {
		*content_type = "application/json";
		return script_http_ai_test_json(response, capacity);
	}
#endif
	if (!strcmp(method, "POST") && !strcmp(path, "/api/run/home")) {
		if (!script_store_available()) {
			snprintk(response, capacity, "App storage unavailable");
			return 503;
		}
		script_request_launch(SCRIPT_LAUNCH_HOME);
		snprintk(response, capacity, "Home launch requested");
		return 202;
	}
	if (!strcmp(method, "POST") && !strcmp(path, "/api/run/companions")) {
		if (!script_store_available()) {
			snprintk(response, capacity, "App storage unavailable");
			return 503;
		}
		script_request_launch(SCRIPT_LAUNCH_COMPANIONS);
		snprintk(response, capacity, "Companions launch requested");
		return 202;
	}
	if (!strcmp(method, "GET") && !strcmp(path, "/api/apps")) {
		if (!script_store_available()) {
			snprintk(response, capacity, "App storage unavailable");
			return 503;
		}
		*content_type = "application/json";
		return list_apps(response, capacity);
	}
	int slot = slot_path(path, "/api/apps/");
	if (slot >= 0) {
		if (!script_store_available()) {
			snprintk(response, capacity, "App storage unavailable");
			return 503;
		}
		if (!strcmp(method, "GET")) {
			int ret = script_store_read(slot, response, capacity);
			if (ret) {
				snprintf(response, capacity, "App not found");
				return 404;
			}
			return 200;
		}
		if (!strcmp(method, "PUT") || !strcmp(method, "DELETE")) {
			if (!strcmp(method, "DELETE")) {
				length = 0;
			}
			int ret = script_store_write(slot, body, length);
			snprintf(response, capacity, "%s",
				 ret ? "Could not save app (source too large, invalid, or storage "
				       "unavailable)"
				     : "Saved");
			return ret ? 400 : 200;
		}
		return 405;
	}
	slot = slot_path(path, "/api/run/");
	if (slot >= 0 && !strcmp(method, "POST")) {
		if (!script_store_available()) {
			snprintk(response, capacity, "App storage unavailable");
			return 503;
		}
		if (!script_store_contains(slot)) {
			snprintf(response, capacity, "App not found");
			return 404;
		}
		script_request_launch(slot);
		snprintf(response, capacity, "Launch requested");
		return 202;
	}
	snprintf(response, capacity, "Not found");
	return 404;
}
