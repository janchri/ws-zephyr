/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "http_client.h"

#include "network.h"
#include "script_memory.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/http/client.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/tls_credentials.h>

#include "gts_root_r4.h"
#include "isrg_root_x1.h"
#include "telekom_root_ecc_2020.h"

LOG_MODULE_REGISTER(desk_hub_http_client);

#define HTTP_TLS_TAG         0x4448
#define HTTP_TLS_TAG_TELEKOM 0x4449
#define HTTP_TLS_TAG_GTS     0x444A

struct response_context {
	char *body;
	size_t capacity;
	size_t length;
	int status;
	int error;
};

static K_MUTEX_DEFINE(credentials_lock);
static K_MUTEX_DEFINE(http_client_lock);
static uint8_t http_receive_buffer[4096] SCRIPT_RAM;
static bool credentials_added;

static int resolve_ipv4(const char *host, const char *port, struct zsock_addrinfo **addresses)
{
	struct zsock_addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM};
	int ret = 0;
	for (int attempt = 0; attempt < 2; attempt++) {
		*addresses = NULL;
		ret = zsock_getaddrinfo(host, port, &hints, addresses);
		if (ret == 0 && *addresses != NULL) {
			return 0;
		}
		if (*addresses != NULL) {
			zsock_freeaddrinfo(*addresses);
			*addresses = NULL;
		}
		if (ret != DNS_EAI_AGAIN || attempt != 0) {
			break;
		}
		k_msleep(500);
	}
	return ret;
}

static int response_received(struct http_response *response, enum http_final_call final_data,
			     void *user_data)
{
	ARG_UNUSED(final_data);
	struct response_context *context = user_data;
	context->status = response->http_status_code;
	if (response->body_frag_len > context->capacity - context->length) {
		LOG_ERR("HTTPS response exceeds buffer: fragment=%zu received=%zu capacity=%zu",
			response->body_frag_len, context->length, context->capacity);
		context->error = -ENOSPC;
		return context->error;
	}
	if (response->body_frag_len != 0) {
		memcpy(context->body + context->length, response->body_frag_start,
		       response->body_frag_len);
		context->length += response->body_frag_len;
	}
	return 0;
}

static int ensure_credentials(void)
{
	k_mutex_lock(&credentials_lock, K_FOREVER);
	if (credentials_added) {
		k_mutex_unlock(&credentials_lock);
		return 0;
	}
	int ret = tls_credential_add(HTTP_TLS_TAG, TLS_CREDENTIAL_CA_CERTIFICATE, isrg_root_x1,
				     isrg_root_x1_len);
	if (ret == -EEXIST) {
		ret = 0;
	}
	if (ret == 0) {
		ret = tls_credential_add(HTTP_TLS_TAG_TELEKOM, TLS_CREDENTIAL_CA_CERTIFICATE,
					 telekom_root_ecc_2020, telekom_root_ecc_2020_len);
		if (ret == -EEXIST) {
			ret = 0;
		}
	}
	if (ret == 0) {
		ret = tls_credential_add(HTTP_TLS_TAG_GTS, TLS_CREDENTIAL_CA_CERTIFICATE,
					 gts_root_r4, gts_root_r4_len);
		if (ret == -EEXIST) {
			ret = 0;
		}
	}
	if (ret == 0) {
		credentials_added = true;
	}
	k_mutex_unlock(&credentials_lock);
	return ret;
}

static void set_socket_timeouts(int sock, uint32_t timeout_ms)
{
	struct zsock_timeval tv = {
		.tv_sec = timeout_ms / MSEC_PER_SEC,
		.tv_usec = (timeout_ms % MSEC_PER_SEC) * USEC_PER_MSEC,
	};
	(void)zsock_setsockopt(sock, ZSOCK_SOL_SOCKET, ZSOCK_SO_RCVTIMEO, &tv, sizeof(tv));
	(void)zsock_setsockopt(sock, ZSOCK_SOL_SOCKET, ZSOCK_SO_SNDTIMEO, &tv, sizeof(tv));
}

