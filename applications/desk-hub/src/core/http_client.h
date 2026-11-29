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

#endif /* DESK_HUB_CORE_HTTP_CLIENT_H_ */
