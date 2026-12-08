/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "companion_ai.h"

#include "avatar_store.h"
#include "companion_memory.h"
#include "companion_story.h"
#include "http_client.h"
#include "hub_config.h"
#include "network.h"
#include "script_memory.h"

#include <lauxlib.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(desk_hub_ai);

#define AI_TIMEOUT_MS 12000

struct ai_beat {
	bool ok;
	struct companion_ai_beat data;
	char error[96];
};

enum ai_state {
	AI_IDLE,
	AI_RUNNING,
	AI_DONE,
};

static K_MUTEX_DEFINE(ai_lock);
static K_MUTEX_DEFINE(exec_lock);
static K_THREAD_STACK_DEFINE(ai_stack, 10240);
static struct k_thread ai_thread;

static enum ai_state state;
static char pending_name[AVATAR_NAME_MAX];
static char pending_ctx[256];
static struct ai_beat result_beat;
static struct ai_beat worker_beat SCRIPT_RAM;

static struct hub_config exec_cfg SCRIPT_RAM;
static struct ai_beat test_beat SCRIPT_RAM;
static char req_buf[4608] SCRIPT_RAM;
static char resp_buf[12288] SCRIPT_RAM;
static char content_buf[1024] SCRIPT_RAM;
static char mem_buf[COMPANION_MEMORY_MAX + 1] SCRIPT_RAM;
static char esc_mem[COMPANION_MEMORY_MAX + 512] SCRIPT_RAM;
static char esc_ctx_buf[320] SCRIPT_RAM;
static char esc_hist_buf[160] SCRIPT_RAM;
static char hist_raw_buf[140] SCRIPT_RAM;
static char life_raw_buf[160] SCRIPT_RAM;
static char esc_life_buf[200] SCRIPT_RAM;

void companion_ai_record_event(const char *kind)
{
	companion_memory_record_event(kind);
}

int companion_ai_memory_read(const char *name, char *out, size_t capacity)
{
	char acts[128] = {0};
	companion_rig_get_cue_acts("open", acts, sizeof(acts));
	return companion_memory_read(name, acts, out, capacity);
}

int companion_ai_memory_write(const char *name, const char *text, size_t length)
{
	return companion_memory_write(name, text, length);
}

int companion_ai_memory_reset(const char *name, char *out, size_t capacity)
{
	char acts[128] = {0};
	companion_rig_get_cue_acts("open", acts, sizeof(acts));
	return companion_memory_reset(name, acts, out, capacity);
}

static bool ai_network_ready(const struct hub_config *cfg)
{
	if (!hub_config_ai_ready(cfg)) {
		return false;
	}
	if (!desk_hub_network_wifi_is_enabled() || desk_hub_network_ap_is_enabled()) {
		return false;
	}
	return true;
}

static void execute_request_locked(const char *name, const char *ctx, struct ai_beat *out)
{
	memset(out, 0, sizeof(*out));
	hub_config_get(&exec_cfg);
	if (!ai_network_ready(&exec_cfg)) {
		snprintf(out->error, sizeof(out->error), "AI disabled or Wi-Fi unavailable");
		return;
	}

	enum story_cue cue = companion_story_classify_cue(ctx);
	char cue_acts[128] = {0}, all_acts[128] = {0};
	companion_rig_get_cue_acts(companion_story_cue_name(cue), cue_acts, sizeof(cue_acts));
	companion_rig_get_cue_acts("open", all_acts, sizeof(all_acts));

	companion_memory_history_text(hist_raw_buf, sizeof(hist_raw_buf));
	companion_memory_life_snapshot(life_raw_buf, sizeof(life_raw_buf), NULL, NULL, NULL);
	if (companion_memory_read(name ? name : "mochi", all_acts, mem_buf, sizeof(mem_buf)) != 0) {
		companion_memory_format_default(name, all_acts, mem_buf, sizeof(mem_buf));
	}
	companion_story_json_escape(esc_mem, sizeof(esc_mem), mem_buf);
	companion_story_json_escape(esc_ctx_buf, sizeof(esc_ctx_buf), ctx);
	companion_story_json_escape(esc_hist_buf, sizeof(esc_hist_buf), hist_raw_buf);
	companion_story_json_escape(esc_life_buf, sizeof(esc_life_buf), life_raw_buf);

	const char *model = exec_cfg.ai_model[0]
				    ? exec_cfg.ai_model
				    : (!strcmp(exec_cfg.ai_provider, "groq") ? "openai/gpt-oss-120b"
									     : "gpt-4.1-nano");
	if (companion_story_build_request(req_buf, sizeof(req_buf), model, cue, cue_acts, esc_mem,
					  esc_ctx_buf, esc_life_buf, esc_hist_buf) < 0) {
		snprintf(out->error, sizeof(out->error), "Prompt too large");
		return;
	}

	size_t resp_len = 0;
	int status = 0;
	int rc = desk_hub_http_client_post_json(exec_cfg.ai_url, exec_cfg.ai_key, req_buf,
						AI_TIMEOUT_MS, resp_buf, sizeof(resp_buf),
						&resp_len, &status);
	if (rc != 0) {
		snprintf(out->error, sizeof(out->error), "Network error (%d)", rc);
		return;
	}
	if (status < 200 || status >= 300) {
		char err_msg[64] = {0};
		if (companion_story_extract_json_str(resp_buf, "message", err_msg,
						     sizeof(err_msg))) {
			char clean[64];
			companion_story_clean_ascii(clean, sizeof(clean), err_msg);
			snprintf(out->error, sizeof(out->error), "HTTP %d: %.50s", status, clean);
		} else {
			snprintf(out->error, sizeof(out->error), "HTTP %d from AI provider",
				 status);
		}
		return;
	}

	if (!companion_story_parse_response(resp_buf, ctx, cue_acts, all_acts, content_buf,
					    sizeof(content_buf), &out->data, out->error,
					    sizeof(out->error))) {
		return;
	}

	companion_memory_record_caption(out->data.caption);
	out->ok = true;
	LOG_INF("AI beat for %s: cue=%d mood=%s act=%s choreo=%s caption=\"%s\"", name ? name : "?",
		(int)cue, out->data.mood, out->data.act[0] ? out->data.act : "-", out->data.choreo,
		out->data.caption);
}