int desk_hub_http_client_get(const char *host, const char *path, uint32_t timeout_ms, char *body,
			     size_t capacity, size_t *length, int *status)
{
	if (host == NULL || path == NULL || body == NULL || capacity == 0 || length == NULL ||
	    status == NULL) {
		return -EINVAL;
	}
	*length = 0;
	*status = 0;
	body[0] = '\0';

	int ret = desk_hub_network_wait_station();
	if (ret != 0) {
		return ret;
	}
	ret = ensure_credentials();
	if (ret != 0) {
		return ret;
	}

	k_mutex_lock(&http_client_lock, K_FOREVER);

	struct zsock_addrinfo *addresses = NULL;
	ret = resolve_ipv4(host, "443", &addresses);
	if (ret != 0 || addresses == NULL) {
		LOG_ERR("HTTPS DNS lookup failed for %s: gai=%d (%s)", host, ret,
			zsock_gai_strerror(ret));
		k_mutex_unlock(&http_client_lock);
		return -EHOSTUNREACH;
	}

	int sock = zsock_socket(addresses->ai_family, SOCK_STREAM, IPPROTO_TLS_1_2);
	if (sock < 0) {
		ret = -errno;
		LOG_ERR("HTTPS socket creation failed for %s: %d", host, ret);
		goto done_addr;
	}
	set_socket_timeouts(sock, timeout_ms);
	sec_tag_t tags[] = {HTTP_TLS_TAG, HTTP_TLS_TAG_TELEKOM, HTTP_TLS_TAG_GTS};
	int verify = TLS_PEER_VERIFY_REQUIRED;
	int cache = TLS_SESSION_CACHE_ENABLED;
	if (zsock_setsockopt(sock, SOL_TLS, TLS_SEC_TAG_LIST, tags, sizeof(tags)) < 0 ||
	    zsock_setsockopt(sock, SOL_TLS, TLS_HOSTNAME, host, strlen(host) + 1) < 0 ||
	    zsock_setsockopt(sock, SOL_TLS, TLS_PEER_VERIFY, &verify, sizeof(verify)) < 0 ||
	    zsock_setsockopt(sock, SOL_TLS, TLS_SESSION_CACHE, &cache, sizeof(cache)) < 0) {
		ret = -errno;
		LOG_ERR("HTTPS TLS configuration failed for %s: %d", host, ret);
		goto done_sock;
	}
	int64_t connect_start = k_uptime_get();
	if (zsock_connect(sock, addresses->ai_addr, addresses->ai_addrlen) < 0) {
		ret = -errno;
		LOG_ERR("HTTPS connect failed for %s: %d after %lld ms", host, ret,
			k_uptime_get() - connect_start);
		goto done_sock;
	}
	struct response_context context = {.body = body, .capacity = capacity - 1};
	struct http_request request = {
		.method = HTTP_GET,
		.url = path,
		.host = host,
		.protocol = "HTTP/1.1",
		.response = response_received,
		.recv_buf = http_receive_buffer,
		.recv_buf_len = sizeof(http_receive_buffer),
	};
	ret = http_client_req(sock, &request, timeout_ms, &context);
	int client_result = ret;
	if (context.error != 0) {
		ret = context.error;
	} else if (ret >= 0) {
		ret = 0;
	}
	if (ret >= 0) {
		body[context.length] = '\0';
		*length = context.length;
		*status = context.status;
		LOG_INF("HTTPS response from %s: status=%d bytes=%zu", host, context.status,
			context.length);
	} else {
		LOG_ERR("HTTPS request failed for %s%s: %d (client=%d status=%d bytes=%zu "
			"errno=%d)",
			host, path, ret, client_result, context.status, context.length, errno);
	}

done_sock:
	zsock_close(sock);
done_addr:
	zsock_freeaddrinfo(addresses);
	k_mutex_unlock(&http_client_lock);
	return ret;
}

static int parse_url(const char *url, bool *use_tls, char *host, size_t host_cap, char *port,
		     size_t port_cap, const char **path_out)
{
	const char *rest = NULL;
	if (!strncmp(url, "https://", 8)) {
		*use_tls = true;
		rest = url + 8;
		snprintf(port, port_cap, "443");
	} else if (!strncmp(url, "http://", 7)) {
		*use_tls = false;
		rest = url + 7;
		snprintf(port, port_cap, "80");
	} else {
		return -EINVAL;
	}
	const char *slash = strchr(rest, '/');
	size_t auth_len = slash ? (size_t)(slash - rest) : strlen(rest);
	if (auth_len == 0 || memchr(rest, '@', auth_len) != NULL) {
		return -EINVAL;
	}
	const char *colon = memchr(rest, ':', auth_len);
	size_t hlen = colon ? (size_t)(colon - rest) : auth_len;
	if (hlen == 0 || hlen >= host_cap) {
		return -EINVAL;
	}
	memcpy(host, rest, hlen);
	host[hlen] = '\0';
	if (colon) {
		size_t plen = auth_len - hlen - 1;
		if (plen == 0 || plen >= port_cap) {
			return -EINVAL;
		}
		memcpy(port, colon + 1, plen);
		port[plen] = '\0';
	}
	*path_out = slash ? slash : "/";
	return 0;
}

