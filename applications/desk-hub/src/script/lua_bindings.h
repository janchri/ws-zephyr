/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_LUA_BINDINGS_H_
#define DESK_HUB_LUA_BINDINGS_H_

#include <lua.h>
#include <stddef.h>

/**
 * @brief Register core hub.* C bindings (clock, buttons, config, device, log, avatar, module,
 * memory) onto the hub table at the top of the Lua stack.
 * @param L Active Lua state with the hub table on top of the stack.
 * @param scratch Shared source buffer of size scratch_cap reused for loading avatars/modules.
 * @param scratch_cap Capacity of scratch in bytes.
 */
void script_bindings_register(lua_State *L, char *scratch, size_t scratch_cap);

/** @brief Reset nested avatar/module loader guards before launching a new Lua state. */
void script_bindings_reset(void);

#endif /* DESK_HUB_LUA_BINDINGS_H_ */