static void execute_request(const char *name, const char *ctx, struct ai_beat *out)
{
	k_mutex_lock(&exec_lock, K_FOREVER);
	execute_request_locked(name, ctx, out);
	k_mutex_unlock(&exec_lock);
}

static void ai_worker(void *a, void *b, void *c)
{
	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);

	char name[AVATAR_NAME_MAX];
	char ctx[256];
	k_mutex_lock(&ai_lock, K_FOREVER);
	snprintf(name, sizeof(name), "%s", pending_name);
	snprintf(ctx, sizeof(ctx), "%s", pending_ctx);
	k_mutex_unlock(&ai_lock);

	execute_request(name, ctx, &worker_beat);

	k_mutex_lock(&ai_lock, K_FOREVER);
	result_beat = worker_beat;
	state = AI_DONE;
	k_mutex_unlock(&ai_lock);
}

bool companion_ai_is_enabled(void)
{
	struct hub_config cfg;
	hub_config_get(&cfg);
	return ai_network_ready(&cfg);
}

bool companion_ai_start(const char *name, const char *context)
{
	if (!companion_ai_is_enabled()) {
		return false;
	}
	k_mutex_lock(&ai_lock, K_FOREVER);
	if (state == AI_RUNNING) {
		k_mutex_unlock(&ai_lock);
		return false;
	}
	snprintf(pending_name, sizeof(pending_name), "%s", name ? name : "mochi");
	snprintf(pending_ctx, sizeof(pending_ctx), "%s", context ? context : "card=solo");
	state = AI_RUNNING;
	k_mutex_unlock(&ai_lock);

	k_thread_create(&ai_thread, ai_stack, K_THREAD_STACK_SIZEOF(ai_stack), ai_worker, NULL,
			NULL, NULL, CONFIG_MAIN_THREAD_PRIORITY, 0, K_NO_WAIT);
	k_thread_name_set(&ai_thread, "desk_hub_ai");
	return true;
}

bool companion_ai_take_beat(struct companion_ai_beat *out)
{
	if (!out) {
		return false;
	}
	k_mutex_lock(&ai_lock, K_FOREVER);
	if (state != AI_DONE) {
		k_mutex_unlock(&ai_lock);
		return false;
	}
	struct ai_beat beat = result_beat;
	state = AI_IDLE;
	k_mutex_unlock(&ai_lock);
	if (!beat.ok) {
		return false;
	}
	*out = beat.data;
	return true;
}

static int lua_ai_enabled(lua_State *L)
{
	lua_pushboolean(L, companion_ai_is_enabled());
	return 1;
}