int desk_hub_http_client_post_json(const char *url, const char *bearer_token, const char *json_body,
				   uint32_t timeout_ms, char *body, size_t capacity, size_t *length,
				   int *status)
{
	if (!url || !json_body || !body || capacity == 0 || !length || !status) {
		return -EINVAL;
	}
	*length = 0;
	*status = 0;
	body[0] = '\0';

	bool use_tls = true;
	char host[128], port[8];
	const char *path = NULL;
	int ret = parse_url(url, &use_tls, host, sizeof(host), port, sizeof(port), &path);
	if (ret != 0) {
		return ret;
	}

	ret = desk_hub_network_wait_station();
	if (ret != 0) {
		return ret;
	}
	if (use_tls) {
		ret = ensure_credentials();
		if (ret != 0) {
			return ret;
		}
	}

	k_mutex_lock(&http_client_lock, K_FOREVER);

	struct zsock_addrinfo *addresses = NULL;
	ret = resolve_ipv4(host, port, &addresses);
	if (ret != 0 || addresses == NULL) {
		LOG_ERR("HTTP POST DNS lookup failed for %s: gai=%d", host, ret);
		k_mutex_unlock(&http_client_lock);
		return -EHOSTUNREACH;
	}

	int sock = zsock_socket(addresses->ai_family, SOCK_STREAM,
				use_tls ? IPPROTO_TLS_1_2 : IPPROTO_TCP);
	if (sock < 0) {
		ret = -errno;
		goto done_addr;
	}
	set_socket_timeouts(sock, timeout_ms);
	if (use_tls) {
		set_socket_timeouts(sock, timeout_ms);
		sec_tag_t tags[] = {HTTP_TLS_TAG, HTTP_TLS_TAG_TELEKOM, HTTP_TLS_TAG_GTS};
		int verify = TLS_PEER_VERIFY_REQUIRED;
		int cache = TLS_SESSION_CACHE_ENABLED;
		if (zsock_setsockopt(sock, SOL_TLS, TLS_SEC_TAG_LIST, tags, sizeof(tags)) < 0 ||
		    zsock_setsockopt(sock, SOL_TLS, TLS_HOSTNAME, host, strlen(host) + 1) < 0 ||
		    zsock_setsockopt(sock, SOL_TLS, TLS_PEER_VERIFY, &verify, sizeof(verify)) < 0 ||
		    zsock_setsockopt(sock, SOL_TLS, TLS_SESSION_CACHE, &cache, sizeof(cache)) < 0) {
			ret = -errno;
			goto done_sock;
		}
	}
	int64_t connect_start = k_uptime_get();
	if (zsock_connect(sock, addresses->ai_addr, addresses->ai_addrlen) < 0) {
		ret = -errno;
		LOG_ERR("HTTP POST connect failed for %s: %d after %lld ms", host, ret,
			k_uptime_get() - connect_start);
		goto done_sock;
	}

	char auth_header[200];
	const char *headers[3] = {NULL, NULL, NULL};
	size_t hcount = 0;
	if (bearer_token && bearer_token[0]) {
		snprintf(auth_header, sizeof(auth_header), "Authorization: Bearer %s\r\n",
			 bearer_token);
		headers[hcount++] = auth_header;
	}
	headers[hcount++] = "Accept: application/json\r\n";

	struct response_context context = {.body = body, .capacity = capacity - 1};
	struct http_request request = {
		.method = HTTP_POST,
		.url = path,
		.host = host,
		.port = port,
		.protocol = "HTTP/1.1",
		.header_fields = headers,
		.content_type_value = "application/json",
		.payload = json_body,
		.payload_len = strlen(json_body),
		.response = response_received,
		.recv_buf = http_receive_buffer,
		.recv_buf_len = sizeof(http_receive_buffer),
	};
	ret = http_client_req(sock, &request, timeout_ms, &context);
	if (context.error != 0) {
		ret = context.error;
	} else if (ret >= 0) {
		ret = 0;
	}
	if (ret >= 0) {
		body[context.length] = '\0';
		*length = context.length;
		*status = context.status;
		LOG_INF("HTTP POST %s status=%d bytes=%zu", host, context.status, context.length);
	} else {
		LOG_ERR("HTTP POST failed for %s%s: %d (status=%d)", host, path, ret,
			context.status);
	}

done_sock:
	zsock_close(sock);
done_addr:
	zsock_freeaddrinfo(addresses);
	k_mutex_unlock(&http_client_lock);
	return ret;
}
