/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "companion_story.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define STORY_ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))

enum story_cue companion_story_classify_cue(const char *ctx)
{
	if (!ctx) {
		return CUE_OPEN;
	}
	const char *c = strstr(ctx, "cue=");
	if (c) {
		c += 4;
		if (!strncmp(c, "sad", 3)) {
			return CUE_SAD;
		}
		if (!strncmp(c, "panic", 5)) {
			return CUE_PANIC;
		}
		if (!strncmp(c, "hurry", 5)) {
			return CUE_HURRY;
		}
		if (!strncmp(c, "worried", 7)) {
			return CUE_WORRIED;
		}
		if (!strncmp(c, "cheer", 5)) {
			return CUE_CHEER;
		}
		if (!strncmp(c, "quiet", 5)) {
			return CUE_QUIET;
		}
		if (!strncmp(c, "night", 5)) {
			return CUE_NIGHT;
		}
		if (!strncmp(c, "rain", 4)) {
			return CUE_RAIN;
		}
	}
	if (strstr(ctx, "behind") || strstr(ctx, "loss") || strstr(ctx, "losing")) {
		return CUE_SAD;
	}
	if (strstr(ctx, "DUE") || strstr(ctx, "BREAK") || strstr(ctx, "1m") || strstr(ctx, "0m")) {
		return CUE_PANIC;
	}
	if (strstr(ctx, "delay") || strstr(ctx, "worried")) {
		return CUE_WORRIED;
	}
	if (strstr(ctx, "focus")) {
		return CUE_QUIET;
	}
	return CUE_OPEN;
}

const char *companion_story_cue_name(enum story_cue cue)
{
	switch (cue) {
	case CUE_SAD:
		return "sad";
	case CUE_WORRIED:
		return "worried";
	case CUE_PANIC:
		return "panic";
	case CUE_HURRY:
		return "hurry";
	case CUE_CHEER:
		return "cheer";
	case CUE_QUIET:
		return "quiet";
	case CUE_NIGHT:
		return "night";
	case CUE_RAIN:
		return "rain";
	default:
		return "open";
	}
}

void companion_story_extract_tag(const char *ctx, char *out, size_t cap)
{
	if (!out || cap == 0) {
		return;
	}
	out[0] = '\0';
	if (!ctx) {
		return;
	}
	const char *t = strstr(ctx, "tag=");
	if (!t) {
		return;
	}
	t += 4;
	size_t n = 0;
	while (t[n] && t[n] != ';' && t[n] != ' ' && n + 1 < cap) {
		out[n] = t[n];
		n++;
	}
	out[n] = '\0';
}

const char *companion_story_allowed_moods(enum story_cue cue)
{
	switch (cue) {
	case CUE_SAD:
		return "sad|worried|calm";
	case CUE_WORRIED:
		return "worried|sad|calm|idle";
	case CUE_PANIC:
		return "panic|hurry|alert";
	case CUE_HURRY:
		return "hurry|panic|alert";
	case CUE_CHEER:
		return "cheer|hurry|idle";
	case CUE_QUIET:
		return "calm|sleep";
	case CUE_NIGHT:
		return "sleep|calm|idle";
	case CUE_RAIN:
		return "rain|sad|calm";
	default:
		return "idle|calm|cheer|hurry|alert|sad|worried|rain|sleep";
	}
}

const char *companion_story_allowed_choreos(enum story_cue cue)
{
	switch (cue) {
	case CUE_SAD:
		return "droop_sigh|pace_worry|peek_shy";
	case CUE_WORRIED:
		return "pace_worry|droop_sigh|peek_shy";
	case CUE_PANIC:
		return "dash_panic|startle_jump|hover_swoop";
	case CUE_HURRY:
		return "dash_panic|hover_swoop|startle_jump";
	case CUE_CHEER:
		return "hop_cheer|show_off|loop_twirl|hover_swoop";
	case CUE_QUIET:
		return "bask_calm|peek_shy";
	case CUE_NIGHT:
		return "bask_calm|peek_shy|hover_swoop";
	case CUE_RAIN:
		return "droop_sigh|bask_calm|peek_shy";
	default:
		return "hop_cheer|hover_swoop|loop_twirl|peek_shy|show_off|pace_worry|bask_calm";
	}
}

