/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "companion_rig.h"

#include <lauxlib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/sys/util.h>

#define DRAW_MAX_COLS 100
#define DRAW_MAX_ROWS 78

/* ---------- Fast 1-bit C pixel grid (hub.draw) ---------- */

/* Keep the 6 KB 1-bit pixel grid in internal SRAM for fast Lua drawing and packing. */
static char draw_buf[DRAW_MAX_COLS * DRAW_MAX_ROWS] __aligned(8);
static int draw_cols = 100;
static int draw_rows = 39;

static int round_f(float v)
{
	return (int)floorf(v + 0.5f);
}

static float clamp_f(float v, float lo, float hi)
{
	return v < lo ? lo : v > hi ? hi : v;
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

const char *companion_rig_draw_buffer(int *cols, int *rows)
{
	if (cols) {
		*cols = draw_cols;
	}
	if (rows) {
		*rows = draw_rows;
	}
	return draw_buf;
}

/* ---------- Universal Skeletal / Keyframe Engine (hub.rig) ---------- */

struct rig_state {
	float x, vx, lift, squash, lean, head, arm_l, arm_r, extra, stride, facing;
	float default_lift;
	uint8_t face;
	int frame;
	int clip_age;
	int clip_dur;
	bool ai_active;
	bool calm;
	char mood[16];
	char cur_act[16];
	char acts[8][16];
	uint8_t act_count;
	uint8_t act_idx;
	char caption[40];
	char pin_text[40];
	unsigned preset_idx;
	struct rig_clip clip;
};

static struct rig_state rig;

uint8_t companion_rig_parse_face(const char *name)
{
	if (!name) {
		return RIG_FACE_NORMAL;
	}
	if (!strcmp(name, "happy") || !strcmp(name, "cheer")) {
		return RIG_FACE_HAPPY;
	}
	if (!strcmp(name, "shock") || !strcmp(name, "alert")) {
		return RIG_FACE_SHOCK;
	}
	if (!strcmp(name, "smug") || !strcmp(name, "cool")) {
		return RIG_FACE_SMUG;
	}
	if (!strcmp(name, "sleep") || !strcmp(name, "zzz")) {
		return RIG_FACE_SLEEP;
	}
	if (!strcmp(name, "dizzy") || !strcmp(name, "crash")) {
		return RIG_FACE_DIZZY;
	}
	if (!strcmp(name, "love") || !strcmp(name, "heart")) {
		return RIG_FACE_LOVE;
	}
	if (!strcmp(name, "blink")) {
		return RIG_FACE_BLINK;
	}
	return RIG_FACE_NORMAL;
}

uint8_t companion_rig_parse_prop_mode(const char *name)
{
	if (!name) {
		return RIG_PROP_NONE;
	}
	if (!strcmp(name, "float")) {
		return RIG_PROP_FLOAT;
	}
	if (!strcmp(name, "orbit")) {
		return RIG_PROP_ORBIT;
	}
	if (!strcmp(name, "head")) {
		return RIG_PROP_HEAD;
	}
	if (!strcmp(name, "fly")) {
		return RIG_PROP_FLY;
	}
	if (!strcmp(name, "bounce")) {
		return RIG_PROP_BOUNCE;
	}
	return RIG_PROP_NONE;
}

static bool in_list(const char *m, const char *const *list)
{
	for (int i = 0; list[i]; ++i) {
		if (!strcmp(m, list[i])) {
			return true;
		}
	}
	return false;
}

static void load_preset_clip(const char *mood, const char *override_cap)
{
	struct rig_clip c;
	memset(&c, 0, sizeof(c));
	float base_x = clamp_f(rig.x, 24.0f, 70.0f);
	float dl = rig.default_lift;
	static const char *const m_sleep[] = {
		"calm", "sleep", "charge", "loaf", "snooze", "hang", "perch", "innocent", NULL,
	};
	static const char *const m_float[] = {
		"fly", "levitate", "chase", "twirl", "orb", NULL,
	};
	static const char *const m_sneak[] = {
		"sneak", "prowl", "slink", "peek", "wash", "dive", NULL,
	};
	static const char *const m_rock[] = {
		"headbang", "rave", "boogie", "juggle", "drum", "opera", "fire", "pollen", NULL,
	};
	static const char *const m_cheer[] = {
		"cheer", "knead", "purr", "dance", "firework", "bloom", "wave", "helmet", NULL,
	};
	static const char *const m_hurry[] = {
		"hurry", "zoom", "zoomies", "strut", "trot", "joust", NULL,
	};
	static const char *const m_alert[] = {
		"alert", "overload", "caught", "bray", "buck", "hatdrop", "shriek", "tail", NULL,
	};
	static const char *const m_rain[] = {
		"rain",    "stubborn", "stare", "sulk", "storm", "glare",
		"stretch", "bow",      "fluff", "tall", NULL,
	};

	if (in_list(mood, m_sleep)) {
		c.kf_count = 3;
		c.kf[0] = (struct rig_keyframe){0,  52,    dl,    0.85f, 0,
						-1, -0.7f, -0.7f, -0.3f, RIG_FACE_SLEEP};
		c.kf[1] = (struct rig_keyframe){40,    52,    dl,    0.80f, 0.05f,
						-1.2f, -0.8f, -0.8f, -0.5f, RIG_FACE_SLEEP};
		c.kf[2] = (struct rig_keyframe){80, 52,    dl,    0.85f, 0,
						-1, -0.7f, -0.7f, -0.3f, RIG_FACE_SLEEP};
		snprintf(c.caption, sizeof(c.caption), "%s",
			 override_cap && override_cap[0] ? override_cap : "Resting... zzz");
	} else if (in_list(mood, m_float)) {
		float d1 = base_x < 50 ? 64.0f : 30.0f;
		float d2 = d1 > 50 ? 34.0f : 62.0f;
		c.kf_count = 4;
		c.kf[0] = (struct rig_keyframe){0,    base_x, dl + 2.0f, 0.95f, -0.2f,
						0.8f, 0.6f,   0.6f,      0.4f,  RIG_FACE_HAPPY};
		c.kf[1] = (struct rig_keyframe){16,   d1,    dl + 7.5f, 1.08f, 0.35f,
						1.8f, 0.95f, -0.2f,     0.9f,  RIG_FACE_HAPPY};
		c.kf[2] = (struct rig_keyframe){32,   d2,    dl + 6.0f, 1.02f, -0.35f,
						1.5f, -0.2f, 0.95f,     -0.8f, RIG_FACE_SMUG};
		c.kf[3] = (struct rig_keyframe){48,   base_x, dl + 2.0f, 0.98f, 0.0f,
						0.6f, 0.5f,   0.5f,      0.3f,  RIG_FACE_NORMAL};
		snprintf(c.caption, sizeof(c.caption), "%s",
			 override_cap && override_cap[0] ? override_cap : "Soaring!");
	} else if (in_list(mood, m_sneak)) {
		float creep = base_x < 50 ? base_x + 12.0f : base_x - 12.0f;
		c.kf_count = 4;
		c.kf[0] = (struct rig_keyframe){0,     base_x, dl,   0.78f, 0.45f,
						-0.8f, -0.4f,  0.2f, -0.5f, RIG_FACE_SMUG};
		c.kf[1] = (struct rig_keyframe){18,    creep, dl,    0.74f, 0.55f,
						-1.0f, 0.3f,  -0.3f, 0.3f,  RIG_FACE_SMUG};
		c.kf[2] = (struct rig_keyframe){30,   creep, dl + 2.5f, 1.12f, -0.2f,
						2.2f, 0.8f,  0.8f,      0.9f,  RIG_FACE_SHOCK};
		c.kf[3] = (struct rig_keyframe){46,   creep, dl,   0.86f, 0.1f,
						0.2f, -0.2f, 0.2f, -0.2f, RIG_FACE_NORMAL};
		snprintf(c.caption, sizeof(c.caption), "%s",
			 override_cap && override_cap[0] ? override_cap : "Sneaking...");
	} else if (in_list(mood, m_rock)) {
		/* Expressive wind-up & punchline beat (headbang / fire sneeze / opera / juggle). */
		c.kf_count = 5;
		c.kf[0] = (struct rig_keyframe){0,    base_x, dl,   0.90f, -0.25f,
						0.5f, -0.3f,  0.3f, 0.2f,  RIG_FACE_NORMAL};
		c.kf[1] = (struct rig_keyframe){12,    base_x, dl,    0.72f, -0.55f,
						-1.5f, -0.8f,  -0.8f, -0.8f, RIG_FACE_SMUG};
		c.kf[2] = (struct rig_keyframe){20,   base_x + 2, dl + 4.5f, 1.22f, 0.65f,
						4.2f, 1.0f,       1.0f,      1.0f,  RIG_FACE_HAPPY};
		c.kf[3] = (struct rig_keyframe){34,   base_x - 2, dl + 2.5f, 0.84f, -0.45f,
						1.5f, 0.9f,       -0.4f,     0.9f,  RIG_FACE_HAPPY};
		c.kf[4] = (struct rig_keyframe){48,   base_x, dl,   1.0f, 0.0f,
						0.5f, 0.2f,   0.2f, 0.3f, RIG_FACE_HAPPY};
		snprintf(c.caption, sizeof(c.caption), "%s",
			 override_cap && override_cap[0] ? override_cap : "Showtime!");
	} else if (in_list(mood, m_cheer)) {
		c.kf_count = 5;
		c.kf[0] = (struct rig_keyframe){0, base_x, dl,   0.8f, -0.2f,
						0, -0.4f,  0.8f, 0.4f, RIG_FACE_HAPPY};
		c.kf[1] = (struct rig_keyframe){12,   base_x + 4, dl + 5, 1.15f, 0.3f,
						3.0f, 1.0f,       -0.3f,  1.0f,  RIG_FACE_HAPPY};
		c.kf[2] = (struct rig_keyframe){24,   base_x - 4, dl,   0.82f, -0.3f,
						1.0f, -0.3f,      1.0f, 0.6f,  RIG_FACE_LOVE};
		c.kf[3] = (struct rig_keyframe){36,   base_x + 3, dl + 4, 1.12f, 0.2f,
						2.5f, 0.9f,       0.9f,   1.0f,  RIG_FACE_HAPPY};
		c.kf[4] = (struct rig_keyframe){48,   base_x, dl,   1.0f, 0,
						0.5f, 0.2f,   0.2f, 0.4f, RIG_FACE_HAPPY};
		snprintf(c.caption, sizeof(c.caption), "%s",
			 override_cap && override_cap[0] ? override_cap : "Happy dance!");
	} else if (in_list(mood, m_hurry)) {
		float d1 = base_x < 48 ? 68.0f : 26.0f;
		float d2 = d1 > 48 ? 28.0f : 66.0f;
		float air = (!strcmp(mood, "fly") || !strcmp(mood, "levitate") ||
			     !strcmp(mood, "chase"))
				    ? dl + 6.0f
				    : dl + 2.0f;
		c.kf_count = 3;
		c.kf[0] = (struct rig_keyframe){0,    base_x, dl,   0.9f, 0.5f,
						1.0f, -0.6f,  0.7f, 0.8f, RIG_FACE_SMUG};
		c.kf[1] = (struct rig_keyframe){18,   d1,   air,   1.05f, 0.7f,
						1.8f, 0.7f, -0.6f, 1.0f,  RIG_FACE_SHOCK};
		c.kf[2] = (struct rig_keyframe){38,   d2,    dl,   0.95f, -0.6f,
						1.2f, -0.6f, 0.7f, 0.8f,  RIG_FACE_SMUG};
		snprintf(c.caption, sizeof(c.caption), "%s",
			 override_cap && override_cap[0] ? override_cap : "Zooming!");
	} else if (in_list(mood, m_alert)) {
		c.kf_count = 5;
		c.kf[0] = (struct rig_keyframe){0, base_x, dl,   0.72f, 0,
						0, 0.2f,   0.2f, 0.5f,  RIG_FACE_SHOCK};
		c.kf[1] = (struct rig_keyframe){8,    base_x, dl + 7, 1.22f, -0.2f,
						4.8f, 1.0f,   1.0f,   1.0f,  RIG_FACE_SHOCK};
		c.kf[2] = (struct rig_keyframe){18,   base_x + 3, dl + 2, 0.88f, 0.3f,
						3.2f, 0.9f,       0.4f,   -1.0f, RIG_FACE_DIZZY};
		c.kf[3] = (struct rig_keyframe){28,   base_x - 3, dl + 5, 1.15f, -0.3f,
						4.4f, 0.4f,       0.9f,   1.0f,  RIG_FACE_SHOCK};
		c.kf[4] = (struct rig_keyframe){40,   base_x, dl,   1.0f, 0,
						1.0f, 0.5f,   0.5f, 0.5f, RIG_FACE_SHOCK};
		snprintf(c.caption, sizeof(c.caption), "%s",
			 override_cap && override_cap[0] ? override_cap : "Whoa!! Alert!!");
	} else if (in_list(mood, m_rain)) {
		c.kf_count = 3;
		c.kf[0] = (struct rig_keyframe){0,     base_x, dl,    0.86f, -0.2f,
						-0.8f, -0.4f,  -0.4f, -0.4f, RIG_FACE_NORMAL};
		c.kf[1] = (struct rig_keyframe){20,    base_x, dl,    0.82f, 0.2f,
						-1.0f, -0.2f,  -0.2f, -0.7f, RIG_FACE_SMUG};
		c.kf[2] = (struct rig_keyframe){40,    base_x, dl,    0.86f, -0.1f,
						-0.6f, -0.4f,  -0.4f, -0.4f, RIG_FACE_NORMAL};
		snprintf(c.caption, sizeof(c.caption), "%s",
			 override_cap && override_cap[0] ? override_cap : "Keeping watch...");
	} else {
		/* Lively rotating idle presets so offline/between-AI movement stays expressive. */
		unsigned p = rig.preset_idx++ % 5;
		if (p == 0) {
			float dest = base_x < 50 ? 64.0f : 32.0f;
			c.kf_count = 3;
			c.kf[0] = (struct rig_keyframe){0, base_x, dl,   1.0f, 0,
							0, -0.2f,  0.2f, 0.2f, RIG_FACE_NORMAL};
			c.kf[1] = (struct rig_keyframe){22,   dest, dl + 1, 1.04f, 0.25f,
							1.2f, 0.4f, -0.3f,  0.7f,  RIG_FACE_HAPPY};
			c.kf[2] = (struct rig_keyframe){40,   dest, dl,   0.96f, 0,
							0.2f, 0.1f, 0.8f, 0.3f,  RIG_FACE_NORMAL};
			snprintf(c.caption, sizeof(c.caption), "%s",
				 override_cap && override_cap[0] ? override_cap
								 : "Exploring desk...");
		} else if (p == 1) {
			c.kf_count = 4;
			c.kf[0] = (struct rig_keyframe){0, base_x, dl,   0.85f, 0,
							0, 0.2f,   0.2f, 0.3f,  RIG_FACE_HAPPY};
			c.kf[1] =
				(struct rig_keyframe){12,   base_x, dl + 5, 1.15f, 0.15f,
						      2.8f, 1.0f,   -0.2f,  0.9f,  RIG_FACE_HAPPY};
			c.kf[2] =
				(struct rig_keyframe){24,   base_x, dl + 4, 1.10f, -0.15f,
						      2.2f, -0.2f,  1.0f,   -0.9f, RIG_FACE_HAPPY};
			c.kf[3] = (struct rig_keyframe){38, base_x, dl, 1.0f, 0,
							0,  0,      0,  0.2f, RIG_FACE_NORMAL};
			snprintf(c.caption, sizeof(c.caption), "%s",
				 override_cap && override_cap[0] ? override_cap : "Hop! Hop!");
		} else if (p == 2) {
			c.kf_count = 3;
			c.kf[0] = (struct rig_keyframe){0,    base_x, dl,   0.92f, -0.35f,
							1.5f, -0.5f,  0.6f, 0.9f,  RIG_FACE_SMUG};
			c.kf[1] = (struct rig_keyframe){20,    base_x + 6,     dl,   0.92f,
							0.35f, 2.0f,           0.6f, -0.5f,
							-0.9f, RIG_FACE_NORMAL};
			c.kf[2] = (struct rig_keyframe){38,   base_x, dl, 1.0f, 0,
							0.3f, 0,      0,  0.2f, RIG_FACE_HAPPY};
			snprintf(c.caption, sizeof(c.caption), "%s",
				 override_cap && override_cap[0] ? override_cap
								 : "Supervising you");
		} else if (p == 3) {
			c.kf_count = 4;
			c.kf[0] = (struct rig_keyframe){
				0, base_x, dl, 0.85f, 0, -0.5f, 0.4f, 0.4f, 0.5f, RIG_FACE_NORMAL};
			c.kf[1] = (struct rig_keyframe){14,   base_x, dl + 2, 1.08f, 0.1f,
							3.2f, 0.8f,   0.8f,   1.0f,  RIG_FACE_SMUG};
			c.kf[2] = (struct rig_keyframe){28,   base_x, dl,   0.95f, -0.1f,
							1.0f, -0.2f,  0.9f, -0.5f, RIG_FACE_HAPPY};
			c.kf[3] = (struct rig_keyframe){40, base_x, dl, 1.0f, 0,
							0,  0,      0,  0.1f, RIG_FACE_NORMAL};
			snprintf(c.caption, sizeof(c.caption), "%s",
				 override_cap && override_cap[0] ? override_cap : "Stretch break!");
		} else {
			float dest = base_x > 50 ? 34.0f : 62.0f;
			c.kf_count = 3;
			c.kf[0] = (struct rig_keyframe){0,    base_x, dl,    0.95f, 0.2f,
							0.5f, 0.3f,   -0.3f, 0.4f,  RIG_FACE_HAPPY};
			c.kf[1] = (struct rig_keyframe){20,   dest, dl + 3, 1.1f, -0.2f,
							2.0f, 0.9f, 0.9f,   0.9f, RIG_FACE_LOVE};
			c.kf[2] = (struct rig_keyframe){38, dest, dl,   1.0f, 0,
							0,  0.1f, 0.1f, 0.2f, RIG_FACE_NORMAL};
			snprintf(c.caption, sizeof(c.caption), "%s",
				 override_cap && override_cap[0] ? override_cap
								 : "Ready for anything");
		}
	}

	rig.clip = c;
	rig.clip_age = 0;
	rig.clip_dur = c.kf_count > 0 ? c.kf[c.kf_count - 1].t : 40;
	if (rig.clip_dur < 10) {
		rig.clip_dur = 40;
	}
	snprintf(rig.caption, sizeof(rig.caption), "%s", c.caption);
}

void companion_rig_reset(void)
{
	memset(&rig, 0, sizeof(rig));
	rig.x = 50.0f;
	rig.squash = 1.0f;
	rig.facing = 1.0f;
	snprintf(rig.mood, sizeof(rig.mood), "idle");
	snprintf(rig.cur_act, sizeof(rig.cur_act), "idle");
	draw_cols = 100;
	draw_rows = 39;
	memset(draw_buf, '0', sizeof(draw_buf));
	load_preset_clip("idle", NULL);
}

void companion_rig_play_clip(const struct rig_clip *clip)
{
	if (!clip || clip->kf_count < 2) {
		return;
	}
	rig.clip = *clip;
	rig.clip_age = 0;
	rig.clip_dur = clip->kf[clip->kf_count - 1].t;
	if (rig.clip_dur < 12) {
		rig.clip_dur = 60;
	}
	rig.ai_active = true;
	rig.calm = false;
	if (clip->caption[0]) {
		snprintf(rig.caption, sizeof(rig.caption), "%s", clip->caption);
		snprintf(rig.pin_text, sizeof(rig.pin_text), "%s", clip->caption);
	}
}

static void rig_step_internal(bool has_focus, float focus_x, bool has_avoid, float avoid_x)
{
	rig.frame++;
	rig.clip_age++;
	if (rig.clip_age > rig.clip_dur) {
		if (rig.ai_active) {
			rig.ai_active = false;
			rig.clip.prop_mode = RIG_PROP_NONE;
			rig.pin_text[0] = '\0';
		}
		if (rig.calm) {
			snprintf(rig.cur_act, sizeof(rig.cur_act), "calm");
		} else if (!strcmp(rig.mood, "idle") && rig.act_count > 0) {
			const char *next_a = rig.acts[rig.act_idx % rig.act_count];
			rig.act_idx++;
			snprintf(rig.cur_act, sizeof(rig.cur_act), "%.15s", next_a);
		} else {
			snprintf(rig.cur_act, sizeof(rig.cur_act), "%.15s", rig.mood);
		}
		load_preset_clip(rig.cur_act, rig.pin_text[0] ? rig.pin_text : NULL);
	}

	const struct rig_clip *c = &rig.clip;
	if (c->kf_count < 1) {
		return;
	}
	/* Locate enclosing keyframe pair [a, b] and apply cubic smoothstep easing. */
	const struct rig_keyframe *a = &c->kf[0];
	const struct rig_keyframe *b = &c->kf[c->kf_count - 1];
	for (uint8_t i = 0; i + 1 < c->kf_count; ++i) {
		if (rig.clip_age >= c->kf[i].t && rig.clip_age <= c->kf[i + 1].t) {
			a = &c->kf[i];
			b = &c->kf[i + 1];
			break;
		}
	}
	float span = (float)(b->t - a->t);
	float u = span > 0.5f ? clamp_f((float)(rig.clip_age - a->t) / span, 0.0f, 1.0f) : 1.0f;
	float e = u * u * (3.0f - 2.0f * u);

	float target_x = a->x + (b->x - a->x) * e;
	if (has_focus && !rig.ai_active) {
		target_x = clamp_f(focus_x, 18.0f, 76.0f);
	}
	if (has_avoid) {
		float left_hi = avoid_x - 24.0f;
		float right_lo = avoid_x + 24.0f;
		if (target_x > left_hi && target_x < right_lo) {
			if (right_lo <= 78.0f &&
			    (left_hi < 18.0f || (78.0f - right_lo) >= (left_hi - 18.0f))) {
				target_x = right_lo;
			} else if (left_hi >= 18.0f) {
				target_x = left_hi;
			}
		}
	}
	float prev_x = rig.x;
	rig.x += (clamp_f(target_x, 18.0f, 80.0f) - rig.x) * (rig.ai_active ? 0.35f : 0.22f);
	if (has_avoid) {
		float left_hi = avoid_x - 22.0f;
		float right_lo = avoid_x + 22.0f;
		if (rig.x > left_hi && rig.x < right_lo) {
			if (target_x >= avoid_x && right_lo <= 78.0f) {
				rig.x = right_lo;
			} else if (left_hi >= 18.0f) {
				rig.x = left_hi;
			}
		}
	}
	rig.vx = rig.x - prev_x;
	rig.stride += fabsf(rig.vx) * 0.65f;
	if (fabsf(rig.vx) > 0.15f) {
		float want_face = rig.vx > 0.0f ? 1.0f : -1.0f;
		rig.facing += (want_face - rig.facing) * 0.3f;
	} else if (has_avoid && fabsf(avoid_x - rig.x) > 4.0f) {
		float want_face = avoid_x > rig.x ? 1.0f : -1.0f;
		rig.facing += (want_face - rig.facing) * 0.25f;
	} else if (has_focus && fabsf(focus_x - rig.x) > 5.0f) {
		float want_face = focus_x > rig.x ? 1.0f : -1.0f;
		rig.facing += (want_face - rig.facing) * 0.25f;
	}

	rig.lift = clamp_f(a->lift + (b->lift - a->lift) * e, 0.0f, 14.0f);
	rig.squash = clamp_f(a->squash + (b->squash - a->squash) * e, 0.6f, 1.3f);
	rig.lean = clamp_f(a->lean + (b->lean - a->lean) * e, -1.0f, 1.0f);
	rig.head = clamp_f(a->head + (b->head - a->head) * e, -2.0f, 6.0f);
	rig.arm_l = clamp_f(a->arm_l + (b->arm_l - a->arm_l) * e, -1.0f, 1.0f);
	rig.arm_r = clamp_f(a->arm_r + (b->arm_r - a->arm_r) * e, -1.0f, 1.0f);
	rig.extra = clamp_f(a->extra + (b->extra - a->extra) * e, -1.0f, 1.0f);
	rig.face = (u < 0.85f) ? a->face : b->face;
	if (rig.face == RIG_FACE_NORMAL && (rig.frame % 42) >= 40) {
		rig.face = RIG_FACE_BLINK;
	}
}

static void push_pose_into_table(lua_State *L, int tbl_idx)
{
	lua_pushnumber(L, (double)rig.x);
	lua_setfield(L, tbl_idx, "x");
	lua_pushnumber(L, (double)rig.vx);
	lua_setfield(L, tbl_idx, "vx");
	lua_pushnumber(L, (double)rig.lift);
	lua_setfield(L, tbl_idx, "lift");
	lua_pushnumber(L, (double)rig.squash);
	lua_setfield(L, tbl_idx, "squash");
	lua_pushnumber(L, (double)rig.lean);
	lua_setfield(L, tbl_idx, "lean");
	lua_pushnumber(L, (double)rig.head);
	lua_setfield(L, tbl_idx, "head");
	lua_pushnumber(L, (double)rig.arm_l);
	lua_setfield(L, tbl_idx, "arm_l");
	lua_pushnumber(L, (double)rig.arm_r);
	lua_setfield(L, tbl_idx, "arm_r");
	lua_pushnumber(L, (double)rig.extra);
	lua_setfield(L, tbl_idx, "extra");
	lua_pushnumber(L, (double)rig.stride);
	lua_setfield(L, tbl_idx, "stride");
	lua_pushnumber(L, (double)rig.facing);
	lua_setfield(L, tbl_idx, "facing");
	lua_pushinteger(L, rig.face);
	lua_setfield(L, tbl_idx, "face");
	lua_pushinteger(L, rig.frame);
	lua_setfield(L, tbl_idx, "frame");
	lua_pushinteger(L, rig.clip_age);
	lua_setfield(L, tbl_idx, "age");
	lua_pushinteger(L, rig.clip_dur > 0 ? rig.clip_dur : 48);
	lua_setfield(L, tbl_idx, "dur");
	lua_pushboolean(L, rig.ai_active);
	lua_setfield(L, tbl_idx, "ai");
	lua_pushstring(L, rig.cur_act[0] ? rig.cur_act : rig.mood);
	lua_setfield(L, tbl_idx, "mood");
}

static int lua_rig_reset(lua_State *L)
{
	float def_lift = (float)luaL_optnumber(L, 1, 0.0);
	companion_rig_reset();
	rig.default_lift = clamp_f(def_lift, 0.0f, 12.0f);
	return 0;
}

static int lua_rig_set_mood(lua_State *L)
{
	const char *m = luaL_optstring(L, 1, "idle");
	const char *txt = lua_isstring(L, 2) ? lua_tostring(L, 2) : NULL;
	rig.ai_active = false;
	rig.clip.prop_mode = RIG_PROP_NONE;
	if (!strcmp(m, "calm")) {
		rig.calm = true;
		snprintf(rig.mood, sizeof(rig.mood), "calm");
		snprintf(rig.cur_act, sizeof(rig.cur_act), "calm");
		snprintf(rig.pin_text, sizeof(rig.pin_text), "%s", txt ? txt : "Standby...");
	} else if (!strcmp(m, "lively") || !strcmp(m, "idle")) {
		rig.calm = false;
		snprintf(rig.mood, sizeof(rig.mood), "idle");
		if (rig.act_count > 0) {
			snprintf(rig.cur_act, sizeof(rig.cur_act), "%.15s",
				 rig.acts[rig.act_idx % rig.act_count]);
			rig.act_idx++;
		} else {
			snprintf(rig.cur_act, sizeof(rig.cur_act), "idle");
		}
		if (txt && txt[0]) {
			snprintf(rig.pin_text, sizeof(rig.pin_text), "%s", txt);
		} else {
			rig.pin_text[0] = '\0';
		}
	} else {
		rig.calm = false;
		snprintf(rig.mood, sizeof(rig.mood), "%.15s", m);
		snprintf(rig.cur_act, sizeof(rig.cur_act), "%.15s", m);
		if (txt && txt[0]) {
			snprintf(rig.pin_text, sizeof(rig.pin_text), "%s", txt);
		} else {
			rig.pin_text[0] = '\0';
		}
	}
	load_preset_clip(rig.cur_act, rig.pin_text[0] ? rig.pin_text : NULL);
	return 0;
}

static int lua_rig_set_acts(lua_State *L)
{
	luaL_checktype(L, 1, LUA_TTABLE);
	int n = MIN(8, (int)lua_rawlen(L, 1));
	rig.act_count = 0;
	rig.act_idx = 0;
	for (int i = 0; i < n; ++i) {
		lua_rawgeti(L, 1, i + 1);
		if (lua_isstring(L, -1)) {
			snprintf(rig.acts[rig.act_count], sizeof(rig.acts[0]), "%.15s",
				 lua_tostring(L, -1));
			rig.act_count++;
		}
		lua_pop(L, 1);
	}
	if (!strcmp(rig.mood, "idle") && !rig.calm && rig.act_count > 0) {
		snprintf(rig.cur_act, sizeof(rig.cur_act), "%.15s", rig.acts[0]);
		rig.act_idx = 1;
		load_preset_clip(rig.cur_act, rig.pin_text[0] ? rig.pin_text : NULL);
	}
	return 0;
}

static float get_kf_num(lua_State *L, int idx, const char *key, float def)
{
	lua_getfield(L, idx, key);
	float v = lua_isnumber(L, -1) ? (float)lua_tonumber(L, -1) : def;
	lua_pop(L, 1);
	return v;
}

static int lua_rig_play_clip(lua_State *L)
{
	luaL_checktype(L, 1, LUA_TTABLE);
	struct rig_clip c;
	memset(&c, 0, sizeof(c));

	lua_getfield(L, 1, "caption");
	if (lua_isstring(L, -1)) {
		snprintf(c.caption, sizeof(c.caption), "%.39s", lua_tostring(L, -1));
	}
	lua_pop(L, 1);

	lua_getfield(L, 1, "prop_mode");
	if (lua_isstring(L, -1)) {
		c.prop_mode = companion_rig_parse_prop_mode(lua_tostring(L, -1));
	}
	lua_pop(L, 1);

	lua_getfield(L, 1, "prop");
	if (lua_istable(L, -1)) {
		int rows = MIN(8, (int)lua_rawlen(L, -1));
		for (int r = 0; r < rows; ++r) {
			lua_rawgeti(L, -1, r + 1);
			const char *s = lua_tostring(L, -1);
			uint8_t bits = 0;
			for (int col = 0; s && s[col] && col < 8; ++col) {
				if (s[col] == '1' || s[col] == '#') {
					bits |= (uint8_t)(0x80U >> col);
				}
			}
			c.prop_rows[r] = bits;
			lua_pop(L, 1);
		}
	}
	lua_pop(L, 1);

	lua_getfield(L, 1, "kf");
	if (lua_istable(L, -1)) {
		int n = MIN(RIG_MAX_KEYFRAMES, (int)lua_rawlen(L, -1));
		uint16_t prev_t = 0;
		for (int i = 0; i < n; ++i) {
			lua_rawgeti(L, -1, i + 1);
			if (lua_istable(L, -1)) {
				int kidx = lua_gettop(L);
				int t = (int)get_kf_num(L, kidx, "t", (float)(i * 18));
				if (i == 0) {
					t = 0;
				} else if (t <= (int)prev_t) {
					t = (int)prev_t + 10;
				}
				if (t > 120) {
					t = 120;
				}
				prev_t = (uint16_t)t;
				c.kf[c.kf_count].t = prev_t;
				c.kf[c.kf_count].x =
					clamp_f(get_kf_num(L, kidx, "x", rig.x), 18, 80);
				c.kf[c.kf_count].lift =
					clamp_f(get_kf_num(L, kidx, "lift", 0), 0, 14);
				c.kf[c.kf_count].squash =
					clamp_f(get_kf_num(L, kidx, "squash", 1.0f), 0.6f, 1.3f);
				c.kf[c.kf_count].lean =
					clamp_f(get_kf_num(L, kidx, "lean", 0), -1.0f, 1.0f);
				c.kf[c.kf_count].head =
					clamp_f(get_kf_num(L, kidx, "head", 0), -2.0f, 6.0f);
				c.kf[c.kf_count].arm_l =
					clamp_f(get_kf_num(L, kidx, "arm_l", 0), -1.0f, 1.0f);
				c.kf[c.kf_count].arm_r =
					clamp_f(get_kf_num(L, kidx, "arm_r", 0), -1.0f, 1.0f);
				c.kf[c.kf_count].extra =
					clamp_f(get_kf_num(L, kidx, "extra", 0), -1.0f, 1.0f);
				lua_getfield(L, kidx, "face");
				c.kf[c.kf_count].face =
					lua_isstring(L, -1)
						? companion_rig_parse_face(lua_tostring(L, -1))
						: (uint8_t)luaL_optinteger(L, -1, 0);
				lua_pop(L, 1);
				c.kf_count++;
			}
			lua_pop(L, 1);
		}
	}
	lua_pop(L, 1);

	if (c.kf_count >= 2) {
		companion_rig_play_clip(&c);
		lua_pushboolean(L, 1);
	} else {
		lua_pushboolean(L, 0);
	}
	return 1;
}

static int lua_rig_step(lua_State *L)
{
	int pose_idx = lua_istable(L, 1) ? 1 : 0;
	int opts_idx = 2;
	bool has_focus = false;
	bool has_avoid = false;
	float focus_x = rig.x;
	float avoid_x = 0.0f;
	if (lua_istable(L, opts_idx)) {
		lua_getfield(L, opts_idx, "focus_x");
		if (lua_isnumber(L, -1)) {
			has_focus = true;
			focus_x = (float)lua_tonumber(L, -1);
		}
		lua_pop(L, 1);
		lua_getfield(L, opts_idx, "avoid_x");
		if (lua_isnumber(L, -1)) {
			has_avoid = true;
			avoid_x = (float)lua_tonumber(L, -1);
		}
		lua_pop(L, 1);
	}
	rig_step_internal(has_focus, focus_x, has_avoid, avoid_x);
	if (pose_idx) {
		push_pose_into_table(L, pose_idx);
		lua_pushvalue(L, pose_idx);
	} else {
		lua_newtable(L);
		push_pose_into_table(L, lua_gettop(L));
	}
	return 1;
}

static int lua_rig_caption(lua_State *L)
{
	if (rig.pin_text[0]) {
		lua_pushstring(L, rig.pin_text);
	} else if (lua_isstring(L, 1)) {
		lua_pushvalue(L, 1);
	} else {
		lua_pushstring(L, rig.caption);
	}
	return 1;
}

static int lua_rig_draw_prop(lua_State *L)
{
	/* Intentionally kept as a no-op: handcrafted skin quirks replace noisy AI 8x8 blobs. */
	ARG_UNUSED(L);
	return 0;
}

void companion_rig_register_lua(lua_State *L)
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

	lua_newtable(L);
	const luaL_Reg rig_funcs[] = {
		{"reset", lua_rig_reset},         {"set_mood", lua_rig_set_mood},
		{"set_acts", lua_rig_set_acts},   {"play_clip", lua_rig_play_clip},
		{"step", lua_rig_step},           {"caption", lua_rig_caption},
		{"draw_prop", lua_rig_draw_prop}, {NULL, NULL},
	};
	luaL_setfuncs(L, rig_funcs, 0);
	lua_setfield(L, -2, "rig");
}
