/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_CORE_HTTP_CLIENT_H_
#define DESK_HUB_CORE_HTTP_CLIENT_H_

#include <stddef.h>
#include <stdint.h>

/**
 * @brief Perform a verified HTTPS GET using Zephyr's socket and HTTP client APIs.
 *
 * @param host Server hostname, used for DNS, SNI and certificate verification.
 * @param path Request path including any query string.
 * @param timeout_ms HTTP request timeout in milliseconds.
 * @param body Destination for the NUL-terminated response body.
 * @param capacity Size of @p body, including space for the terminator.
 * @param length Receives the response body length on success.
 * @param status Receives the HTTP status code on success.
 * @return 0 on success, or a negative errno value on failure.
 */
int desk_hub_http_client_get(const char *host, const char *path, uint32_t timeout_ms, char *body,
			     size_t capacity, size_t *length, int *status);

/**
 * @brief Perform an HTTP or verified HTTPS JSON POST request.
 *
 * Supports both @c https:// (verified TLS) and @c http:// (for local LAN/LM Studio endpoints),
 * with optional port numbers (e.g. @c http://127.0.0.1:1234/v1/chat/completions).
 *
 * @param url Full HTTP/HTTPS URL.
 * @param bearer_token Optional Bearer API key (pass NULL or empty string to omit Authorization).
 * @param json_body NUL-terminated JSON request payload.
 * @param timeout_ms HTTP request timeout in milliseconds.
 * @param body Destination for the NUL-terminated response body.
 * @param capacity Size of @p body, including space for the terminator.
 * @param length Receives the response body length on success.
 * @param status Receives the HTTP status code on success.
 * @return 0 on success, or a negative errno value on failure.
 */
int desk_hub_http_client_post_json(const char *url, const char *bearer_token, const char *json_body,
				   uint32_t timeout_ms, char *body, size_t capacity, size_t *length,
				   int *status);

#endif /* DESK_HUB_CORE_HTTP_CLIENT_H_ */