const char *companion_story_rule(enum story_cue cue)
{
	switch (cue) {
	case CUE_SAD:
		return "Situation is DOWN/LOSING. Express genuine sadness, disappointment, or "
		       "sympathy. NO celebration, NO joking cheer, NO weather/snack-washing gags.";
	case CUE_WORRIED:
		return "Situation is TENSE/DELAYED. Express nervous anticipation, pacing, or dry "
		       "sighing. NO party celebration.";
	case CUE_PANIC:
		return "URGENT DEADLINE NOW! Urge the user loudly and urgently to move/act. NO "
		       "sleeping, NO calm chilling.";
	case CUE_HURRY:
		return "TIME-SENSITIVE soon. Nudge the user briskly and energetically toward "
		       "action.";
	case CUE_CHEER:
		return "HAPPY WIN/MILESTONE! Celebrate genuinely in character, referencing the "
		       "score, goal, pet, or sip.";
	case CUE_QUIET:
		return "FOCUS SESSION. Stay calm, supportive, and non-distracting. NO screaming or "
		       "chaotic jumping.";
	case CUE_NIGHT:
		return "LATE NIGHT. Be cozy/sleepy (or quietly active if nocturnal).";
	case CUE_RAIN:
		return "RAINY WEATHER outside. React specifically to the rain/temperature.";
	default:
		return "Tell a clear, funny 2-beat mini-story reacting directly to the open app.";
	}
}

static void first_token(const char *list, char *dst, size_t cap)
{
	dst[0] = '\0';
	if (!list || !list[0]) {
		return;
	}
	const char *bar = strchr(list, '|');
	size_t n = bar ? (size_t)(bar - list) : strlen(list);
	if (n >= cap) {
		n = cap - 1;
	}
	memcpy(dst, list, n);
	dst[n] = '\0';
}

static bool token_in_list(const char *tok, const char *list)
{
	if (!tok || !tok[0] || !list || !list[0]) {
		return false;
	}
	size_t tlen = strlen(tok);
	const char *p = list;
	while (*p) {
		const char *bar = strchr(p, '|');
		size_t tok_len = bar ? (size_t)(bar - p) : strlen(p);
		if (tok_len == tlen && strncmp(p, tok, tok_len) == 0) {
			return true;
		}
		if (!bar) {
			break;
		}
		p = bar + 1;
	}
	return false;
}

size_t companion_story_json_escape(char *dst, size_t cap, const char *src)
{
	size_t n = 0;
	for (; src && *src && n + 2 < cap; ++src) {
		unsigned char c = (unsigned char)*src;
		if (c == '"' || c == '\\') {
			dst[n++] = '\\';
			dst[n++] = (char)c;
		} else if (c >= 32 && c < 127) {
			dst[n++] = (char)c;
		} else if (c == '\n' || c == '\r' || c == '\t') {
			dst[n++] = ' ';
		}
	}
	if (cap > 0) {
		dst[n] = '\0';
	}
	return n;
}

static const char *ascii_for_codepoint(unsigned cp)
{
	switch (cp) {
	case 0x00A0:
		return " ";
	case 0x00E4:
		return "ae";
	case 0x00F6:
		return "oe";
	case 0x00FC:
		return "ue";
	case 0x00C4:
		return "Ae";
	case 0x00D6:
		return "Oe";
	case 0x00DC:
		return "Ue";
	case 0x00DF:
		return "ss";
	case 0x2018:
	case 0x2019:
	case 0x201C:
	case 0x201D:
		return "'";
	case 0x2013:
	case 0x2014:
		return "-";
	case 0x2026:
		return "...";
	case 0x203C:
		return "!!";
	case 0x2049:
		return "!?";
	case 0x2757:
	case 0x2755:
	case 0xFF01:
		return "!";
	default:
		return NULL;
	}
}

