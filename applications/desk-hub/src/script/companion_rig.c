/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "companion_rig.h"

#include "draw_buf.h"

#include <lauxlib.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

static float clamp_f(float v, float lo, float hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

const char *companion_rig_draw_buffer(int *cols, int *rows)
{
	return draw_buf_data(cols, rows);
}

/* ---------- Universal Skeletal / Keyframe Engine (hub.rig) ---------- */

static struct companion_rig default_rig;

#define RIG_CUE_COUNT 9
static const char *const rig_cue_keys[RIG_CUE_COUNT] = {
	"open", "sad", "worried", "panic", "hurry", "cheer", "quiet", "night", "rain",
};
static K_MUTEX_DEFINE(cue_acts_lock);
static char rig_cue_acts[RIG_CUE_COUNT][128];

static bool token_in_pipe_list(const char *list, const char *tok)
{
	if (!list || !list[0] || !tok || !tok[0]) {
		return false;
	}
	size_t tlen = strlen(tok);
	const char *p = list;
	while (*p) {
		const char *bar = strchr(p, '|');
		size_t len = bar ? (size_t)(bar - p) : strlen(p);
		if (len == tlen && strncmp(p, tok, len) == 0) {
			return true;
		}
		if (!bar) {
			break;
		}
		p = bar + 1;
	}
	return false;
}

static void append_unique_act(char *dst, size_t cap, const char *act)
{
	if (!dst || cap == 0 || !act || !act[0] || token_in_pipe_list(dst, act)) {
		return;
	}
	size_t cur = strlen(dst);
	size_t alen = strlen(act);
	size_t need = (cur > 0 ? 1U : 0U) + alen;
	if (cur + need >= cap) {
		return;
	}
	if (cur > 0) {
		dst[cur++] = '|';
	}
	memcpy(dst + cur, act, alen);
	dst[cur + alen] = '\0';
}

static void merge_pipe_list(char *dst, size_t cap, const char *src)
{
	const char *p = src;
	while (p && *p) {
		const char *bar = strchr(p, '|');
		size_t len = bar ? (size_t)(bar - p) : strlen(p);
		if (len > 0 && len < 16) {
			char tok[16];
			memcpy(tok, p, len);
			tok[len] = '\0';
			append_unique_act(dst, cap, tok);
		}
		if (!bar) {
			break;
		}
		p = bar + 1;
	}
}

void companion_rig_get_cue_acts(const char *cue_name, char *out, size_t cap)
{
	if (!out || cap == 0) {
		return;
	}
	out[0] = '\0';
	k_mutex_lock(&cue_acts_lock, K_FOREVER);
	const char *found = NULL;
	if (cue_name && cue_name[0]) {
		for (int i = 0; i < RIG_CUE_COUNT; ++i) {
			if (!strcmp(cue_name, rig_cue_keys[i])) {
				if (rig_cue_acts[i][0]) {
					found = rig_cue_acts[i];
				}
				break;
			}
		}
	}
	if (!found && rig_cue_acts[0][0]) {
		found = rig_cue_acts[0];
	}
	if (found) {
		snprintf(out, cap, "%s", found);
	}
	k_mutex_unlock(&cue_acts_lock);
}

static void begin_blend(struct companion_rig *r, int dur)
{
	if (r->frame <= 0 || dur <= 0) {
		r->blend_age = 0;
		r->blend_dur = 0;
		return;
	}
	r->blend_lift = r->lift;
	r->blend_squash = r->squash;
	r->blend_lean = r->lean;
	r->blend_head = r->head;
	r->blend_arm_l = r->arm_l;
	r->blend_arm_r = r->arm_r;
	r->blend_extra = r->extra;
	r->blend_age = 0;
	r->blend_dur = dur;
}

uint8_t companion_rig_parse_face(const char *name)
{
	if (!name) {
		return RIG_FACE_NORMAL;
	}
	if (!strcmp(name, "happy") || !strcmp(name, "cheer")) {
		return RIG_FACE_HAPPY;
	}
	if (!strcmp(name, "shock") || !strcmp(name, "alert") || !strcmp(name, "panic")) {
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
	if (!strcmp(name, "sad") || !strcmp(name, "loss") || !strcmp(name, "behind") ||
	    !strcmp(name, "down") || !strcmp(name, "cry") || !strcmp(name, "gloom") ||
	    !strcmp(name, "worried")) {
		return RIG_FACE_SAD;
	}
	return RIG_FACE_NORMAL;
}

uint8_t companion_rig_parse_choreo(const char *name)
{
	if (!name) {
		return RIG_CHOREO_NONE;
	}
	if (!strcmp(name, "hop_cheer") || !strcmp(name, "hop")) {
		return RIG_CHOREO_HOP_CHEER;
	}
	if (!strcmp(name, "pace_worry") || !strcmp(name, "pace")) {
		return RIG_CHOREO_PACE_WORRY;
	}
	if (!strcmp(name, "droop_sigh") || !strcmp(name, "droop") || !strcmp(name, "sad")) {
		return RIG_CHOREO_DROOP_SIGH;
	}
	if (!strcmp(name, "dash_panic") || !strcmp(name, "dash") || !strcmp(name, "panic")) {
		return RIG_CHOREO_DASH_PANIC;
	}
	if (!strcmp(name, "startle_jump") || !strcmp(name, "startle") || !strcmp(name, "jump")) {
		return RIG_CHOREO_STARTLE_JUMP;
	}
	if (!strcmp(name, "hover_swoop") || !strcmp(name, "swoop") || !strcmp(name, "roam")) {
		return RIG_CHOREO_HOVER_SWOOP;
	}
	if (!strcmp(name, "peek_shy") || !strcmp(name, "sneak") || !strcmp(name, "peek")) {
		return RIG_CHOREO_PEEK_SHY;
	}
	if (!strcmp(name, "bask_calm") || !strcmp(name, "chill") || !strcmp(name, "calm")) {
		return RIG_CHOREO_BASK_CALM;
	}
	if (!strcmp(name, "show_off") || !strcmp(name, "proud") || !strcmp(name, "stretch")) {
		return RIG_CHOREO_SHOW_OFF;
	}
	if (!strcmp(name, "loop_twirl") || !strcmp(name, "twirl")) {
		return RIG_CHOREO_LOOP_TWIRL;
	}
	return RIG_CHOREO_NONE;
}

const char *companion_rig_choreo_name(uint8_t choreo)
{
	switch (choreo) {
	case RIG_CHOREO_HOP_CHEER:
		return "hop_cheer";
	case RIG_CHOREO_PACE_WORRY:
		return "pace_worry";
	case RIG_CHOREO_DROOP_SIGH:
		return "droop_sigh";
	case RIG_CHOREO_DASH_PANIC:
		return "dash_panic";
	case RIG_CHOREO_STARTLE_JUMP:
		return "startle_jump";
	case RIG_CHOREO_HOVER_SWOOP:
		return "hover_swoop";
	case RIG_CHOREO_PEEK_SHY:
		return "peek_shy";
	case RIG_CHOREO_BASK_CALM:
		return "bask_calm";
	case RIG_CHOREO_SHOW_OFF:
		return "show_off";
	case RIG_CHOREO_LOOP_TWIRL:
		return "loop_twirl";
	default:
		return "none";
	}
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

static void build_choreo_clip(const struct companion_rig *r, uint8_t choreo, float base_x,
			      float target_x, struct rig_clip *c)
{
	memset(c, 0, sizeof(*c));
	float dl = r->default_lift;
	float tx = clamp_f(target_x, 22.0f, 74.0f);
	float d1 =
		tx < 48.0f ? clamp_f(tx + 16.0f, 24.0f, 72.0f) : clamp_f(tx - 16.0f, 24.0f, 72.0f);

	switch (choreo) {
	case RIG_CHOREO_HOP_CHEER:
		c->kf_count = 5;
		c->kf[0] = (struct rig_keyframe){0,     base_x, dl,   0.76f, -0.20f,
						 -0.4f, -0.4f,  0.4f, 0.3f,  RIG_FACE_HAPPY};
		c->kf[1] = (struct rig_keyframe){8,    tx + 3.0f, dl + 6.5f, 1.20f, 0.25f,
						 3.6f, 1.0f,      1.0f,      1.0f,  RIG_FACE_HAPPY};
		c->kf[2] = (struct rig_keyframe){18,   tx,    dl,   0.78f, -0.15f,
						 0.6f, -0.2f, 0.8f, 0.6f,  RIG_FACE_LOVE};
		c->kf[3] = (struct rig_keyframe){28,   tx - 3.0f, dl + 5.0f, 1.15f, 0.20f,
						 3.0f, 0.9f,      -0.3f,     1.0f,  RIG_FACE_HAPPY};
		c->kf[4] = (struct rig_keyframe){42,   tx,   dl,   1.0f, 0.0f,
						 0.4f, 0.2f, 0.2f, 0.4f, RIG_FACE_HAPPY};
		snprintf(c->caption, sizeof(c->caption), "Happy dance!");
		break;
	case RIG_CHOREO_PACE_WORRY:
		c->kf_count = 5;
		c->kf[0] = (struct rig_keyframe){0,     base_x, dl,   0.92f, 0.25f,
						 -0.4f, -0.3f,  0.2f, -0.4f, RIG_FACE_NORMAL};
		c->kf[1] = (struct rig_keyframe){14,        clamp_f(tx + 7.0f, 22.0f, 74.0f),
						 dl + 0.8f, 0.95f,
						 0.35f,     0.4f,
						 0.4f,      -0.4f,
						 -0.6f,     RIG_FACE_SAD};
		c->kf[2] = (struct rig_keyframe){28,        clamp_f(tx - 7.0f, 22.0f, 74.0f),
						 dl + 0.5f, 0.90f,
						 -0.35f,    -0.8f,
						 -0.4f,     0.4f,
						 -0.4f,     RIG_FACE_SHOCK};
		c->kf[3] = (struct rig_keyframe){42,    tx,    dl,    0.88f, 0.10f,
						 -1.0f, -0.5f, -0.5f, -0.7f, RIG_FACE_SAD};
		c->kf[4] = (struct rig_keyframe){54,    tx,    dl,    0.92f, 0.0f,
						 -0.5f, -0.3f, -0.3f, -0.5f, RIG_FACE_NORMAL};
		snprintf(c->caption, sizeof(c->caption), "Hmm, nervous...");
		break;
	case RIG_CHOREO_DROOP_SIGH:
		c->kf_count = 4;
		c->kf[0] = (struct rig_keyframe){0,     base_x, 0.0f,  0.88f, 0.15f,
						 -1.3f, -0.8f,  -0.8f, -0.7f, RIG_FACE_SAD};
		c->kf[1] = (struct rig_keyframe){22,    tx,     0.0f,   0.78f, 0.22f,
						 -1.8f, -0.95f, -0.95f, -0.9f, RIG_FACE_SAD};
		c->kf[2] = (struct rig_keyframe){44,    tx,     0.0f,   0.85f, -0.10f,
						 -1.5f, -0.85f, -0.85f, -0.7f, RIG_FACE_SAD};
		c->kf[3] = (struct rig_keyframe){64,    tx,    0.0f,  0.88f, 0.10f,
						 -1.3f, -0.8f, -0.8f, -0.7f, RIG_FACE_SAD};
		snprintf(c->caption, sizeof(c->caption), "Sigh...");
		break;
	case RIG_CHOREO_DASH_PANIC:
		c->kf_count = 5;
		c->kf[0] = (struct rig_keyframe){0,     base_x, dl,   0.74f, -0.35f,
						 -0.5f, -0.5f,  0.5f, 0.6f,  RIG_FACE_SHOCK};
		c->kf[1] = (struct rig_keyframe){10,   tx,   dl + 4.5f, 1.16f, 0.72f,
						 3.2f, 1.0f, -0.8f,     1.0f,  RIG_FACE_SHOCK};
		c->kf[2] = (struct rig_keyframe){20,        clamp_f(tx - 6.0f, 20.0f, 74.0f),
						 dl + 2.0f, 0.90f,
						 -0.55f,    2.5f,
						 -0.9f,     1.0f,
						 0.9f,      RIG_FACE_SHOCK};
		c->kf[3] = (struct rig_keyframe){32,   tx,   dl + 5.0f, 1.18f, 0.65f,
						 4.0f, 1.0f, 1.0f,      1.0f,  RIG_FACE_SHOCK};
		c->kf[4] = (struct rig_keyframe){44,   tx,   dl + 1.0f, 0.95f, 0.15f,
						 1.8f, 0.5f, 0.5f,      0.7f,  RIG_FACE_SHOCK};
		snprintf(c->caption, sizeof(c->caption), "HURRY!! GO!!");
		break;
	case RIG_CHOREO_STARTLE_JUMP:
		c->kf_count = 5;
		c->kf[0] = (struct rig_keyframe){0,     base_x, dl,   0.70f, -0.10f,
						 -0.4f, 0.1f,   0.1f, 0.4f,  RIG_FACE_SHOCK};
		c->kf[1] = (struct rig_keyframe){7,    base_x, dl + 8.0f, 1.24f, -0.25f,
						 4.8f, 1.0f,   1.0f,      1.0f,  RIG_FACE_SHOCK};
		c->kf[2] = (struct rig_keyframe){17,        clamp_f(tx + 3.0f, 20.0f, 74.0f),
						 dl + 3.0f, 0.88f,
						 0.30f,     3.2f,
						 0.9f,      0.3f,
						 -1.0f,     RIG_FACE_DIZZY};
		c->kf[3] = (struct rig_keyframe){26,   tx,   dl,   0.78f, -0.15f,
						 1.2f, 0.4f, 0.9f, 0.8f,  RIG_FACE_SHOCK};
		c->kf[4] = (struct rig_keyframe){40,   tx,   dl,   1.0f, 0.0f,
						 1.0f, 0.3f, 0.3f, 0.3f, RIG_FACE_SHOCK};
		snprintf(c->caption, sizeof(c->caption), "Whoa!! Alert!!");
		break;
	case RIG_CHOREO_HOVER_SWOOP:
		c->kf_count = 4;
		c->kf[0] = (struct rig_keyframe){0,    base_x, dl + 1.5f, 0.96f, -0.25f,
						 0.6f, 0.6f,   0.4f,      0.4f,  RIG_FACE_HAPPY};
		c->kf[1] = (struct rig_keyframe){16,   d1,    dl + 6.5f, 1.08f, 0.45f,
						 2.0f, 0.95f, -0.35f,    0.9f,  RIG_FACE_HAPPY};
		c->kf[2] = (struct rig_keyframe){34,   tx,     dl + 3.5f, 0.98f, -0.40f,
						 1.2f, -0.35f, 0.95f,     -0.7f, RIG_FACE_SMUG};
		c->kf[3] = (struct rig_keyframe){52,   tx,   dl + 1.5f, 0.98f, 0.0f,
						 0.5f, 0.5f, 0.5f,      0.3f,  RIG_FACE_NORMAL};
		snprintf(c->caption, sizeof(c->caption), "Swooping!");
		break;
	case RIG_CHOREO_PEEK_SHY:
		c->kf_count = 4;
		c->kf[0] = (struct rig_keyframe){0,     base_x, dl,   0.78f, 0.40f,
						 -0.8f, -0.4f,  0.2f, -0.5f, RIG_FACE_SMUG};
		c->kf[1] = (struct rig_keyframe){18,    tx,   dl,    0.74f, 0.52f,
						 -1.0f, 0.3f, -0.3f, 0.3f,  RIG_FACE_SMUG};
		c->kf[2] = (struct rig_keyframe){30,   tx,   dl + 2.2f, 1.10f, -0.15f,
						 2.4f, 0.7f, 0.7f,      0.8f,  RIG_FACE_SHOCK};
		c->kf[3] = (struct rig_keyframe){46,   tx,    dl,   0.88f, 0.10f,
						 0.2f, -0.2f, 0.2f, -0.2f, RIG_FACE_NORMAL};
		snprintf(c->caption, sizeof(c->caption), "Sneaking...");
		break;
	case RIG_CHOREO_BASK_CALM:
		c->kf_count = 3;
		c->kf[0] = (struct rig_keyframe){0,    tx,    dl,    0.96f, -0.05f,
						 0.2f, -0.2f, -0.2f, -0.1f, RIG_FACE_NORMAL};
		c->kf[1] = (struct rig_keyframe){32,   tx,   dl + 0.5f, 1.03f, 0.06f,
						 0.8f, 0.1f, 0.1f,      0.2f,  RIG_FACE_NORMAL};
		c->kf[2] = (struct rig_keyframe){64,   tx,    dl,    0.96f, -0.05f,
						 0.2f, -0.2f, -0.2f, -0.1f, RIG_FACE_NORMAL};
		snprintf(c->caption, sizeof(c->caption), "Quiet watch...");
		break;
	case RIG_CHOREO_SHOW_OFF:
		c->kf_count = 4;
		c->kf[0] = (struct rig_keyframe){0,     base_x, dl,    0.76f, -0.20f,
						 -1.0f, -0.5f,  -0.5f, -0.4f, RIG_FACE_NORMAL};
		c->kf[1] = (struct rig_keyframe){14,   tx,   dl + 2.0f, 1.22f, 0.15f,
						 4.4f, 0.9f, 0.9f,      1.0f,  RIG_FACE_SMUG};
		c->kf[2] = (struct rig_keyframe){30,   tx,    dl + 0.5f, 1.08f, 0.40f,
						 2.0f, -0.3f, 1.0f,      0.7f,  RIG_FACE_HAPPY};
		c->kf[3] = (struct rig_keyframe){46,   tx,   dl,   1.0f, 0.0f,
						 0.4f, 0.1f, 0.1f, 0.2f, RIG_FACE_NORMAL};
		snprintf(c->caption, sizeof(c->caption), "Ta-da!");
		break;
	case RIG_CHOREO_LOOP_TWIRL:
		c->kf_count = 5;
		c->kf[0] = (struct rig_keyframe){0,     base_x, dl,    0.78f, -0.40f,
						 -0.4f, -0.6f,  -0.6f, 0.3f,  RIG_FACE_SMUG};
		c->kf[1] = (struct rig_keyframe){11,        clamp_f(tx + 6.0f, 22.0f, 74.0f),
						 dl + 7.5f, 1.15f,
						 0.65f,     2.5f,
						 0.9f,      -0.2f,
						 0.9f,      RIG_FACE_HAPPY};
		c->kf[2] = (struct rig_keyframe){22,   tx,    dl + 8.0f, 1.12f, -0.65f,
						 3.2f, -0.4f, 0.9f,      -0.9f, RIG_FACE_DIZZY};
		c->kf[3] = (struct rig_keyframe){34,        clamp_f(tx - 4.0f, 22.0f, 74.0f),
						 dl + 2.5f, 0.90f,
						 0.25f,     1.4f,
						 0.8f,      0.8f,
						 0.8f,      RIG_FACE_HAPPY};
		c->kf[4] = (struct rig_keyframe){46,   tx,   dl + 1.0f, 1.0f, 0.0f,
						 0.6f, 0.4f, 0.4f,      0.3f, RIG_FACE_HAPPY};
		snprintf(c->caption, sizeof(c->caption), "Loop-de-loop!");
		break;
	default:
		c->kf_count = 3;
		c->kf[0] = (struct rig_keyframe){0,    base_x, dl,   0.96f, 0.0f,
						 0.0f, -0.2f,  0.2f, 0.2f,  RIG_FACE_NORMAL};
		c->kf[1] = (struct rig_keyframe){22,   tx,   dl + 1.5f, 1.04f, 0.22f,
						 1.2f, 0.4f, -0.3f,     0.6f,  RIG_FACE_HAPPY};
		c->kf[2] = (struct rig_keyframe){42,   tx,   dl,   0.98f, 0.0f,
						 0.2f, 0.1f, 0.1f, 0.2f,  RIG_FACE_NORMAL};
		snprintf(c->caption, sizeof(c->caption), "Exploring desk...");
		break;
	}
}

static void load_preset_clip(struct companion_rig *r, const char *mood, const char *override_cap)
{
	struct rig_clip c;
	memset(&c, 0, sizeof(c));
	float base_x = clamp_f(r->x, 24.0f, 70.0f);
	float dl = r->default_lift;
	uint8_t choreo = RIG_CHOREO_NONE;
	int blend_t = 6;

	static const char *const m_sleep[] = {
		"sleep", "charge", "snooze", "hang", NULL,
	};
	static const char *const m_calm[] = {
		"calm", "loaf", "perch", "innocent", "orb", "boot", "radio", NULL,
	};
	static const char *const m_sad[] = {
		"sad", "behind", "loss", "sulk", NULL,
	};
	static const char *const m_worried[] = {
		"worried", "delay", "tense", "stubborn", "stare", "glare", NULL,
	};
	static const char *const m_proud[] = {
		"stretch", "bow", "fluff", "tall", NULL,
	};
	static const char *const m_rain[] = {
		"rain",
		"wash",
		"storm",
		NULL,
	};
	static const char *const m_float[] = {
		"fly", "levitate", "chase", "twirl", NULL,
	};
	static const char *const m_sneak[] = {
		"sneak", "prowl", "slink", "peek", "dive", NULL,
	};
	static const char *const m_rock[] = {
		"headbang", "rave", "boogie", "juggle", "drum", "opera", "fire", "pollen", NULL,
	};
	static const char *const m_cozy[] = {
		"knead",
		"purr",
		"wave",
		NULL,
	};
	static const char *const m_cheer[] = {
		"cheer", "dance", "firework", "bloom", "helmet", NULL,
	};
	static const char *const m_hurry[] = {
		"hurry", "zoom", "zoomies", "strut", "trot", "joust", NULL,
	};
	static const char *const m_panic[] = {
		"panic", "rush", "overload", "shriek", NULL,
	};
	static const char *const m_alert[] = {
		"alert", "caught", "bray", "buck", "hatdrop", "tail", NULL,
	};

	if (in_list(mood, m_sleep)) {
		c.kf_count = 3;
		c.kf[0] = (struct rig_keyframe){0,     52,    dl,    0.85f, 0,
						-1.0f, -0.7f, -0.7f, -0.3f, RIG_FACE_SLEEP};
		c.kf[1] = (struct rig_keyframe){40,    52,    dl,    0.80f, 0.05f,
						-1.2f, -0.8f, -0.8f, -0.5f, RIG_FACE_SLEEP};
		c.kf[2] = (struct rig_keyframe){80,    52,    dl,    0.85f, 0,
						-1.0f, -0.7f, -0.7f, -0.3f, RIG_FACE_SLEEP};
		snprintf(c.caption, sizeof(c.caption), "Resting... zzz");
		blend_t = 8;
	} else if (in_list(mood, m_calm)) {
		choreo = RIG_CHOREO_BASK_CALM;
		build_choreo_clip(r, choreo, base_x, base_x, &c);
		blend_t = 8;
	} else if (in_list(mood, m_sad)) {
		choreo = RIG_CHOREO_DROOP_SIGH;
		build_choreo_clip(r, choreo, base_x, base_x, &c);
		blend_t = 8;
	} else if (in_list(mood, m_worried)) {
		choreo = RIG_CHOREO_PACE_WORRY;
		build_choreo_clip(r, choreo, base_x, base_x, &c);
	} else if (in_list(mood, m_proud)) {
		choreo = RIG_CHOREO_SHOW_OFF;
		build_choreo_clip(r, choreo, base_x, base_x, &c);
	} else if (in_list(mood, m_rain)) {
		c.kf_count = 4;
		c.kf[0] = (struct rig_keyframe){0,     base_x, dl,    0.84f, -0.18f,
						-0.9f, -0.5f,  -0.5f, -0.5f, RIG_FACE_NORMAL};
		c.kf[1] = (struct rig_keyframe){16,    base_x, dl,    0.78f, 0.16f,
						-1.1f, -0.2f,  -0.2f, -0.7f, RIG_FACE_SAD};
		c.kf[2] = (struct rig_keyframe){30,   base_x, dl + 1.0f, 0.90f, -0.12f,
						0.2f, 0.3f,   -0.2f,     0.2f,  RIG_FACE_SHOCK};
		c.kf[3] = (struct rig_keyframe){44,    base_x, dl,    0.84f, 0.0f,
						-0.7f, -0.4f,  -0.4f, -0.4f, RIG_FACE_NORMAL};
		snprintf(c.caption, sizeof(c.caption), "Keeping watch...");
	} else if (in_list(mood, m_float)) {
		choreo = !strcmp(mood, "twirl") ? RIG_CHOREO_LOOP_TWIRL : RIG_CHOREO_HOVER_SWOOP;
		build_choreo_clip(r, choreo, base_x, base_x < 50 ? 64.0f : 32.0f, &c);
	} else if (in_list(mood, m_sneak)) {
		choreo = RIG_CHOREO_PEEK_SHY;
		float creep = base_x < 50 ? base_x + 12.0f : base_x - 12.0f;
		build_choreo_clip(r, choreo, base_x, creep, &c);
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
		snprintf(c.caption, sizeof(c.caption), "Showtime!");
	} else if (in_list(mood, m_cozy)) {
		c.kf_count = 4;
		c.kf[0] = (struct rig_keyframe){0,    base_x, dl,   0.92f, -0.10f,
						0.3f, -0.4f,  0.7f, 0.5f,  RIG_FACE_HAPPY};
		c.kf[1] = (struct rig_keyframe){14,   base_x, dl + 0.8f, 1.04f, 0.12f,
						1.0f, 0.8f,   -0.3f,     0.8f,  RIG_FACE_LOVE};
		c.kf[2] = (struct rig_keyframe){28,   base_x, dl,   0.90f, -0.10f,
						0.4f, -0.3f,  0.8f, 0.6f,  RIG_FACE_HAPPY};
		c.kf[3] = (struct rig_keyframe){44,   base_x, dl,   0.96f, 0.0f,
						0.2f, 0.2f,   0.2f, 0.4f,  RIG_FACE_HAPPY};
		snprintf(c.caption, sizeof(c.caption), "Happy purrs!");
	} else if (in_list(mood, m_cheer)) {
		choreo = RIG_CHOREO_HOP_CHEER;
		build_choreo_clip(r, choreo, base_x, base_x, &c);
	} else if (in_list(mood, m_hurry)) {
		float d1 = base_x < 48 ? 68.0f : 26.0f;
		float d2 = d1 > 48 ? 28.0f : 66.0f;
		float air = dl + 2.5f;
		c.kf_count = 4;
		c.kf[0] = (struct rig_keyframe){0,    base_x, dl,   0.82f, 0.45f,
						0.8f, -0.6f,  0.7f, 0.8f,  RIG_FACE_SMUG};
		c.kf[1] = (struct rig_keyframe){14,   d1,   air,   1.08f, 0.70f,
						2.0f, 0.8f, -0.6f, 1.0f,  RIG_FACE_SHOCK};
		c.kf[2] = (struct rig_keyframe){30,   d2,    air,  1.04f, -0.65f,
						1.5f, -0.6f, 0.8f, 0.8f,  RIG_FACE_SMUG};
		c.kf[3] = (struct rig_keyframe){42,   base_x, dl,   0.95f, 0.0f,
						0.6f, 0.2f,   0.2f, 0.4f,  RIG_FACE_NORMAL};
		snprintf(c.caption, sizeof(c.caption), "Zooming!");
	} else if (in_list(mood, m_panic)) {
		choreo = RIG_CHOREO_DASH_PANIC;
		build_choreo_clip(r, choreo, base_x, base_x < 48 ? 68.0f : 32.0f, &c);
		blend_t = 4;
	} else if (in_list(mood, m_alert)) {
		choreo = RIG_CHOREO_STARTLE_JUMP;
		build_choreo_clip(r, choreo, base_x, base_x, &c);
		blend_t = 4;
	} else {
		/* Lively rotating idle presets so offline/between-AI movement stays expressive. */
		unsigned p = r->preset_idx++ % 5;
		if (p == 0) {
			choreo = RIG_CHOREO_HOVER_SWOOP;
			build_choreo_clip(r, choreo, base_x, base_x < 50 ? 64.0f : 32.0f, &c);
			snprintf(c.caption, sizeof(c.caption), "Exploring desk...");
		} else if (p == 1) {
			choreo = RIG_CHOREO_HOP_CHEER;
			build_choreo_clip(r, choreo, base_x, base_x, &c);
			snprintf(c.caption, sizeof(c.caption), "Hop! Hop!");
		} else if (p == 2) {
			choreo = RIG_CHOREO_PEEK_SHY;
			build_choreo_clip(r, choreo, base_x, clamp_f(base_x + 8.0f, 24.0f, 70.0f),
					  &c);
			snprintf(c.caption, sizeof(c.caption), "Supervising you");
		} else if (p == 3) {
			choreo = RIG_CHOREO_SHOW_OFF;
			build_choreo_clip(r, choreo, base_x, base_x, &c);
			snprintf(c.caption, sizeof(c.caption), "Stretch break!");
		} else {
			choreo = RIG_CHOREO_NONE;
			build_choreo_clip(r, choreo, base_x, base_x > 50 ? 34.0f : 62.0f, &c);
			snprintf(c.caption, sizeof(c.caption), "Ready for anything");
		}
	}

	if (override_cap && override_cap[0]) {
		snprintf(c.caption, sizeof(c.caption), "%s", override_cap);
	}
	begin_blend(r, blend_t);
	r->clip = c;
	r->active_choreo = choreo;
	r->clip_age = 0;
	r->clip_dur = c.kf_count > 0 ? c.kf[c.kf_count - 1].t : 42;
	if (r->clip_dur < 10) {
		r->clip_dur = 42;
	}
	snprintf(r->caption, sizeof(r->caption), "%s", c.caption);
}

void companion_rig_init(struct companion_rig *r)
{
	if (!r) {
		return;
	}
	memset(r, 0, sizeof(*r));
	r->x = 50.0f;
	r->squash = 1.0f;
	r->facing = 1.0f;
	snprintf(r->mood, sizeof(r->mood), "idle");
	snprintf(r->cur_act, sizeof(r->cur_act), "idle");
	load_preset_clip(r, "idle", NULL);
}

void companion_rig_reset(void)
{
	k_mutex_lock(&cue_acts_lock, K_FOREVER);
	memset(rig_cue_acts, 0, sizeof(rig_cue_acts));
	k_mutex_unlock(&cue_acts_lock);
	draw_buf_reset();
	companion_rig_init(&default_rig);
}

static void play_clip_on(struct companion_rig *r, const struct rig_clip *clip)
{
	if (!r || !clip || clip->kf_count < 2) {
		return;
	}
	begin_blend(r, 6);
	r->clip = *clip;
	r->active_choreo = RIG_CHOREO_NONE;
	r->clip_age = 0;
	r->clip_dur = clip->kf[clip->kf_count - 1].t;
	if (r->clip_dur < 12) {
		r->clip_dur = 60;
	}
	r->ai_active = true;
	r->calm = false;
	if (clip->caption[0]) {
		snprintf(r->caption, sizeof(r->caption), "%s", clip->caption);
		snprintf(r->pin_text, sizeof(r->pin_text), "%s", clip->caption);
	}
}

void companion_rig_play_clip(const struct rig_clip *clip)
{
	play_clip_on(&default_rig, clip);
}

static void play_choreo_on(struct companion_rig *r, uint8_t choreo, float target_x,
			   const char *caption, uint8_t face_override)
{
	if (!r) {
		return;
	}
	struct rig_clip c;
	build_choreo_clip(r, choreo, clamp_f(r->x, 18.0f, 80.0f), target_x, &c);
	if (face_override != 0xFF) {
		for (uint8_t i = 0; i < c.kf_count; ++i) {
			c.kf[i].face = face_override;
		}
	}
	if (caption && caption[0]) {
		snprintf(c.caption, sizeof(c.caption), "%.39s", caption);
	}
	begin_blend(r,
		    choreo == RIG_CHOREO_DASH_PANIC || choreo == RIG_CHOREO_STARTLE_JUMP ? 4 : 6);
	r->clip = c;
	r->active_choreo = choreo;
	r->clip_age = 0;
	r->clip_dur = c.kf_count > 0 ? c.kf[c.kf_count - 1].t : 48;
	r->ai_active = true;
	r->calm = (choreo == RIG_CHOREO_BASK_CALM);
	if (c.caption[0]) {
		snprintf(r->caption, sizeof(r->caption), "%s", c.caption);
		snprintf(r->pin_text, sizeof(r->pin_text), "%s", c.caption);
	}
}

void companion_rig_play_choreo(uint8_t choreo, float target_x, const char *caption,
			       uint8_t face_override)
{
	play_choreo_on(&default_rig, choreo, target_x, caption, face_override);
}

static void rig_step_internal(struct companion_rig *r, bool has_focus, float focus_x,
			      bool has_avoid, float avoid_x, bool has_look, float look_x,
			      bool ambient)
{
	r->frame++;
	r->clip_age++;
	if (r->clip_age > r->clip_dur) {
		if (r->ai_active) {
			r->ai_active = false;
			r->clip.prop_mode = RIG_PROP_NONE;
			r->pin_text[0] = '\0';
		}
		if (r->calm) {
			snprintf(r->cur_act, sizeof(r->cur_act), "calm");
		} else if (!strcmp(r->mood, "idle") && r->act_count > 0) {
			const char *next_a = r->acts[r->act_idx % r->act_count];
			r->act_idx++;
			snprintf(r->cur_act, sizeof(r->cur_act), "%.15s", next_a);
		} else {
			snprintf(r->cur_act, sizeof(r->cur_act), "%.15s", r->mood);
		}
		load_preset_clip(r, r->cur_act, r->pin_text[0] ? r->pin_text : NULL);
	}

	const struct rig_clip *c = &r->clip;
	if (c->kf_count < 1) {
		return;
	}
	/* Locate enclosing keyframe pair [a, b] and apply cubic smoothstep easing. */
	const struct rig_keyframe *a = &c->kf[0];
	const struct rig_keyframe *b = &c->kf[c->kf_count - 1];
	for (uint8_t i = 0; i + 1 < c->kf_count; ++i) {
		if (r->clip_age >= c->kf[i].t && r->clip_age <= c->kf[i + 1].t) {
			a = &c->kf[i];
			b = &c->kf[i + 1];
			break;
		}
	}
	float span = (float)(b->t - a->t);
	float u = span > 0.5f ? clamp_f((float)(r->clip_age - a->t) / span, 0.0f, 1.0f) : 1.0f;
	float e = u * u * (3.0f - 2.0f * u);

	float clip_x = a->x + (b->x - a->x) * e;
	float target_x = clip_x;
	if (has_focus && !r->ai_active) {
		float clip_dx = clip_x - c->kf[0].x;
		float scale = (r->calm || ambient) ? 0.28f : 0.78f;
		target_x = clamp_f(focus_x + clip_dx * scale, 18.0f, 76.0f);
	} else if (ambient && !r->ai_active) {
		float clip_dx = clip_x - c->kf[0].x;
		target_x = clamp_f(c->kf[0].x + clip_dx * 0.45f, 18.0f, 76.0f);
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
	float prev_x = r->x;
	r->x += (clamp_f(target_x, 18.0f, 80.0f) - r->x) * (r->ai_active ? 0.30f : 0.22f);
	if (has_avoid) {
		float left_hi = avoid_x - 22.0f;
		float right_lo = avoid_x + 22.0f;
		if (r->x > left_hi && r->x < right_lo) {
			if (target_x >= avoid_x && right_lo <= 78.0f) {
				r->x = right_lo;
			} else if (left_hi >= 18.0f) {
				r->x = left_hi;
			}
		}
	}
	r->vx = r->x - prev_x;
	r->stride += fabsf(r->vx) * 0.65f;
	if (fabsf(r->vx) > 0.16f) {
		float want_face = r->vx > 0.0f ? 1.0f : -1.0f;
		r->facing += (want_face - r->facing) * 0.32f;
	} else if (has_look && fabsf(look_x - r->x) > 3.0f) {
		float want_face = look_x > r->x ? 1.0f : -1.0f;
		r->facing += (want_face - r->facing) * 0.28f;
	} else if (has_avoid && fabsf(avoid_x - r->x) > 4.0f) {
		float want_face = avoid_x > r->x ? 1.0f : -1.0f;
		r->facing += (want_face - r->facing) * 0.25f;
	} else if (has_focus && fabsf(focus_x - r->x) > 5.0f) {
		float want_face = focus_x > r->x ? 1.0f : -1.0f;
		r->facing += (want_face - r->facing) * 0.25f;
	}

	float dl = r->default_lift;
	float eval_lift = a->lift + (b->lift - a->lift) * e;
	if (ambient && !r->ai_active && eval_lift > dl) {
		eval_lift = dl + (eval_lift - dl) * 0.55f;
	}
	float eval_squash = a->squash + (b->squash - a->squash) * e;
	float eval_lean = a->lean + (b->lean - a->lean) * e;
	float eval_head = a->head + (b->head - a->head) * e;
	float eval_arm_l = a->arm_l + (b->arm_l - a->arm_l) * e;
	float eval_arm_r = a->arm_r + (b->arm_r - a->arm_r) * e;
	float eval_extra = a->extra + (b->extra - a->extra) * e;

	if (r->blend_age < r->blend_dur) {
		r->blend_age++;
		float bw = (float)r->blend_age / (float)r->blend_dur;
		float be = bw * bw * (3.0f - 2.0f * bw);
		eval_lift = r->blend_lift + (eval_lift - r->blend_lift) * be;
		eval_squash = r->blend_squash + (eval_squash - r->blend_squash) * be;
		eval_lean = r->blend_lean + (eval_lean - r->blend_lean) * be;
		eval_head = r->blend_head + (eval_head - r->blend_head) * be;
		eval_arm_l = r->blend_arm_l + (eval_arm_l - r->blend_arm_l) * be;
		eval_arm_r = r->blend_arm_r + (eval_arm_r - r->blend_arm_r) * be;
		eval_extra = r->blend_extra + (eval_extra - r->blend_extra) * be;
	}

	r->lift = clamp_f(eval_lift, 0.0f, 14.0f);
	r->vy = r->lift - r->prev_lift;
	r->prev_lift = r->lift;
	r->squash = clamp_f(eval_squash, 0.6f, 1.3f);
	r->lean = clamp_f(eval_lean, -1.0f, 1.0f);
	r->head = clamp_f(eval_head, -2.0f, 6.0f);
	r->arm_l = clamp_f(eval_arm_l, -1.0f, 1.0f);
	r->arm_r = clamp_f(eval_arm_r, -1.0f, 1.0f);
	r->extra = clamp_f(eval_extra, -1.0f, 1.0f);
	r->face = (u < 0.85f) ? a->face : b->face;
	if (r->face == RIG_FACE_NORMAL && (r->frame % 42) >= 40) {
		r->face = RIG_FACE_BLINK;
	}

	/* Flight channels shared by flying/winged avatars (flap, bank, twirl). */
	static const float two_pi = 6.2831853f;
	bool resting = r->calm || r->face == RIG_FACE_SLEEP || r->face == RIG_FACE_SAD ||
		       !strcmp(r->cur_act, "sleep") || !strcmp(r->cur_act, "hang") ||
		       !strcmp(r->cur_act, "snooze") || !strcmp(r->cur_act, "perch") ||
		       !strcmp(r->cur_act, "sulk") || !strcmp(r->cur_act, "sad");
	bool urgent = r->face == RIG_FACE_SHOCK || !strcmp(r->cur_act, "panic") ||
		      !strcmp(r->cur_act, "alert") || !strcmp(r->cur_act, "hurry");
	float spd = fabsf(r->vx);
	if (resting) {
		r->flap_phase += 0.08f;
	} else if (urgent) {
		r->flap_phase += 0.78f;
	} else if (spd > 0.75f) {
		r->flap_phase += 0.18f;
	} else {
		r->flap_phase += 0.44f;
	}
	if (r->flap_phase >= two_pi) {
		r->flap_phase -= two_pi;
	}
	float asym = r->flap_phase < 2.2f
			     ? (1.0f - (r->flap_phase / 2.2f) * 2.0f)
			     : (-1.0f + ((r->flap_phase - 2.2f) / (two_pi - 2.2f)) * 2.0f);
	float glide = spd > 0.75f ? 0.35f : 1.0f;
	float want_flap = resting ? 0.0f : (asym * glide);
	r->flap += (want_flap - r->flap) * 0.45f;

	bool twirling =
		(r->active_choreo == RIG_CHOREO_LOOP_TWIRL || !strcmp(r->cur_act, "twirl")) &&
		r->clip_age >= 6 && r->clip_age <= 38;
	r->twirl = twirling ? clamp_f((float)(r->clip_age - 6) / 32.0f, 0.0f, 1.0f) : 0.0f;

	float spin_bank = twirling ? sinf(r->twirl * two_pi * 2.0f) * 0.55f : 0.0f;
	float want_bank = clamp_f(r->vx * 0.32f + r->lean * 0.35f + spin_bank, -0.75f, 0.75f);
	r->bank += (want_bank - r->bank) * 0.40f;
}

static void push_pose_into_table(const struct companion_rig *r, lua_State *L, int tbl_idx)
{
	lua_pushnumber(L, (double)r->x);
	lua_setfield(L, tbl_idx, "x");
	lua_pushnumber(L, (double)r->vx);
	lua_setfield(L, tbl_idx, "vx");
	lua_pushnumber(L, (double)r->lift);
	lua_setfield(L, tbl_idx, "lift");
	lua_pushnumber(L, (double)r->vy);
	lua_setfield(L, tbl_idx, "vy");
	lua_pushnumber(L, (double)r->squash);
	lua_setfield(L, tbl_idx, "squash");
	lua_pushnumber(L, (double)r->lean);
	lua_setfield(L, tbl_idx, "lean");
	lua_pushnumber(L, (double)r->head);
	lua_setfield(L, tbl_idx, "head");
	lua_pushnumber(L, (double)r->arm_l);
	lua_setfield(L, tbl_idx, "arm_l");
	lua_pushnumber(L, (double)r->arm_r);
	lua_setfield(L, tbl_idx, "arm_r");
	lua_pushnumber(L, (double)r->extra);
	lua_setfield(L, tbl_idx, "extra");
	lua_pushnumber(L, (double)r->stride);
	lua_setfield(L, tbl_idx, "stride");
	lua_pushnumber(L, (double)r->facing);
	lua_setfield(L, tbl_idx, "facing");
	lua_pushnumber(L, (double)r->flap);
	lua_setfield(L, tbl_idx, "flap");
	lua_pushnumber(L, (double)r->bank);
	lua_setfield(L, tbl_idx, "bank");
	lua_pushnumber(L, (double)r->twirl);
	lua_setfield(L, tbl_idx, "twirl");
	lua_pushinteger(L, r->face);
	lua_setfield(L, tbl_idx, "face");
	lua_pushinteger(L, r->frame);
	lua_setfield(L, tbl_idx, "frame");
	lua_pushinteger(L, r->clip_age);
	lua_setfield(L, tbl_idx, "age");
	lua_pushinteger(L, r->clip_dur > 0 ? r->clip_dur : 48);
	lua_setfield(L, tbl_idx, "dur");
	lua_pushboolean(L, r->ai_active);
	lua_setfield(L, tbl_idx, "ai");
	lua_pushstring(L, r->cur_act[0] ? r->cur_act : r->mood);
	lua_setfield(L, tbl_idx, "mood");
	lua_pushstring(L, companion_rig_choreo_name(r->active_choreo));
	lua_setfield(L, tbl_idx, "choreo");
}

static int lua_rig_reset(lua_State *L)
{
	float def_lift = (float)luaL_optnumber(L, 1, 0.0);
	companion_rig_reset();
	default_rig.default_lift = clamp_f(def_lift, 0.0f, 12.0f);
	default_rig.lift = default_rig.default_lift;
	default_rig.prev_lift = default_rig.default_lift;
	load_preset_clip(&default_rig, "idle", NULL);
	return 0;
}

static int lua_rig_set_mood(lua_State *L)
{
	struct companion_rig *r = &default_rig;
	const char *m = luaL_optstring(L, 1, "idle");
	const char *txt = lua_isstring(L, 2) ? lua_tostring(L, 2) : NULL;
	r->ai_active = false;
	r->clip.prop_mode = RIG_PROP_NONE;
	if (!strcmp(m, "calm")) {
		r->calm = true;
		snprintf(r->mood, sizeof(r->mood), "calm");
		snprintf(r->cur_act, sizeof(r->cur_act), "calm");
		snprintf(r->pin_text, sizeof(r->pin_text), "%s", txt ? txt : "Standby...");
	} else if (!strcmp(m, "lively") || !strcmp(m, "idle")) {
		r->calm = false;
		snprintf(r->mood, sizeof(r->mood), "idle");
		if (r->act_count > 0) {
			snprintf(r->cur_act, sizeof(r->cur_act), "%.15s",
				 r->acts[r->act_idx % r->act_count]);
			r->act_idx++;
		} else {
			snprintf(r->cur_act, sizeof(r->cur_act), "idle");
		}
		if (txt && txt[0]) {
			snprintf(r->pin_text, sizeof(r->pin_text), "%s", txt);
		} else {
			r->pin_text[0] = '\0';
		}
	} else {
		r->calm = false;
		snprintf(r->mood, sizeof(r->mood), "%.15s", m);
		snprintf(r->cur_act, sizeof(r->cur_act), "%.15s", m);
		if (txt && txt[0]) {
			snprintf(r->pin_text, sizeof(r->pin_text), "%s", txt);
		} else {
			r->pin_text[0] = '\0';
		}
	}
	load_preset_clip(r, r->cur_act, r->pin_text[0] ? r->pin_text : NULL);
	return 0;
}

static void read_act_array(struct companion_rig *r, lua_State *L, int tbl_idx, char *pipe_out,
			   size_t pipe_cap, bool fill_idle)
{
	int n = (int)lua_rawlen(L, tbl_idx);
	for (int i = 1; i <= n; ++i) {
		lua_rawgeti(L, tbl_idx, i);
		if (lua_isstring(L, -1)) {
			const char *s = lua_tostring(L, -1);
			if (fill_idle && r->act_count < 8) {
				snprintf(r->acts[r->act_count], sizeof(r->acts[0]), "%.15s", s);
				r->act_count++;
			}
			append_unique_act(pipe_out, pipe_cap, s);
		}
		lua_pop(L, 1);
	}
}

static int lua_rig_set_acts(lua_State *L)
{
	struct companion_rig *r = &default_rig;
	luaL_checktype(L, 1, LUA_TTABLE);
	r->act_count = 0;
	r->act_idx = 0;

	char tmp_cues[RIG_CUE_COUNT][128];
	char idle_acts[128] = {0};
	memset(tmp_cues, 0, sizeof(tmp_cues));

	if (lua_rawlen(L, 1) > 0) {
		read_act_array(r, L, 1, tmp_cues[0], sizeof(tmp_cues[0]), true);
	} else {
		lua_getfield(L, 1, "idle");
		if (lua_istable(L, -1)) {
			read_act_array(r, L, lua_gettop(L), idle_acts, sizeof(idle_acts), true);
		}
		lua_pop(L, 1);

		for (int k = 0; k < RIG_CUE_COUNT; ++k) {
			lua_getfield(L, 1, rig_cue_keys[k]);
			if (lua_istable(L, -1)) {
				bool fill_idle = (k == 0 && r->act_count == 0);
				read_act_array(r, L, lua_gettop(L), tmp_cues[k],
					       sizeof(tmp_cues[k]), fill_idle);
			}
			lua_pop(L, 1);
		}
		if (!tmp_cues[0][0]) {
			merge_pipe_list(tmp_cues[0], sizeof(tmp_cues[0]), idle_acts);
			for (int k = 1; k < RIG_CUE_COUNT; ++k) {
				merge_pipe_list(tmp_cues[0], sizeof(tmp_cues[0]), tmp_cues[k]);
			}
		}
	}

	k_mutex_lock(&cue_acts_lock, K_FOREVER);
	memcpy(rig_cue_acts, tmp_cues, sizeof(rig_cue_acts));
	k_mutex_unlock(&cue_acts_lock);

	if (!strcmp(r->mood, "idle") && !r->calm && r->act_count > 0) {
		snprintf(r->cur_act, sizeof(r->cur_act), "%.15s", r->acts[0]);
		r->act_idx = 1;
		load_preset_clip(r, r->cur_act, r->pin_text[0] ? r->pin_text : NULL);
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
	struct companion_rig *r = &default_rig;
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
		for (int row = 0; row < rows; ++row) {
			lua_rawgeti(L, -1, row + 1);
			const char *s = lua_tostring(L, -1);
			uint8_t bits = 0;
			for (int col = 0; s && s[col] && col < 8; ++col) {
				if (s[col] == '1' || s[col] == '#') {
					bits |= (uint8_t)(0x80U >> col);
				}
			}
			c.prop_rows[row] = bits;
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
					clamp_f(get_kf_num(L, kidx, "x", r->x), 18, 80);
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
		play_clip_on(r, &c);
		lua_pushboolean(L, 1);
	} else {
		lua_pushboolean(L, 0);
	}
	return 1;
}

static int lua_rig_play_choreo(lua_State *L)
{
	struct companion_rig *r = &default_rig;
	const char *name = luaL_optstring(L, 1, "none");
	float target_x = (float)luaL_optnumber(L, 2, (double)r->x);
	const char *cap = lua_isstring(L, 3) ? lua_tostring(L, 3) : NULL;
	const char *face_str = lua_isstring(L, 4) ? lua_tostring(L, 4) : NULL;
	uint8_t choreo = companion_rig_parse_choreo(name);
	if (choreo == RIG_CHOREO_NONE) {
		lua_pushboolean(L, 0);
		return 1;
	}
	uint8_t face_ov = face_str ? companion_rig_parse_face(face_str) : 0xFF;
	play_choreo_on(r, choreo, target_x, cap, face_ov);
	lua_pushboolean(L, 1);
	return 1;
}

static int lua_rig_step(lua_State *L)
{
	struct companion_rig *r = &default_rig;
	int pose_idx = lua_istable(L, 1) ? 1 : 0;
	int opts_idx = 2;
	bool has_focus = false;
	bool has_avoid = false;
	bool has_look = false;
	bool ambient = false;
	float focus_x = r->x;
	float avoid_x = 0.0f;
	float look_x = r->x;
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
		lua_getfield(L, opts_idx, "look_x");
		if (lua_isnumber(L, -1)) {
			has_look = true;
			look_x = (float)lua_tonumber(L, -1);
		}
		lua_pop(L, 1);
		lua_getfield(L, opts_idx, "ambient");
		ambient = lua_toboolean(L, -1);
		lua_pop(L, 1);
	}
	rig_step_internal(r, has_focus, focus_x, has_avoid, avoid_x, has_look, look_x, ambient);
	if (pose_idx) {
		push_pose_into_table(r, L, pose_idx);
		lua_pushvalue(L, pose_idx);
	} else {
		lua_newtable(L);
		push_pose_into_table(r, L, lua_gettop(L));
	}
	return 1;
}

static int lua_rig_caption(lua_State *L)
{
	const struct companion_rig *r = &default_rig;
	if (r->pin_text[0]) {
		lua_pushstring(L, r->pin_text);
	} else if (lua_isstring(L, 1)) {
		lua_pushvalue(L, 1);
	} else {
		lua_pushstring(L, r->caption);
	}
	return 1;
}

static int lua_rig_get_cue_acts(lua_State *L)
{
	char out[128] = {0};
	companion_rig_get_cue_acts(luaL_optstring(L, 1, "open"), out, sizeof(out));
	lua_pushstring(L, out);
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
	draw_buf_register_lua(L);

	lua_newtable(L);
	const luaL_Reg rig_funcs[] = {
		{"reset", lua_rig_reset},         {"set_mood", lua_rig_set_mood},
		{"set_acts", lua_rig_set_acts},   {"get_cue_acts", lua_rig_get_cue_acts},
		{"play_clip", lua_rig_play_clip}, {"play_choreo", lua_rig_play_choreo},
		{"step", lua_rig_step},           {"caption", lua_rig_caption},
		{"draw_prop", lua_rig_draw_prop}, {NULL, NULL},
	};
	luaL_setfuncs(L, rig_funcs, 0);
	lua_setfield(L, -2, "rig");
}