static int lua_ai_request(lua_State *L)
{
	char active[AVATAR_NAME_MAX] = "mochi";
	const char *name = active;
	const char *ctx = "card=clock";
	if (lua_gettop(L) >= 2) {
		name = luaL_optstring(L, 1, "mochi");
		ctx = luaL_optstring(L, 2, "card=clock");
	} else if (lua_gettop(L) == 1) {
		(void)avatar_store_get_active(active, sizeof(active));
		ctx = luaL_optstring(L, 1, "card=clock");
	} else {
		(void)avatar_store_get_active(active, sizeof(active));
	}
	lua_pushboolean(L, companion_ai_start(name, ctx));
	return 1;
}

static int lua_ai_event(lua_State *L)
{
	const char *kind = luaL_optstring(L, 1, "");
	companion_ai_record_event(kind);
	return 0;
}

static int lua_ai_poll(lua_State *L)
{
	k_mutex_lock(&ai_lock, K_FOREVER);
	if (state != AI_DONE) {
		k_mutex_unlock(&ai_lock);
		lua_pushnil(L);
		return 1;
	}
	struct ai_beat beat = result_beat;
	state = AI_IDLE;
	k_mutex_unlock(&ai_lock);

	if (!beat.ok) {
		lua_pushboolean(L, false);
		return 1;
	}
	lua_newtable(L);
	lua_pushstring(L, beat.data.mood);
	lua_setfield(L, -2, "mood");
	if (beat.data.act[0]) {
		lua_pushstring(L, beat.data.act);
		lua_setfield(L, -2, "act");
	}
	if (beat.data.choreo[0]) {
		lua_pushstring(L, beat.data.choreo);
		lua_setfield(L, -2, "choreo");
	}
	if (beat.data.target[0]) {
		lua_pushstring(L, beat.data.target);
		lua_setfield(L, -2, "target");
	}
	if (beat.data.ctx_tag[0]) {
		lua_pushstring(L, beat.data.ctx_tag);
		lua_setfield(L, -2, "tag");
	}
	lua_pushstring(L, beat.data.move);
	lua_setfield(L, -2, "move");
	lua_pushstring(L, beat.data.emote);
	lua_setfield(L, -2, "emote");
	lua_pushstring(L, beat.data.caption);
	lua_setfield(L, -2, "caption");
	if (beat.data.focus_x > 0) {
		lua_pushinteger(L, beat.data.focus_x);
		lua_setfield(L, -2, "focus_x");
	}
	if (beat.data.next_mood[0]) {
		lua_pushstring(L, beat.data.next_mood);
		lua_setfield(L, -2, "next_mood");
	}
	if (beat.data.next_act[0]) {
		lua_pushstring(L, beat.data.next_act);
		lua_setfield(L, -2, "next_act");
	}
	if (beat.data.next_choreo[0]) {
		lua_pushstring(L, beat.data.next_choreo);
		lua_setfield(L, -2, "next_choreo");
	}
	if (beat.data.next_target[0]) {
		lua_pushstring(L, beat.data.next_target);
		lua_setfield(L, -2, "next_target");
	}
	if (beat.data.next_move[0]) {
		lua_pushstring(L, beat.data.next_move);
		lua_setfield(L, -2, "next_move");
	}
	if (beat.data.next_emote[0]) {
		lua_pushstring(L, beat.data.next_emote);
		lua_setfield(L, -2, "next_emote");
	}
	if (beat.data.next_x > 0) {
		lua_pushinteger(L, beat.data.next_x);
		lua_setfield(L, -2, "next_x");
	}
	if (beat.data.next_caption[0]) {
		lua_pushstring(L, beat.data.next_caption);
		lua_setfield(L, -2, "next_caption");
	}
	if (beat.data.clip.kf_count >= 2) {
		lua_newtable(L);
		for (uint8_t i = 0; i < beat.data.clip.kf_count; ++i) {
			const struct rig_keyframe *k = &beat.data.clip.kf[i];
			lua_newtable(L);
			lua_pushinteger(L, k->t);
			lua_setfield(L, -2, "t");
			lua_pushnumber(L, (double)k->x);
			lua_setfield(L, -2, "x");
			lua_pushnumber(L, (double)k->lift);
			lua_setfield(L, -2, "lift");
			lua_pushnumber(L, (double)k->squash);
			lua_setfield(L, -2, "squash");
			lua_pushnumber(L, (double)k->lean);
			lua_setfield(L, -2, "lean");
			lua_pushnumber(L, (double)k->head);
			lua_setfield(L, -2, "head");
			lua_pushnumber(L, (double)k->arm_l);
			lua_setfield(L, -2, "arm_l");
			lua_pushnumber(L, (double)k->arm_r);
			lua_setfield(L, -2, "arm_r");
			lua_pushnumber(L, (double)k->extra);
			lua_setfield(L, -2, "extra");
			lua_pushinteger(L, k->face);
			lua_setfield(L, -2, "face");
			lua_rawseti(L, -2, i + 1);
		}
		lua_setfield(L, -2, "kf");
		if (beat.data.clip.prop_mode != RIG_PROP_NONE) {
			static const char *const pm[] = {"none", "float", "orbit",
							 "head", "fly",   "bounce"};
			lua_pushstring(L, pm[MIN((unsigned)beat.data.clip.prop_mode, 5U)]);
			lua_setfield(L, -2, "prop_mode");
			lua_newtable(L);
			for (int r = 0; r < 8; ++r) {
				char row[9];
				for (int c = 0; c < 8; ++c) {
					row[c] = (beat.data.clip.prop_rows[r] & (0x80U >> c)) ? '#'
											      : '.';
				}
				row[8] = '\0';
				lua_pushstring(L, row);
				lua_rawseti(L, -2, r + 1);
			}
			lua_setfield(L, -2, "prop");
		}
	}
	return 1;
}