void companion_story_clean_ascii(char *dst, size_t cap, const char *src)
{
	size_t n = 0;
	for (; src && *src && n + 1 < cap; ++src) {
		unsigned char c = (unsigned char)*src;
		if (c >= 32 && c < 127 && c != '"' && c != '\\') {
			if (c == ' ' && (n == 0 || dst[n - 1] == ' ')) {
				continue;
			}
			dst[n++] = (char)c;
		} else if (c >= 0xC2 && c <= 0xDF && src[1]) {
			unsigned cp = ((c & 0x1Fu) << 6) | ((unsigned char)src[1] & 0x3Fu);
			const char *rep = ascii_for_codepoint(cp);
			for (size_t i = 0; rep && rep[i] && n + 1 < cap; ++i) {
				dst[n++] = rep[i];
			}
			++src;
		} else if (c >= 0xE0 && c <= 0xEF && src[1] && src[2]) {
			unsigned cp = ((c & 0x0Fu) << 12) | (((unsigned char)src[1] & 0x3Fu) << 6) |
				      ((unsigned char)src[2] & 0x3Fu);
			const char *rep = ascii_for_codepoint(cp);
			for (size_t i = 0; rep && rep[i] && n + 1 < cap; ++i) {
				dst[n++] = rep[i];
			}
			src += 2;
		}
	}
	bool truncated = (src && *src != '\0');
	if (truncated && n > 12) {
		size_t cut = n;
		while (cut > 8 && dst[cut - 1] != ' ') {
			--cut;
		}
		if (cut > 8) {
			n = cut;
		}
	}
	while (n > 0 && dst[n - 1] == ' ') {
		--n;
	}
	if (cap > 0) {
		dst[n] = '\0';
	}
}

static void normalize_choice(char *dst, size_t cap, const char *raw, const char *const *valid,
			     size_t count, const char *fallback)
{
	if (raw) {
		for (size_t i = 0; i < count; ++i) {
			if (!strcmp(raw, valid[i])) {
				snprintf(dst, cap, "%s", valid[i]);
				return;
			}
		}
	}
	snprintf(dst, cap, "%s", fallback);
}

static void normalize_mood(char *dst, size_t cap, const char *raw)
{
	static const char *const valid[] = {"idle",  "calm",  "cheer", "sad",  "worried",
					    "hurry", "panic", "alert", "rain", "sleep"};
	normalize_choice(dst, cap, raw, valid, STORY_ARRAY_SIZE(valid), "idle");
}

static void normalize_move(char *dst, size_t cap, const char *raw)
{
	static const char *const valid[] = {"roam", "dash", "hop", "sneak", "pace", "chill"};
	normalize_choice(dst, cap, raw, valid, STORY_ARRAY_SIZE(valid), "roam");
}

static void normalize_emote(char *dst, size_t cap, const char *raw)
{
	static const char *const valid[] = {"none",     "heart", "spark", "music",
					    "question", "alert", "zzz",   "sweat"};
	normalize_choice(dst, cap, raw, valid, STORY_ARRAY_SIZE(valid), "none");
}

static void normalize_target(char *dst, size_t cap, const char *raw)
{
	static const char *const valid[] = {"center", "left", "right", "prop", "away_prop"};
	normalize_choice(dst, cap, raw, valid, STORY_ARRAY_SIZE(valid), "center");
}

static int target_to_x(const char *target)
{
	if (!strcmp(target, "left") || !strcmp(target, "away_prop")) {
		return 28;
	}
	if (!strcmp(target, "right") || !strcmp(target, "prop")) {
		return 68;
	}
	return 50;
}

static void choreo_to_move(const char *choreo, char *move, size_t cap)
{
	if (!strcmp(choreo, "dash_panic")) {
		snprintf(move, cap, "dash");
	} else if (!strcmp(choreo, "hop_cheer") || !strcmp(choreo, "startle_jump") ||
		   !strcmp(choreo, "loop_twirl")) {
		snprintf(move, cap, "hop");
	} else if (!strcmp(choreo, "peek_shy")) {
		snprintf(move, cap, "sneak");
	} else if (!strcmp(choreo, "pace_worry")) {
		snprintf(move, cap, "pace");
	} else if (!strcmp(choreo, "bask_calm") || !strcmp(choreo, "droop_sigh")) {
		snprintf(move, cap, "chill");
	} else {
		snprintf(move, cap, "roam");
	}
}

static uint8_t parse_choreo_token(const char *raw)
{
	if (!raw || !raw[0]) {
		return RIG_CHOREO_NONE;
	}
	if (!strcmp(raw, "hop_cheer")) {
		return RIG_CHOREO_HOP_CHEER;
	}
	if (!strcmp(raw, "pace_worry")) {
		return RIG_CHOREO_PACE_WORRY;
	}
	if (!strcmp(raw, "droop_sigh")) {
		return RIG_CHOREO_DROOP_SIGH;
	}
	if (!strcmp(raw, "dash_panic")) {
		return RIG_CHOREO_DASH_PANIC;
	}
	if (!strcmp(raw, "startle_jump")) {
		return RIG_CHOREO_STARTLE_JUMP;
	}
	if (!strcmp(raw, "hover_swoop")) {
		return RIG_CHOREO_HOVER_SWOOP;
	}
	if (!strcmp(raw, "peek_shy")) {
		return RIG_CHOREO_PEEK_SHY;
	}
	if (!strcmp(raw, "bask_calm")) {
		return RIG_CHOREO_BASK_CALM;
	}
	if (!strcmp(raw, "show_off")) {
		return RIG_CHOREO_SHOW_OFF;
	}
	if (!strcmp(raw, "loop_twirl")) {
		return RIG_CHOREO_LOOP_TWIRL;
	}
	return RIG_CHOREO_NONE;
}

