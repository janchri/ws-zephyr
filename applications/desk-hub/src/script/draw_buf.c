/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "draw_buf.h"

#include <lauxlib.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
#include <zephyr/sys/util.h>

/* Keep the 7.8 KB 1-bit pixel grid in internal SRAM for fast Lua drawing and packing. */
static char draw_buf[DRAW_MAX_COLS * DRAW_MAX_ROWS] __aligned(8);
static int draw_cols = 100;
static int draw_rows = 39;

static int round_f(float v)
{
	return (int)floorf(v + 0.5f);
}

static char parse_ink(lua_State *L, int idx)
{
	if (lua_gettop(L) < idx || lua_isnil(L, idx)) {
		return '1';
	}
	if (lua_isnumber(L, idx)) {
		return lua_tonumber(L, idx) == 0.0 ? '0' : '1';
	}
	const char *s = lua_tostring(L, idx);
	return (s && s[0] == '0') ? '0' : '1';
}

static void draw_span_raw(int y, int x1, int x2, char ink)
{
	if (y < 1 || y > draw_rows) {
		return;
	}
	if (x1 > x2) {
		int tmp = x1;
		x1 = x2;
		x2 = tmp;
	}
	if (x1 < 1) {
		x1 = 1;
	}
	if (x2 > draw_cols) {
		x2 = draw_cols;
	}
	if (x1 <= x2) {
		memset(&draw_buf[(y - 1) * draw_cols + (x1 - 1)], ink, (size_t)(x2 - x1 + 1));
	}
}

static void draw_oval_raw(float cx, float cy, float rx, float ry, char ink)
{
	if (rx <= 0.0f || ry <= 0.0f) {
		draw_span_raw(round_f(cy), round_f(cx), round_f(cx), ink);
		return;
	}
	int y0 = (int)ceilf(cy - ry);
	int y1 = (int)floorf(cy + ry);
	for (int y = y0; y <= y1; ++y) {
		float dy = ((float)y - cy) / ry;
		float rem = 1.0f - dy * dy;
		if (rem < 0.0f) {
			rem = 0.0f;
		}
		float dx = rx * sqrtf(rem);
		draw_span_raw(y, round_f(cx - dx), round_f(cx + dx), ink);
	}
}

static void draw_line_raw(float x1, float y1, float x2, float y2, float radius, char ink)
{
	float dx = x2 - x1;
	float dy = y2 - y1;
	int steps = (int)ceilf(fmaxf(fabsf(dx), fabsf(dy)));
	if (steps < 1) {
		steps = 1;
	}
	for (int i = 0; i <= steps; ++i) {
		float u = (float)i / (float)steps;
		float px = x1 + dx * u;
		float py = y1 + dy * u;
		if (radius > 0.05f) {
			draw_oval_raw(px, py, radius, radius, ink);
		} else {
			int ix = round_f(px);
			draw_span_raw(round_f(py), ix, ix, ink);
		}
	}
}

static int lua_draw_begin(lua_State *L)
{
	int c = (int)luaL_optinteger(L, 1, 100);
	int r = (int)luaL_optinteger(L, 2, 39);
	draw_cols = CLAMP(c, 1, DRAW_MAX_COLS);
	draw_rows = CLAMP(r, 1, DRAW_MAX_ROWS);
	memset(draw_buf, '0', (size_t)(draw_cols * draw_rows));
	return 0;
}

static int lua_draw_load(lua_State *L)
{
	luaL_checktype(L, 1, LUA_TTABLE);
	int r = (int)lua_rawlen(L, 1);
	if (r < 1) {
		return 0;
	}
	r = CLAMP(r, 1, DRAW_MAX_ROWS);
	lua_rawgeti(L, 1, 1);
	size_t c_len = 0;
	const char *first = lua_tolstring(L, -1, &c_len);
	lua_pop(L, 1);
	if (!first || c_len < 1) {
		return 0;
	}
	draw_cols = CLAMP((int)c_len, 1, DRAW_MAX_COLS);
	draw_rows = r;
	for (int y = 1; y <= draw_rows; ++y) {
		lua_rawgeti(L, 1, y);
		size_t n = 0;
		const char *row = lua_tolstring(L, -1, &n);
		char *dst = &draw_buf[(y - 1) * draw_cols];
		if (row && (int)n >= draw_cols) {
			memcpy(dst, row, (size_t)draw_cols);
		} else {
			memset(dst, '0', (size_t)draw_cols);
			if (row && n > 0) {
				memcpy(dst, row, n);
			}
		}
		lua_pop(L, 1);
	}
	return 0;
}

static int lua_draw_store(lua_State *L)
{
	luaL_checktype(L, 1, LUA_TTABLE);
	for (int y = 1; y <= draw_rows; ++y) {
		lua_pushlstring(L, &draw_buf[(y - 1) * draw_cols], (size_t)draw_cols);
		lua_rawseti(L, 1, y);
	}
	return 0;
}

static int lua_draw_span(lua_State *L)
{
	int y = round_f((float)luaL_checknumber(L, 1));
	int x1 = round_f((float)luaL_checknumber(L, 2));
	int x2 = lua_isnoneornil(L, 3) ? x1 : round_f((float)luaL_checknumber(L, 3));
	draw_span_raw(y, x1, x2, parse_ink(L, 4));
	return 0;
}

static int lua_draw_rect(lua_State *L)
{
	int x1 = round_f((float)luaL_checknumber(L, 1));
	int y1 = round_f((float)luaL_checknumber(L, 2));
	int x2 = round_f((float)luaL_checknumber(L, 3));
	int y2 = round_f((float)luaL_checknumber(L, 4));
	char ink = parse_ink(L, 5);
	if (y1 > y2) {
		int tmp = y1;
		y1 = y2;
		y2 = tmp;
	}
	for (int y = y1; y <= y2; ++y) {
		draw_span_raw(y, x1, x2, ink);
	}
	return 0;
}

