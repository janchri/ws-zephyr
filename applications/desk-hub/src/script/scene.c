/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "scene.h"
#include "app_ui.h"
#include "companion_rig.h"
#include "script_memory.h"
#include <lvgl_private.h>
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

#define NODE_MAX               80
#define DRAW_UNIT_ID_I1_CANVAS 200

/* Keep the 15.6 KB I1 grid canvas in 80 MHz PSRAM to preserve internal SRAM headroom. */
static uint8_t canvas_memory[LV_CANVAS_BUF_SIZE(400, 312, 1, 1)] SCRIPT_RAM;
static const lv_draw_buf_t *canvas_draw_buf;
static bool i1_draw_unit_registered;

static struct {
	lv_obj_t *object;
	enum widget_kind kind;
	int16_t x;
	int16_t y;
	int16_t w;
	int16_t h;
	uint8_t scale;
	uint8_t align;
	uint8_t radius;
	uint8_t border_width;
	bool inverse;
	bool has_bg;
	bool border_white;
	bool bg_white;
} nodes[NODE_MAX];
static unsigned node_count;

static int32_t i1_canvas_evaluate(lv_draw_unit_t *draw_unit, lv_draw_task_t *task)
{
	ARG_UNUSED(draw_unit);
	if (task->type != LV_DRAW_TASK_TYPE_IMAGE || !task->target_layer ||
	    task->target_layer->color_format != LV_COLOR_FORMAT_I1) {
		return 0;
	}
	const lv_draw_image_dsc_t *dsc = task->draw_dsc;
	if (!dsc || !dsc->src || dsc->src != canvas_draw_buf ||
	    dsc->header.cf != LV_COLOR_FORMAT_I1) {
		return 0;
	}
	if (dsc->opa < LV_OPA_MAX || dsc->rotation != 0 || dsc->scale_x != LV_SCALE_NONE ||
	    dsc->scale_y != LV_SCALE_NONE || dsc->recolor_opa != 0 ||
	    dsc->bitmap_mask_src != NULL || dsc->tile || dsc->blend_mode != LV_BLEND_MODE_NORMAL) {
		return 0;
	}
	if (task->preference_score > 10) {
		task->preference_score = 10;
		task->preferred_draw_unit_id = DRAW_UNIT_ID_I1_CANVAS;
	}
	return 0;
}

static void i1_canvas_blit(lv_layer_t *layer, lv_draw_task_t *task)
{
	const lv_draw_image_dsc_t *dsc = task->draw_dsc;
	const lv_draw_buf_t *src_buf = (const lv_draw_buf_t *)dsc->src;
	lv_draw_buf_t *dst_buf = layer->draw_buf;

	lv_area_t clipped;
	if (!lv_area_intersect(&clipped, &task->area, &task->clip_area) ||
	    !lv_area_intersect(&clipped, &clipped, &layer->buf_area)) {
		return;
	}

	const int32_t dst_x = clipped.x1 - layer->buf_area.x1;
	const int32_t dst_y = clipped.y1 - layer->buf_area.y1;
	const int32_t src_x = clipped.x1 - task->area.x1;
	const int32_t src_y = clipped.y1 - task->area.y1;
	const int32_t w = lv_area_get_width(&clipped);
	const int32_t h = lv_area_get_height(&clipped);
	if (w <= 0 || h <= 0) {
		return;
	}

	const uint32_t dst_stride = dst_buf->header.stride;
	const uint32_t src_stride = src_buf->header.stride;
	if ((dst_x & 7) == 0 && (src_x & 7) == 0 && (w & 7) == 0) {
		uint8_t *dst = lv_draw_buf_goto_xy(dst_buf, (uint32_t)dst_x, (uint32_t)dst_y);
		const uint8_t *src = lv_draw_buf_goto_xy(src_buf, (uint32_t)src_x, (uint32_t)src_y);
		const size_t row_bytes = (size_t)w >> 3;
		for (int32_t row = 0; row < h; ++row) {
			memcpy(dst, src, row_bytes);
			dst += dst_stride;
			src += src_stride;
		}
		return;
	}

	uint8_t *dst_row = lv_draw_buf_goto_xy(dst_buf, 0, (uint32_t)dst_y);
	const uint8_t *src_row = lv_draw_buf_goto_xy(src_buf, 0, (uint32_t)src_y);
	for (int32_t row = 0; row < h; ++row) {
		for (int32_t x = 0; x < w; ++x) {
			const int32_t sx = src_x + x;
			const int32_t dx = dst_x + x;
			const uint8_t bit = (src_row[sx >> 3] >> (7 - (sx & 7))) & 1U;
			const uint8_t dmask = (uint8_t)(0x80U >> (dx & 7));
			if (bit) {
				dst_row[dx >> 3] |= dmask;
			} else {
				dst_row[dx >> 3] &= (uint8_t)~dmask;
			}
		}
		dst_row += dst_stride;
		src_row += src_stride;
	}
}