static const char *choreo_canon_name(uint8_t choreo)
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
		return "";
	}
}

static uint8_t parse_face_token(const char *s)
{
	if (!s) {
		return RIG_FACE_NORMAL;
	}
	if (!strcmp(s, "happy")) {
		return RIG_FACE_HAPPY;
	}
	if (!strcmp(s, "shock")) {
		return RIG_FACE_SHOCK;
	}
	if (!strcmp(s, "smug")) {
		return RIG_FACE_SMUG;
	}
	if (!strcmp(s, "sleep")) {
		return RIG_FACE_SLEEP;
	}
	if (!strcmp(s, "dizzy")) {
		return RIG_FACE_DIZZY;
	}
	if (!strcmp(s, "love")) {
		return RIG_FACE_LOVE;
	}
	if (!strcmp(s, "blink")) {
		return RIG_FACE_BLINK;
	}
	if (!strcmp(s, "sad")) {
		return RIG_FACE_SAD;
	}
	return RIG_FACE_NORMAL;
}

static uint8_t parse_prop_mode_token(const char *s)
{
	if (!s) {
		return RIG_PROP_NONE;
	}
	if (!strcmp(s, "float")) {
		return RIG_PROP_FLOAT;
	}
	if (!strcmp(s, "orbit")) {
		return RIG_PROP_ORBIT;
	}
	if (!strcmp(s, "head")) {
		return RIG_PROP_HEAD;
	}
	if (!strcmp(s, "fly")) {
		return RIG_PROP_FLY;
	}
	if (!strcmp(s, "bounce")) {
		return RIG_PROP_BOUNCE;
	}
	return RIG_PROP_NONE;
}

const char *companion_story_find_json_val(const char *json, const char *key, int target_depth)
{
	if (!json || !key) {
		return NULL;
	}
	size_t klen = strlen(key);
	int depth = 0;
	bool in_str = false;
	const char *p = json;
	while (*p) {
		char ch = *p;
		if (in_str) {
			if (ch == '\\' && p[1]) {
				p += 2;
				continue;
			}
			if (ch == '"') {
				in_str = false;
			}
			++p;
			continue;
		}
		if (ch == '{' || ch == '[') {
			depth++;
			++p;
			continue;
		}
		if (ch == '}' || ch == ']') {
			depth--;
			if (depth <= 0 && p > json) {
				break;
			}
			++p;
			continue;
		}
		if (ch == '"') {
			const char *ks = p + 1;
			const char *ke = ks;
			while (*ke && *ke != '"') {
				if (*ke == '\\' && ke[1]) {
					ke += 2;
					continue;
				}
				ke++;
			}
			if (*ke != '"') {
				break;
			}
			const char *after = ke + 1;
			while (*after == ' ' || *after == '\t' || *after == '\r' ||
			       *after == '\n') {
				++after;
			}
			if (*after == ':' && (target_depth == 0 || depth == target_depth) &&
			    (size_t)(ke - ks) == klen && strncmp(ks, key, klen) == 0) {
				return after + 1;
			}
			p = ke + 1;
			continue;
		}
		++p;
	}
	return NULL;
}

