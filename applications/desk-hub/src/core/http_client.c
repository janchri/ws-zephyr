/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "http_client.h"

#include "network.h"

#include <errno.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/net/http/client.h>
#include <zephyr/net/socket.h>
#include <zephyr/net/tls_credentials.h>

#include "isrg_root_x1.h"
#include "telekom_root_ecc_2020.h"

LOG_MODULE_REGISTER(desk_hub_http_client);

#define HTTP_TLS_TAG         0x4448
#define HTTP_TLS_TAG_TELEKOM 0x4449

struct response_context {
	char *body;
	size_t capacity;
	size_t length;
	int status;
	int error;
};

static K_MUTEX_DEFINE(credentials_lock);
static bool credentials_added;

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
		credentials_added = true;
	}
	k_mutex_unlock(&credentials_lock);
	return ret;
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

	struct zsock_addrinfo hints = {.ai_family = AF_INET, .ai_socktype = SOCK_STREAM};
	struct zsock_addrinfo *addresses = NULL;
	ret = zsock_getaddrinfo(host, "443", &hints, &addresses);
	if (ret != 0 || addresses == NULL) {
		LOG_ERR("HTTPS DNS lookup failed for %s: gai=%d (%s)", host, ret,
			zsock_gai_strerror(ret));
		return -EHOSTUNREACH;
	}

	int sock = zsock_socket(addresses->ai_family, SOCK_STREAM, IPPROTO_TLS_1_2);
	if (sock < 0) {
		ret = -errno;
		LOG_ERR("HTTPS socket creation failed for %s: %d", host, ret);
		goto done_addr;
	}
	sec_tag_t tags[] = {HTTP_TLS_TAG, HTTP_TLS_TAG_TELEKOM};
	int verify = TLS_PEER_VERIFY_REQUIRED;
	if (zsock_setsockopt(sock, SOL_TLS, TLS_SEC_TAG_LIST, tags, sizeof(tags)) < 0 ||
	    zsock_setsockopt(sock, SOL_TLS, TLS_HOSTNAME, host, strlen(host) + 1) < 0 ||
	    zsock_setsockopt(sock, SOL_TLS, TLS_PEER_VERIFY, &verify, sizeof(verify)) < 0) {
		ret = -errno;
		LOG_ERR("HTTPS TLS configuration failed for %s: %d", host, ret);
		goto done_sock;
	}
	if (zsock_connect(sock, addresses->ai_addr, addresses->ai_addrlen) < 0) {
		ret = -errno;
		LOG_ERR("HTTPS connect failed for %s: %d", host, ret);
		goto done_sock;
	}
	uint8_t receive_buffer[1024];
	struct response_context context = {.body = body, .capacity = capacity - 1};
	struct http_request request = {
		.method = HTTP_GET,
		.url = path,
		.host = host,
		.protocol = "HTTP/1.1",
		.response = response_received,
		.recv_buf = receive_buffer,
		.recv_buf_len = sizeof(receive_buffer),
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
	return ret;
}
