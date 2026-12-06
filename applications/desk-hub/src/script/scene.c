/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "scene.h"
#include "app_ui.h"
#include "script_memory.h"
#include <lauxlib.h>
#include <string.h>
#include <zephyr/sys/util.h>

enum widget_kind {
	WIDGET_UNKNOWN,
	WIDGET_LABEL,
	WIDGET_RECT,
	WIDGET_CIRCLE,
	WIDGET_GRID
};

#define NODE_MAX 80
static uint8_t canvas_memory[LV_CANVAS_BUF_SIZE(400, 312, 1, 1)] SCRIPT_RAM;
static struct {
	lv_obj_t *object;
	enum widget_kind kind;
} nodes[NODE_MAX];
static unsigned node_count;

void script_scene_reset(void)
{
	memset(nodes, 0, sizeof(nodes));
	node_count = 0;
}

static int field(lua_State *L, int index, const char *name, int fallback, int min, int max)
{
	lua_getfield(L, index, name);
	lua_Integer value = lua_isnil(L, -1) ? fallback : luaL_checkinteger(L, -1);
	lua_pop(L, 1);
	if (value < min || value > max) {
		luaL_error(L, "%s out of range", name);
	}
	return (int)value;
}

static lv_color_t named_color(lua_State *L, int index, const char *name, const char *fallback)
{
	lua_getfield(L, index, name);
	const char *value = luaL_optstring(L, -1, fallback);
	lv_color_t color;
	if (!strcmp(value, "white")) {
		color = lv_color_white();
	} else if (!strcmp(value, "black")) {
		color = lv_color_black();
	} else {
		luaL_error(L, "%s must be 'black' or 'white'", name);
		color = lv_color_black();
	}
	lua_pop(L, 1);
	return color;
}

static void update_label(lua_State *L, int index, lv_obj_t *obj, bool inverse)
{
	lua_getfield(L, index, "text");
	size_t n;
	const char *value = luaL_checklstring(L, -1, &n);
	if (n > 256 || memchr(value, 0, n)) {
		luaL_error(L, "label text too long or contains NUL");
	}
	if (strcmp(lv_label_get_text(obj), value)) {
		lv_label_set_text(obj, value);
	}
	lua_pop(L, 1);
	int scale = field(L, index, "scale", 1, 1, 4);
	lv_obj_set_style_text_font(obj,
				   scale >= 4   ? &lv_font_montserrat_40
				   : scale == 3 ? &lv_font_montserrat_24
				   : scale == 2 ? &lv_font_montserrat_18
						: &lv_font_montserrat_14,
				   0);
	lv_obj_set_style_text_color(obj, inverse ? lv_color_white() : lv_color_black(), 0);
	lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
	lua_getfield(L, index, "align");
	const char *align = luaL_optstring(L, -1, "left");
	lv_obj_set_style_text_align(obj,
				    !strcmp(align, "center")  ? LV_TEXT_ALIGN_CENTER
				    : !strcmp(align, "right") ? LV_TEXT_ALIGN_RIGHT
							      : LV_TEXT_ALIGN_LEFT,
				    0);
	lua_pop(L, 1);
	lv_obj_set_width(obj, field(L, index, "width", 400, 1, 400));
}

static void update_rect(lua_State *L, int index, lv_obj_t *obj, bool inverse)
{
	lv_obj_set_size(obj, field(L, index, "width", 10, 1, 400),
			field(L, index, "height", 10, 1, 312));
	lv_obj_set_style_bg_color(obj, inverse ? lv_color_white() : lv_color_black(), 0);
	lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
}

static void update_circle(lua_State *L, int index, lv_obj_t *obj)
{
	int radius = field(L, index, "radius", 10, 1, 156);
	int border_width = field(L, index, "border_width", 1, 0, 16);
	lv_obj_set_size(obj, radius * 2, radius * 2);
	lv_obj_set_style_border_color(obj, named_color(L, index, "border_color", "black"), 0);
	lv_obj_set_style_border_opa(obj, LV_OPA_COVER, 0);
	lv_obj_set_style_border_width(obj, border_width, 0);
	lv_obj_set_style_border_side(obj, LV_BORDER_SIDE_FULL, 0);
	lv_obj_set_style_radius(obj, radius, 0);
	lua_getfield(L, index, "bg_color");
	if (lua_isnil(L, -1)) {
		lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
	} else {
		lua_pop(L, 1);
		lv_obj_set_style_bg_color(obj, named_color(L, index, "bg_color", "black"), 0);
		lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
		return;
	}
	lua_pop(L, 1);
}