static int lua_draw_oval(lua_State *L)
{
	float cx = (float)luaL_checknumber(L, 1);
	float cy = (float)luaL_checknumber(L, 2);
	float rx = (float)luaL_checknumber(L, 3);
	float ry = (float)luaL_checknumber(L, 4);
	draw_oval_raw(cx, cy, rx, ry, parse_ink(L, 5));
	return 0;
}

static int lua_draw_line(lua_State *L)
{
	float x1 = (float)luaL_checknumber(L, 1);
	float y1 = (float)luaL_checknumber(L, 2);
	float x2 = (float)luaL_checknumber(L, 3);
	float y2 = (float)luaL_checknumber(L, 4);
	float rad = (float)luaL_optnumber(L, 5, 0.0);
	draw_line_raw(x1, y1, x2, y2, rad, parse_ink(L, 6));
	return 0;
}

static int lua_draw_tri(lua_State *L)
{
	float x1 = (float)luaL_checknumber(L, 1);
	float y1 = (float)luaL_checknumber(L, 2);
	float x2 = (float)luaL_checknumber(L, 3);
	float y2 = (float)luaL_checknumber(L, 4);
	float x3 = (float)luaL_checknumber(L, 5);
	float y3 = (float)luaL_checknumber(L, 6);
	char ink = parse_ink(L, 7);
	int min_y = (int)floorf(fminf(y1, fminf(y2, y3)));
	int max_y = (int)ceilf(fmaxf(y1, fmaxf(y2, y3)));
	for (int y = min_y; y <= max_y; ++y) {
		float fy = (float)y;
		float xs[3];
		int n = 0;
		const float ex[3][2] = {{x1, x2}, {x2, x3}, {x3, x1}};
		const float ey[3][2] = {{y1, y2}, {y2, y3}, {y3, y1}};
		for (int i = 0; i < 3; ++i) {
			float ay = ey[i][0], by = ey[i][1];
			if ((ay <= fy && by > fy) || (by <= fy && ay > fy)) {
				float t = (fy - ay) / (by - ay);
				xs[n++] = ex[i][0] + (ex[i][1] - ex[i][0]) * t;
			}
		}
		if (n >= 2) {
			float lo = xs[0], hi = xs[0];
			for (int i = 1; i < n; ++i) {
				if (xs[i] < lo) {
					lo = xs[i];
				}
				if (xs[i] > hi) {
					hi = xs[i];
				}
			}
			draw_span_raw(y, round_f(lo), round_f(hi), ink);
		}
	}
	return 0;
}

static int lua_draw_stamp(lua_State *L)
{
	int px = round_f((float)luaL_checknumber(L, 1));
	int py = round_f((float)luaL_checknumber(L, 2));
	luaL_checktype(L, 3, LUA_TTABLE);
	char ink = parse_ink(L, 4);
	int rows = (int)lua_rawlen(L, 3);
	for (int r = 1; r <= rows; ++r) {
		lua_rawgeti(L, 3, r);
		size_t n = 0;
		const char *s = lua_tolstring(L, -1, &n);
		if (s) {
			for (size_t c = 0; c < n; ++c) {
				if (s[c] == '1' || s[c] == '#') {
					int x = px + (int)c;
					draw_span_raw(py + r - 1, x, x, ink);
				}
			}
		}
		lua_pop(L, 1);
	}
	return 0;
}

static int lua_draw_bits(lua_State *L)
{
	int px = round_f((float)luaL_checknumber(L, 1));
	int py = round_f((float)luaL_checknumber(L, 2));
	int w = (int)luaL_checkinteger(L, 3);
	int h = (int)luaL_checkinteger(L, 4);
	uint64_t mask = (uint64_t)luaL_checkinteger(L, 5);
	char ink = parse_ink(L, 6);
	int total = w * h;
	if (w < 1 || h < 1 || total > 64) {
		return 0;
	}
	for (int i = 0; i < total; ++i) {
		if ((mask >> (total - 1 - i)) & 1ULL) {
			int x = px + (i % w);
			int y = py + (i / w);
			draw_span_raw(y, x, x, ink);
		}
	}
	return 0;
}

static int lua_draw_cells(lua_State *L)
{
	lua_pushlstring(L, draw_buf, (size_t)(draw_cols * draw_rows));
	return 1;
}

void draw_buf_reset(void)
{
	draw_cols = 100;
	draw_rows = 39;
	memset(draw_buf, '0', sizeof(draw_buf));
}

const char *draw_buf_data(int *cols, int *rows)
{
	if (cols) {
		*cols = draw_cols;
	}
	if (rows) {
		*rows = draw_rows;
	}
	return draw_buf;
}

void draw_buf_register_lua(lua_State *L)
{
	lua_newtable(L);
	const luaL_Reg draw_funcs[] = {
		{"begin", lua_draw_begin}, {"load", lua_draw_load},   {"store", lua_draw_store},
		{"span", lua_draw_span},   {"rect", lua_draw_rect},   {"oval", lua_draw_oval},
		{"line", lua_draw_line},   {"tri", lua_draw_tri},     {"stamp", lua_draw_stamp},
		{"bits", lua_draw_bits},   {"cells", lua_draw_cells}, {NULL, NULL},
	};
	luaL_setfuncs(L, draw_funcs, 0);
	lua_pushboolean(L, 1);
	lua_setfield(L, -2, "direct");
	lua_setfield(L, -2, "draw");
}