bool companion_story_extract_json_str(const char *json, const char *key, char *out, size_t cap)
{
	const char *p = companion_story_find_json_val(json, key, 1);
	if (!p) {
		p = companion_story_find_json_val(json, key, 0);
	}
	if (!p) {
		return false;
	}
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
		++p;
	}
	if (*p != '"') {
		return false;
	}
	++p;
	size_t n = 0;
	while (*p && *p != '"') {
		if (*p == '\\' && p[1]) {
			++p;
			if (*p == 'u' && isxdigit((unsigned char)p[1]) &&
			    isxdigit((unsigned char)p[2]) && isxdigit((unsigned char)p[3]) &&
			    isxdigit((unsigned char)p[4])) {
				char hex[5] = {p[1], p[2], p[3], p[4], '\0'};
				unsigned cp = (unsigned)strtoul(hex, NULL, 16);
				const char *rep = ascii_for_codepoint(cp);
				if (cp >= 32 && cp < 127 && n + 1 < cap) {
					out[n++] = (char)cp;
				} else {
					for (size_t i = 0; rep && rep[i] && n + 1 < cap; ++i) {
						out[n++] = rep[i];
					}
				}
				p += 4;
			} else {
				char ch = (*p == 'n' || *p == 'r' || *p == 't') ? ' ' : *p;
				if (n + 1 < cap) {
					out[n++] = ch;
				}
			}
		} else {
			if (n + 1 < cap) {
				out[n++] = *p;
			}
		}
		++p;
	}
	out[n] = '\0';
	return n > 0;
}

static int extract_json_int(const char *json, const char *key, int fallback)
{
	const char *p = companion_story_find_json_val(json, key, 1);
	if (!p) {
		p = companion_story_find_json_val(json, key, 0);
	}
	if (!p) {
		return fallback;
	}
	while (*p == ' ' || *p == '\t') {
		++p;
	}
	if (*p != '-' && !isdigit((unsigned char)*p)) {
		return fallback;
	}
	return atoi(p);
}

static float extract_json_float(const char *json, const char *end, const char *key, float fallback)
{
	char pat[24];
	snprintf(pat, sizeof(pat), "\"%s\"", key);
	const char *p = strstr(json, pat);
	if (!p || (end && p >= end)) {
		return fallback;
	}
	p += strlen(pat);
	while (p < end && *p && *p != ':') {
		++p;
	}
	if ((end && p >= end) || *p != ':') {
		return fallback;
	}
	++p;
	while (p < end && (*p == ' ' || *p == '\t')) {
		++p;
	}
	if ((end && p >= end) || (*p != '-' && *p != '.' && !isdigit((unsigned char)*p))) {
		return fallback;
	}
	return strtof(p, NULL);
}

static bool extract_json_str_bounded(const char *json, const char *end, const char *key, char *out,
				     size_t cap)
{
	char pat[24];
	snprintf(pat, sizeof(pat), "\"%s\"", key);
	const char *p = strstr(json, pat);
	if (!p || (end && p >= end)) {
		return false;
	}
	p += strlen(pat);
	while (p < end && (*p == ' ' || *p == '\t' || *p == ':')) {
		++p;
	}
	if ((end && p >= end) || *p != '"') {
		return false;
	}
	++p;
	size_t n = 0;
	while (p < end && *p && *p != '"') {
		if (n + 1 < cap) {
			out[n++] = *p;
		}
		++p;
	}
	out[n] = '\0';
	return n > 0;
}

