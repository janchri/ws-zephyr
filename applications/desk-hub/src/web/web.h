/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_WEB_H_
#define DESK_HUB_WEB_H_

#include "store.h"

#define WEB_RESPONSE_MAX (SCRIPT_SOURCE_MAX + 1024)

/** @brief Dispatch a request into a buffer of at least WEB_RESPONSE_MAX bytes.
 *  Return the HTTP status and set content_type to a string with static lifetime.
 */
int web_request(const char *method, const char *path, const char *body, size_t length,
		char *response, size_t capacity, const char **content_type);

/** @brief Start the web server; return 0 or a negative errno value. */
int desk_hub_web_server_start(void);

/** @brief Stop the web server; return 0 or a negative errno value. */
int desk_hub_web_server_stop(void);
#endif
