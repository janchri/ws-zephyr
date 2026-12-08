/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_SCRIPT_UTIL_H_
#define DESK_HUB_SCRIPT_UTIL_H_

#include <lua.h>

/**
 * @brief Register hub.time (UTC/CET/CEST local time & ISO parsing) and hub.text (ASCII
 * transliteration) subtables on the hub table at the top of the Lua stack.
 */
void script_util_register(lua_State *L);

#endif /* DESK_HUB_SCRIPT_UTIL_H_ */