static void parse_ai_clip(const char *json, const char *caption, struct rig_clip *clip)
{
	memset(clip, 0, sizeof(*clip));
	if (caption) {
		snprintf(clip->caption, sizeof(clip->caption), "%.39s", caption);
	}
	const char *kf_key = strstr(json, "\"kf\"");
	if (kf_key) {
		const char *arr = strchr(kf_key, '[');
		const char *arr_end = arr ? strchr(arr, ']') : NULL;
		if (arr && arr_end) {
			const char *p = arr + 1;
			uint16_t prev_t = 0;
			while (p < arr_end && clip->kf_count < RIG_MAX_KEYFRAMES) {
				const char *obj = strchr(p, '{');
				if (!obj || obj >= arr_end) {
					break;
				}
				const char *obj_end = strchr(obj, '}');
				if (!obj_end || obj_end > arr_end) {
					break;
				}
				struct rig_keyframe *k = &clip->kf[clip->kf_count];
				int t = (int)extract_json_float(obj, obj_end, "t",
								(float)(clip->kf_count * 18));
				if (clip->kf_count == 0) {
					t = 0;
				} else if (t <= (int)prev_t) {
					t = (int)prev_t + 10;
				}
				if (t > 120) {
					t = 120;
				}
				prev_t = (uint16_t)t;
				k->t = prev_t;
				float x = extract_json_float(obj, obj_end, "x", 50.0f);
				k->x = x < 18.0f ? 18.0f : x > 80.0f ? 80.0f : x;
				float lift = extract_json_float(obj, obj_end, "lift", 0.0f);
				k->lift = lift < 0.0f ? 0.0f : lift > 14.0f ? 14.0f : lift;
				float sq = extract_json_float(obj, obj_end, "squash", 1.0f);
				k->squash = sq < 0.6f ? 0.6f : sq > 1.3f ? 1.3f : sq;
				float ln = extract_json_float(obj, obj_end, "lean", 0.0f);
				k->lean = ln < -1.0f ? -1.0f : ln > 1.0f ? 1.0f : ln;
				float hd = extract_json_float(obj, obj_end, "head", 0.0f);
				k->head = hd < -2.0f ? -2.0f : hd > 6.0f ? 6.0f : hd;
				float al = extract_json_float(obj, obj_end, "arm_l", 0.0f);
				k->arm_l = al < -1.0f ? -1.0f : al > 1.0f ? 1.0f : al;
				float ar = extract_json_float(obj, obj_end, "arm_r", 0.0f);
				k->arm_r = ar < -1.0f ? -1.0f : ar > 1.0f ? 1.0f : ar;
				float ex = extract_json_float(obj, obj_end, "extra", 0.0f);
				k->extra = ex < -1.0f ? -1.0f : ex > 1.0f ? 1.0f : ex;
				char fbuf[16] = {0};
				if (extract_json_str_bounded(obj, obj_end, "face", fbuf,
							     sizeof(fbuf))) {
					k->face = parse_face_token(fbuf);
				}
				clip->kf_count++;
				p = obj_end + 1;
			}
		}
	}

	char pmode[16] = {0};
	if (companion_story_extract_json_str(json, "prop_mode", pmode, sizeof(pmode))) {
		clip->prop_mode = parse_prop_mode_token(pmode);
	}
	const char *pk = strstr(json, "\"prop\"");
	if (pk && clip->prop_mode != RIG_PROP_NONE) {
		const char *arr = strchr(pk, '[');
		const char *arr_end = arr ? strchr(arr, ']') : NULL;
		if (arr && arr_end) {
			const char *p = arr + 1;
			int r = 0;
			while (p < arr_end && r < 8) {
				const char *q = strchr(p, '"');
				if (!q || q >= arr_end) {
					break;
				}
				++q;
				uint8_t bits = 0;
				int col = 0;
				while (q < arr_end && *q && *q != '"') {
					if (col < 8 && (*q == '1' || *q == '#')) {
						bits |= (uint8_t)(0x80U >> col);
					}
					++col;
					++q;
				}
				clip->prop_rows[r++] = bits;
				p = q + 1;
			}
			if (r == 0) {
				clip->prop_mode = RIG_PROP_NONE;
			}
		} else {
			clip->prop_mode = RIG_PROP_NONE;
		}
	}
}

static void normalize_choreo_for_cue(char *dst, size_t cap, const char *raw, enum story_cue cue)
{
	const char *allowed = companion_story_allowed_choreos(cue);
	uint8_t c = parse_choreo_token(raw);
	const char *canon = c != RIG_CHOREO_NONE ? choreo_canon_name(c) : "";
	if (canon[0] && token_in_list(canon, allowed)) {
		snprintf(dst, cap, "%s", canon);
		return;
	}
	first_token(allowed, dst, cap);
}

void companion_story_enforce_beat(enum story_cue cue, const char *cue_acts,
				  struct companion_ai_beat *b)
{
	const char *m_allow = companion_story_allowed_moods(cue);
	const char *a_allow = (cue_acts && cue_acts[0]) ? cue_acts : "";
	if (!token_in_list(b->mood, m_allow)) {
		first_token(m_allow, b->mood, sizeof(b->mood));
	}
	if (a_allow[0] && !token_in_list(b->act, a_allow)) {
		first_token(a_allow, b->act, sizeof(b->act));
	}
	normalize_choreo_for_cue(b->choreo, sizeof(b->choreo), b->choreo, cue);
	choreo_to_move(b->choreo, b->move, sizeof(b->move));
	if (b->focus_x == 0 && b->target[0]) {
		b->focus_x = target_to_x(b->target);
	}

