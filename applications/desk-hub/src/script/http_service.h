/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_SCRIPT_HTTP_SERVICE_H_
#define DESK_HUB_SCRIPT_HTTP_SERVICE_H_

#include <lua.h>
#include <stddef.h>

/** @brief Register the asynchronous HTTP functions in the app's hub table. */
void script_http_register(lua_State *L);

/** @brief Run a synchronous AI provider connectivity test and write JSON to @p out. */
int script_http_ai_test_json(char *out, size_t capacity);

#endif
