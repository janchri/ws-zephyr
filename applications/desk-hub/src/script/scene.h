/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_SCENE_H_
#define DESK_HUB_SCENE_H_

#include <lua.h>

/** @brief Reset the renderer's borrowed widget handles before the first frame.
 *  The UI container owns and clears the actual objects. UI thread only. */
void script_scene_reset(void);
/** @brief Apply the dense widget list at Lua stack index 1 on the UI thread.
 *  @return Zero Lua results. Invalid widgets raise a Lua error, so call via lua_pcall(). */
int script_scene_draw(lua_State *L);
#endif
