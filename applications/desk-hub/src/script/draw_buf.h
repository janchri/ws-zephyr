/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_DRAW_BUF_H_
#define DESK_HUB_DRAW_BUF_H_

#include <lua.h>

/** @brief Maximum column count supported by the shared 1-bit pixel grid. */
#define DRAW_MAX_COLS 100
/** @brief Maximum row count supported by the shared 1-bit pixel grid. */
#define DRAW_MAX_ROWS 78

/** @brief Reset the 1-bit drawing grid to 100x39 cleared ('0') cells. */
void draw_buf_reset(void);

/**
 * @brief Register the @c hub.draw 1-bit pixel drawing primitives on the @c hub table.
 *
 * Expects the @c hub table on top of the Lua stack.
 *
 * @param L Active Lua state.
 */
void draw_buf_register_lua(lua_State *L);

/**
 * @brief Return a read-only pointer to the 1-bit pixel grid for zero-copy LVGL blitting.
 *
 * @param[out] cols Optional pointer receiving the active column count.
 * @param[out] rows Optional pointer receiving the active row count.
 * @return Pointer to the contiguous @c cols * @c rows '0'/'1' grid buffer.
 */
const char *draw_buf_data(int *cols, int *rows);

#endif /* DESK_HUB_DRAW_BUF_H_ */