void companion_ai_register_lua(lua_State *L)
{
	lua_newtable(L);
	const luaL_Reg funcs[] = {
		{"enabled", lua_ai_enabled},
		{"request", lua_ai_request},
		{"poll", lua_ai_poll},
		{"event", lua_ai_event},
		{NULL, NULL},
	};
	luaL_setfuncs(L, funcs, 0);
	lua_setfield(L, -2, "ai");
}

int companion_ai_test_json(char *out, size_t capacity)
{
	k_mutex_lock(&exec_lock, K_FOREVER);
	hub_config_get(&exec_cfg);
	if (!hub_config_ai_ready(&exec_cfg)) {
		k_mutex_unlock(&exec_lock);
		snprintf(out, capacity,
			 "{\"ok\":false,\"error\":\"Select a provider and save your API key "
			 "first.\"}");
		return 400;
	}
	if (!desk_hub_network_wifi_is_enabled() || desk_hub_network_ap_is_enabled()) {
		k_mutex_unlock(&exec_lock);
		snprintf(out, capacity,
			 "{\"ok\":false,\"error\":\"Wi-Fi is offline. Connect Wi-Fi first.\"}");
		return 503;
	}
	char name[AVATAR_NAME_MAX] = "mochi";
	(void)avatar_store_get_active(name, sizeof(name));

	execute_request_locked(name, "scene=test;prop_x=90;event=user clicked Test Companion AI",
			       &test_beat);
	if (!test_beat.ok) {
		char esc[128];
		companion_story_json_escape(esc, sizeof(esc), test_beat.error);
		k_mutex_unlock(&exec_lock);
		snprintf(out, capacity, "{\"ok\":false,\"error\":\"%s\"}", esc);
		return 502;
	}
	char cap_esc[64], ncap_esc[64];
	int bond = 55, energy = 75, curiosity = 60;
	companion_memory_life_snapshot(life_raw_buf, sizeof(life_raw_buf), &bond, &energy,
				       &curiosity);
	companion_story_json_escape(cap_esc, sizeof(cap_esc), test_beat.data.caption);
	companion_story_json_escape(ncap_esc, sizeof(ncap_esc), test_beat.data.next_caption);
	snprintf(out, capacity,
		 "{\"ok\":true,\"companion\":\"%s\",\"mood\":\"%s\",\"act\":\"%s\","
		 "\"choreo\":\"%s\",\"target\":\"%s\",\"move\":\"%s\",\"x\":%d,\"emote\":\"%s\","
		 "\"caption\":\"%s\",\"next_mood\":\"%s\",\"next_act\":\"%s\","
		 "\"next_choreo\":\"%s\",\"next_target\":\"%s\",\"next_move\":\"%s\","
		 "\"next_x\":%d,\"next_emote\":\"%s\",\"next_caption\":\"%s\","
		 "\"kf_count\":%u,\"prop_mode\":%u,\"bond\":%d,\"energy\":%d,\"curiosity\":%d}",
		 name, test_beat.data.mood, test_beat.data.act, test_beat.data.choreo,
		 test_beat.data.target, test_beat.data.move, test_beat.data.focus_x,
		 test_beat.data.emote, cap_esc, test_beat.data.next_mood, test_beat.data.next_act,
		 test_beat.data.next_choreo, test_beat.data.next_target, test_beat.data.next_move,
		 test_beat.data.next_x, test_beat.data.next_emote, ncap_esc,
		 (unsigned)test_beat.data.clip.kf_count, (unsigned)test_beat.data.clip.prop_mode,
		 bond, energy, curiosity);
	k_mutex_unlock(&exec_lock);
	return 200;
}