	if (b->next_caption[0]) {
		if (!b->next_mood[0] || !token_in_list(b->next_mood, m_allow)) {
			first_token(m_allow, b->next_mood, sizeof(b->next_mood));
		}
		if (a_allow[0] && (!b->next_act[0] || !token_in_list(b->next_act, a_allow))) {
			first_token(a_allow, b->next_act, sizeof(b->next_act));
		}
		normalize_choreo_for_cue(b->next_choreo, sizeof(b->next_choreo), b->next_choreo,
					 cue);
		choreo_to_move(b->next_choreo, b->next_move, sizeof(b->next_move));
		if (b->next_x == 0 && b->next_target[0]) {
			b->next_x = target_to_x(b->next_target);
		}
	}
}

int companion_story_build_request(char *out, size_t cap, const char *model, enum story_cue cue,
				  const char *cue_acts, const char *esc_mem, const char *esc_ctx,
				  const char *esc_life, const char *esc_hist)
{
	const char *moods = companion_story_allowed_moods(cue);
	const char *acts = (cue_acts && cue_acts[0]) ? cue_acts : "idle";
	const char *choreos = companion_story_allowed_choreos(cue);
	const char *rule = companion_story_rule(cue);
	const char *extra =
		(model && strstr(model, "gpt-oss")) ? "\"reasoning_effort\":\"low\"," : "";
	int len = snprintf(
		out, cap,
		"{\"model\":\"%s\",%s\"temperature\":0.9,\"max_tokens\":800,\"messages\":["
		"{\"role\":\"system\",\"content\":\"You direct a living 1-bit pixel desk pet on "
		"stage x=18..76 (right props near x=92). Follow memory.md strictly: %s "
		"Story rule: %s "
		"Reply ONLY compact JSON (no markdown): "
		"{\\\"mood\\\":\\\"%s\\\",\\\"act\\\":\\\"%s\\\",\\\"choreo\\\":\\\"%s\\\","
		"\\\"target\\\":\\\"center|left|right|prop|away_prop\\\","
		"\\\"emote\\\":\\\"none|heart|spark|music|question|alert|zzz|sweat\\\","
		"\\\"caption\\\":\\\"<=26 ASCII chars\\\","
		"\\\"next_mood\\\":\\\"%s\\\",\\\"next_act\\\":\\\"%s\\\","
		"\\\"next_choreo\\\":\\\"%s\\\","
		"\\\"next_target\\\":\\\"center|left|right|prop|away_prop\\\","
		"\\\"next_emote\\\":\\\"...\\\",\\\"next_caption\\\":\\\"<=26 ASCII chars\\\"}. "
		"Beat 1 is the immediate genuine reaction to Desk; Beat 2 (next_*) is the "
		"natural follow-up ~4s later. Captions <=26 ASCII chars, no emojis, mention Desk "
		"details directly, never repeat Avoid.\"},"
		"{\"role\":\"user\",\"content\":\"Desk: %s. Life: %s. Avoid: %s\"}]}",
		model ? model : "gpt-4.1-nano", extra, esc_mem ? esc_mem : "", rule, moods, acts,
		choreos, moods, acts, choreos, esc_ctx ? esc_ctx : "", esc_life ? esc_life : "",
		esc_hist ? esc_hist : "");
	return (len <= 0 || (size_t)len >= cap) ? -1 : len;
}

bool companion_story_parse_response(const char *resp_json, const char *ctx, const char *cue_acts,
				    const char *all_acts, char *content_scratch, size_t content_cap,
				    struct companion_ai_beat *out, char *err_out, size_t err_cap)
{
	memset(out, 0, sizeof(*out));
	enum story_cue cue = companion_story_classify_cue(ctx);
	companion_story_extract_tag(ctx, out->ctx_tag, sizeof(out->ctx_tag));

	const char *choices = companion_story_find_json_val(resp_json, "choices", 1);
	const char *msg = choices ? companion_story_find_json_val(choices, "message", 0) : NULL;
	const char *search_root = msg ? msg : (choices ? choices : resp_json);
	if (!companion_story_extract_json_str(search_root, "content", content_scratch,
					      content_cap)) {
		if (err_out && err_cap) {
			snprintf(err_out, err_cap, "Unexpected AI response format");
		}
		return false;
	}

	const char *json = strchr(content_scratch, '{');
	if (!json) {
		normalize_mood(out->mood, sizeof(out->mood), "idle");
		normalize_move(out->move, sizeof(out->move), "roam");
		normalize_emote(out->emote, sizeof(out->emote), "none");
		companion_story_clean_ascii(out->caption, sizeof(out->caption), content_scratch);
		companion_story_enforce_beat(cue, cue_acts, out);
		if (!out->caption[0]) {
			if (err_out && err_cap) {
				snprintf(err_out, err_cap, "Empty AI reply");
			}
			return false;
		}
		return true;
	}