static int32_t i1_canvas_dispatch(lv_draw_unit_t *draw_unit, lv_layer_t *layer)
{
	ARG_UNUSED(draw_unit);
	lv_draw_task_t *t = lv_draw_get_available_task(layer, NULL, DRAW_UNIT_ID_I1_CANVAS);
	if (t == NULL) {
		return LV_DRAW_UNIT_IDLE;
	}
	if (lv_draw_layer_alloc_buf(layer) == NULL) {
		t->state = LV_DRAW_TASK_STATE_FAILED;
		return LV_DRAW_UNIT_IDLE;
	}
	t->state = LV_DRAW_TASK_STATE_IN_PROGRESS;
	i1_canvas_blit(layer, t);
	t->state = LV_DRAW_TASK_STATE_FINISHED;
	lv_draw_dispatch_request();
	return 1;
}

static void ensure_i1_draw_unit(void)
{
	if (i1_draw_unit_registered) {
		return;
	}
	lv_draw_unit_t *unit = lv_draw_create_unit(sizeof(lv_draw_unit_t));
	if (unit != NULL) {
		unit->evaluate_cb = i1_canvas_evaluate;
		unit->dispatch_cb = i1_canvas_dispatch;
		unit->name = "I1_CANVAS";
		i1_draw_unit_registered = true;
	}
}