static void update_grid(lua_State *L, int index, lv_obj_t *obj, bool created)
{
	int cols = field(L, index, "cols", 100, 1, 100), rows = field(L, index, "rows", 60, 1, 100);
	int scale = field(L, index, "scale", 4, 1, 8);
	if (cols * scale > 400 || rows * scale > 312) {
		luaL_error(L, "grid too large");
	}
	lua_getfield(L, index, "cells");
	size_t n;
	const char *cells = luaL_checklstring(L, -1, &n);
	if (n != (size_t)cols * rows) {
		luaL_error(L, "grid data size mismatch");
	}
	lv_draw_buf_t *draw = lv_canvas_get_draw_buf(obj);
	if (created || draw->header.w != cols * scale || draw->header.h != rows * scale) {
		lv_canvas_set_buffer(obj, canvas_memory, cols * scale, rows * scale,
				     LV_COLOR_FORMAT_I1);
		lv_draw_buf_set_palette(lv_canvas_get_draw_buf(obj), 0,
					lv_color32_make(0, 0, 0, 255));
		lv_draw_buf_set_palette(lv_canvas_get_draw_buf(obj), 1,
					lv_color32_make(255, 255, 255, 255));
	}
	/* Write packed I1 rows, then invalidate once instead of once per pixel. */
	draw = lv_canvas_get_draw_buf(obj);
	for (int y = 0; y < rows * scale; ++y) {
		uint8_t *pixels = lv_draw_buf_goto_xy(draw, 0, y);
		for (int x = 0; x < cols * scale; x += 8) {
			uint8_t packed = 0xff;
			for (int bit = 0; bit < 8 && x + bit < cols * scale; ++bit) {
				if (cells[(y / scale) * cols + (x + bit) / scale] == '1') {
					packed &= ~(0x80 >> bit);
				}
			}
			pixels[x / 8] = packed;
		}
	}
	lv_obj_invalidate(obj);
	lua_pop(L, 1);
}

int script_scene_draw(lua_State *L)
{
	luaL_checktype(L, 1, LUA_TTABLE);
	size_t count = lua_rawlen(L, 1);
	if (count > NODE_MAX) {
		return luaL_error(L, "too many widgets (maximum 80)");
	}
	bool canvas_used = false;
	for (unsigned i = 0; i < count; ++i) {
		lua_rawgeti(L, 1, i + 1);
		luaL_checktype(L, -1, LUA_TTABLE);
		int index = lua_gettop(L);
		lua_getfield(L, index, "type");
		const char *type = luaL_optstring(L, -1, "label");
		enum widget_kind kind = !strcmp(type, "label")    ? WIDGET_LABEL
					: !strcmp(type, "rect")   ? WIDGET_RECT
					: !strcmp(type, "circle") ? WIDGET_CIRCLE
					: !strcmp(type, "grid")   ? WIDGET_GRID
								  : WIDGET_UNKNOWN;
		lua_pop(L, 1);
		if (!kind) {
			return luaL_error(L, "unknown widget type");
		}
		if (kind == WIDGET_GRID && canvas_used) {
			return luaL_error(L, "one grid per view is supported");
		}
		canvas_used |= kind == WIDGET_GRID;
		if (nodes[i].object && nodes[i].kind != kind) {
			lv_obj_delete(nodes[i].object);
			nodes[i].object = NULL;
		}
		bool created = nodes[i].object == NULL;
		if (created) {
			nodes[i].object = kind == WIDGET_LABEL  ? lv_label_create(app_ui_root())
					  : kind == WIDGET_GRID ? lv_canvas_create(app_ui_root())
								: lv_obj_create(app_ui_root());
			nodes[i].kind = kind;
			if (!nodes[i].object) {
				return luaL_error(L, "widget allocation failed");
			}
			if (kind == WIDGET_RECT || kind == WIDGET_CIRCLE) {
				lv_obj_remove_style_all(nodes[i].object);
			}
			node_count = MAX(node_count, i + 1);
		}
		lv_obj_t *obj = nodes[i].object;
		lv_obj_move_foreground(obj);
		lv_obj_set_pos(obj, field(L, index, "x", 0, 0, 399),
			       field(L, index, "y", 0, 0, 311));
		int inverse = field(L, index, "inverse", 0, 0, 1);
		switch (kind) {
		case WIDGET_LABEL:
			update_label(L, index, obj, inverse);
			break;
		case WIDGET_RECT:
			update_rect(L, index, obj, inverse);
			break;
		case WIDGET_CIRCLE:
			update_circle(L, index, obj);
			break;
		case WIDGET_GRID:
			update_grid(L, index, obj, created);
			break;
		default:
			break;
		}
		lua_pop(L, 1);
	}
	for (unsigned i = count; i < node_count; ++i) {
		lv_obj_delete(nodes[i].object);
		nodes[i].object = NULL;
	}
	node_count = count;
	return 0;
}