	char raw_mood[20] = {0}, raw_act[20] = {0}, raw_choreo[20] = {0}, raw_target[16] = {0};
	char raw_move[20] = {0}, raw_emote[20] = {0}, raw_cap[64] = {0};
	char raw_nmood[20] = {0}, raw_nact[20] = {0}, raw_nchoreo[20] = {0};
	char raw_ntarget[16] = {0}, raw_nmove[20] = {0}, raw_nemote[20] = {0}, raw_ncap[64] = {0};
	companion_story_extract_json_str(json, "mood", raw_mood, sizeof(raw_mood));
	companion_story_extract_json_str(json, "act", raw_act, sizeof(raw_act));
	companion_story_extract_json_str(json, "choreo", raw_choreo, sizeof(raw_choreo));
	companion_story_extract_json_str(json, "target", raw_target, sizeof(raw_target));
	companion_story_extract_json_str(json, "move", raw_move, sizeof(raw_move));
	companion_story_extract_json_str(json, "emote", raw_emote, sizeof(raw_emote));
	companion_story_extract_json_str(json, "caption", raw_cap, sizeof(raw_cap));
	companion_story_extract_json_str(json, "next_mood", raw_nmood, sizeof(raw_nmood));
	companion_story_extract_json_str(json, "next_act", raw_nact, sizeof(raw_nact));
	companion_story_extract_json_str(json, "next_choreo", raw_nchoreo, sizeof(raw_nchoreo));
	companion_story_extract_json_str(json, "next_target", raw_ntarget, sizeof(raw_ntarget));
	companion_story_extract_json_str(json, "next_move", raw_nmove, sizeof(raw_nmove));
	companion_story_extract_json_str(json, "next_emote", raw_nemote, sizeof(raw_nemote));
	companion_story_extract_json_str(json, "next_caption", raw_ncap, sizeof(raw_ncap));

	normalize_mood(out->mood, sizeof(out->mood), raw_mood);
	if (raw_act[0] && all_acts && token_in_list(raw_act, all_acts)) {
		snprintf(out->act, sizeof(out->act), "%.15s", raw_act);
	}
	snprintf(out->choreo, sizeof(out->choreo), "%.15s", raw_choreo);
	normalize_target(out->target, sizeof(out->target), raw_target);
	normalize_move(out->move, sizeof(out->move), raw_move);
	normalize_emote(out->emote, sizeof(out->emote), raw_emote);
	companion_story_clean_ascii(out->caption, sizeof(out->caption), raw_cap);

	if (raw_nmood[0]) {
		normalize_mood(out->next_mood, sizeof(out->next_mood), raw_nmood);
	}
	if (raw_nact[0] && all_acts && token_in_list(raw_nact, all_acts)) {
		snprintf(out->next_act, sizeof(out->next_act), "%.15s", raw_nact);
	}
	snprintf(out->next_choreo, sizeof(out->next_choreo), "%.15s", raw_nchoreo);
	if (raw_ntarget[0]) {
		normalize_target(out->next_target, sizeof(out->next_target), raw_ntarget);
	}
	if (raw_nmove[0]) {
		normalize_move(out->next_move, sizeof(out->next_move), raw_nmove);
	}
	if (raw_nemote[0]) {
		normalize_emote(out->next_emote, sizeof(out->next_emote), raw_nemote);
	}
	companion_story_clean_ascii(out->next_caption, sizeof(out->next_caption), raw_ncap);

	int fx = extract_json_int(json, "x", 0);
	if (fx == 0) {
		fx = extract_json_int(json, "focus_x", 0);
	}
	out->focus_x = (fx >= 18 && fx <= 82) ? fx : 0;
	int nx = extract_json_int(json, "next_x", 0);
	out->next_x = (nx >= 18 && nx <= 82) ? nx : 0;

	if (!out->caption[0]) {
		if (out->next_caption[0]) {
			snprintf(out->caption, sizeof(out->caption), "%s", out->next_caption);
			out->next_caption[0] = '\0';
		} else {
			snprintf(out->caption, sizeof(out->caption), "%s",
				 out->act[0] ? out->act : "Check this out!");
		}
	}
	companion_story_enforce_beat(cue, cue_acts, out);
	parse_ai_clip(json, out->caption, &out->clip);
	return true;
}