void script_scene_reset(void)
{
	memset(nodes, 0, sizeof(nodes));
	node_count = 0;
	canvas_draw_buf = NULL;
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

static bool named_color_is_white(lua_State *L, int index, const char *name, const char *fallback)
{
	lua_getfield(L, index, name);
	const char *value = luaL_optstring(L, -1, fallback);
	bool white = false;
	if (!strcmp(value, "white")) {
		white = true;
	} else if (!strcmp(value, "black")) {
		white = false;
	} else {
		luaL_error(L, "%s must be 'black' or 'white'", name);
	}
	lua_pop(L, 1);
	return white;
}

static void update_label(lua_State *L, int index, unsigned slot, bool created, bool inverse)
{
	lv_obj_t *obj = nodes[slot].object;
	lua_getfield(L, index, "text");
	size_t n;
	const char *value = luaL_checklstring(L, -1, &n);
	if (n > 256 || memchr(value, 0, n)) {
		luaL_error(L, "label text too long or contains NUL");
	}
	if (created || strcmp(lv_label_get_text(obj), value)) {
		lv_label_set_text(obj, value);
	}
	lua_pop(L, 1);
	uint8_t scale = (uint8_t)field(L, index, "scale", 1, 1, 4);
	if (created || nodes[slot].scale != scale) {
		nodes[slot].scale = scale;
		lv_obj_set_style_text_font(obj,
					   scale >= 4   ? &lv_font_montserrat_40
					   : scale == 3 ? &lv_font_montserrat_24
					   : scale == 2 ? &lv_font_montserrat_18
							: &lv_font_montserrat_14,
					   0);
	}
	if (created || nodes[slot].inverse != inverse) {
		nodes[slot].inverse = inverse;
		lv_obj_set_style_text_color(obj, inverse ? lv_color_white() : lv_color_black(), 0);
	}
	if (created) {
		lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
	}
	lua_getfield(L, index, "align");
	const char *align_str = luaL_optstring(L, -1, "left");
	uint8_t align = !strcmp(align_str, "center")  ? LV_TEXT_ALIGN_CENTER
			: !strcmp(align_str, "right") ? LV_TEXT_ALIGN_RIGHT
						      : LV_TEXT_ALIGN_LEFT;
	lua_pop(L, 1);
	if (created || nodes[slot].align != align) {
		nodes[slot].align = align;
		lv_obj_set_style_text_align(obj, align, 0);
	}
	int16_t width = (int16_t)field(L, index, "width", 400, 1, 400);
	if (created || nodes[slot].w != width) {
		nodes[slot].w = width;
		lv_obj_set_width(obj, width);
	}
}

static void update_rect(lua_State *L, int index, unsigned slot, bool created, bool inverse)
{
	lv_obj_t *obj = nodes[slot].object;
	int16_t w = (int16_t)field(L, index, "width", 10, 1, 400);
	int16_t h = (int16_t)field(L, index, "height", 10, 1, 312);
	if (created || nodes[slot].w != w || nodes[slot].h != h) {
		nodes[slot].w = w;
		nodes[slot].h = h;
		lv_obj_set_size(obj, w, h);
	}
	if (created || nodes[slot].inverse != inverse) {
		nodes[slot].inverse = inverse;
		lv_obj_set_style_bg_color(obj, inverse ? lv_color_white() : lv_color_black(), 0);
	}
	if (created) {
		lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
	}
}

static void update_circle(lua_State *L, int index, unsigned slot, bool created)
{
	lv_obj_t *obj = nodes[slot].object;
	uint8_t radius = (uint8_t)field(L, index, "radius", 10, 1, 156);
	uint8_t border_width = (uint8_t)field(L, index, "border_width", 1, 0, 16);
	bool border_white = named_color_is_white(L, index, "border_color", "black");
	if (created || nodes[slot].radius != radius) {
		nodes[slot].radius = radius;
		lv_obj_set_size(obj, radius * 2, radius * 2);
		lv_obj_set_style_radius(obj, radius, 0);
	}
	if (created || nodes[slot].border_white != border_white) {
		nodes[slot].border_white = border_white;
		lv_obj_set_style_border_color(
			obj, border_white ? lv_color_white() : lv_color_black(), 0);
	}
	if (created || nodes[slot].border_width != border_width) {
		nodes[slot].border_width = border_width;
		lv_obj_set_style_border_width(obj, border_width, 0);
	}
	if (created) {
		lv_obj_set_style_border_opa(obj, LV_OPA_COVER, 0);
		lv_obj_set_style_border_side(obj, LV_BORDER_SIDE_FULL, 0);
	}
	lua_getfield(L, index, "bg_color");
	bool has_bg = !lua_isnil(L, -1);
	lua_pop(L, 1);
	if (!has_bg) {
		if (created || nodes[slot].has_bg) {
			nodes[slot].has_bg = false;
			lv_obj_set_style_bg_opa(obj, LV_OPA_TRANSP, 0);
		}
	} else {
		bool bg_white = named_color_is_white(L, index, "bg_color", "black");
		if (created || !nodes[slot].has_bg) {
			nodes[slot].has_bg = true;
			lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, 0);
		}
		if (created || nodes[slot].bg_white != bg_white) {
			nodes[slot].bg_white = bg_white;
			lv_obj_set_style_bg_color(
				obj, bg_white ? lv_color_white() : lv_color_black(), 0);
		}
	}
}

static void update_grid(lua_State *L, int index, lv_obj_t *obj, bool created)
{
	int cols = field(L, index, "cols", 100, 1, 100), rows = field(L, index, "rows", 60, 1, 100);
	int scale = field(L, index, "scale", 4, 1, 8);
	if (cols * scale > 400 || rows * scale > 312) {
		luaL_error(L, "grid too large");
	}
	lua_getfield(L, index, "draw_buf");
	bool use_draw_buf = lua_toboolean(L, -1);
	lua_pop(L, 1);
	const char *cells = NULL;
	if (use_draw_buf) {
		int dc = 0, dr = 0;
		cells = companion_rig_draw_buffer(&dc, &dr);
		if (!cells || dc != cols || dr != rows) {
			luaL_error(L, "grid draw_buf size mismatch");
		}
	} else {
		lua_getfield(L, index, "cells");
		size_t n;
		cells = luaL_checklstring(L, -1, &n);
		if (n != (size_t)cols * rows) {
			luaL_error(L, "grid data size mismatch");
		}
	}
	ensure_i1_draw_unit();
	lv_draw_buf_t *draw = lv_canvas_get_draw_buf(obj);
	bool changed = created;
	if (created || draw->header.w != (uint32_t)(cols * scale) ||
	    draw->header.h != (uint32_t)(rows * scale)) {
		lv_canvas_set_buffer(obj, canvas_memory, cols * scale, rows * scale,
				     LV_COLOR_FORMAT_I1);
		lv_draw_buf_set_palette(lv_canvas_get_draw_buf(obj), 0,
					lv_color32_make(0, 0, 0, 255));
		lv_draw_buf_set_palette(lv_canvas_get_draw_buf(obj), 1,
					lv_color32_make(255, 255, 255, 255));
		changed = true;
	}
	/* Pack each source row once without divisions, then replicate vertically. */
	draw = lv_canvas_get_draw_buf(obj);
	canvas_draw_buf = draw;
	const uint32_t stride = draw->header.stride;
	const int out_w = cols * scale;
	const size_t row_bytes = (size_t)((out_w + 7) >> 3);
	uint8_t row_buf[50];
	uint8_t *dst_base = lv_draw_buf_goto_xy(draw, 0, 0);

	for (int sy = 0; sy < rows; ++sy) {
		const char *src_row = cells + sy * cols;
		if (scale == 4 && (cols & 1) == 0) {
			for (int bx = 0; bx < cols / 2; ++bx) {
				uint8_t packed = 0xffU;
				if (src_row[bx * 2] == '1') {
					packed &= 0x0fU;
				}
				if (src_row[bx * 2 + 1] == '1') {
					packed &= 0xf0U;
				}
				row_buf[bx] = packed;
			}
		} else {
			size_t bx = 0;
			uint8_t packed = 0xffU;
			uint8_t mask = 0x80U;
			for (int sx = 0; sx < cols; ++sx) {
				const bool ink = src_row[sx] == '1';
				for (int s = 0; s < scale; ++s) {
					if (ink) {
						packed &= (uint8_t)~mask;
					}
					mask >>= 1;
					if (mask == 0U) {
						row_buf[bx++] = packed;
						packed = 0xffU;
						mask = 0x80U;
					}
				}
			}
			if (mask != 0x80U) {
				row_buf[bx] = packed;
			}
		}
		uint8_t *dst_row = dst_base + (size_t)(sy * scale) * stride;
		if (changed || memcmp(dst_row, row_buf, row_bytes) != 0) {
			changed = true;
			for (int s = 0; s < scale; ++s) {
				memcpy(dst_row + (size_t)s * stride, row_buf, row_bytes);
			}
		}
	}
	if (changed) {
		lv_obj_invalidate(obj);
	}
	if (!use_draw_buf) {
		lua_pop(L, 1);
	}
}

int script_scene_draw(lua_State *L)
{
	luaL_checktype(L, 1, LUA_TTABLE);
	size_t count = lua_rawlen(L, 1);
	if (count > NODE_MAX) {
		return luaL_error(L, "too many widgets (maximum 80)");
	}
	bool canvas_used = false;
	bool order_dirty = false;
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
			memset(&nodes[i], 0, sizeof(nodes[i]));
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
			order_dirty = true;
		}
		lv_obj_t *obj = nodes[i].object;
		if (order_dirty) {
			lv_obj_move_foreground(obj);
		}
		int16_t x = (int16_t)field(L, index, "x", 0, 0, 399);
		int16_t y = (int16_t)field(L, index, "y", 0, 0, 311);
		if (created || nodes[i].x != x || nodes[i].y != y) {
			nodes[i].x = x;
			nodes[i].y = y;
			lv_obj_set_pos(obj, x, y);
		}
		bool inverse = field(L, index, "inverse", 0, 0, 1) != 0;
		switch (kind) {
		case WIDGET_LABEL:
			update_label(L, index, i, created, inverse);
			break;
		case WIDGET_RECT:
			update_rect(L, index, i, created, inverse);
			break;
		case WIDGET_CIRCLE:
			update_circle(L, index, i, created);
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
		memset(&nodes[i], 0, sizeof(nodes[i]));
	}
	node_count = count;
	return 0;
}
