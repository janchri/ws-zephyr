/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "script.h"
#include "app_runtime.h"
#include "app_ui.h"
#include "draw_buf.h"
#include "hub_config.h"
#include "lua_bindings.h"
#include "network.h"
#include "platform.h"
#include "scene.h"
#include "script_memory.h"
#include "script_util.h"
#include "store.h"
#ifdef CONFIG_HTTP_CLIENT
#include "http_service.h"
#endif

#include <errno.h>
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/logging/log.h>
#include <zephyr/random/random.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/sys/sys_heap.h>

LOG_MODULE_REGISTER(desk_hub_lua);

static uint8_t lua_memory[512 * 1024] SCRIPT_RAM;
static char source[SCRIPT_SOURCE_MAX + 1] SCRIPT_RAM;
static struct sys_heap heap;
static unsigned instructions;

struct lua_standby_state {
	bool active;
	bool wifi_off;
	bool deep;
	int sleep_ms;
};
static struct lua_standby_state standby_state;

static atomic_t launch = ATOMIC_INIT(-1);
/* The UI thread writes this text. HTTP readers take a snapshot under status_lock. */
static char last_error[192];
static K_MUTEX_DEFINE(status_lock);

int script_take_launch(void)
{
	return atomic_set(&launch, -1);
}

int script_peek_launch(void)
{
	return (int)atomic_get(&launch);
}

bool script_launch_pending(void)
{
	return atomic_get(&launch) >= 0;
}

static void script_report_error(const char *error)
{
	k_mutex_lock(&status_lock, K_FOREVER);
	snprintf(last_error, sizeof(last_error), "%s", error);
	k_mutex_unlock(&status_lock);
}

void script_request_launch(unsigned slot)
{
	atomic_set(&launch, slot);
}

void script_get_error(char *error, size_t capacity)
{
	k_mutex_lock(&status_lock, K_FOREVER);
	snprintf(error, capacity, "%s", last_error);
	k_mutex_unlock(&status_lock);
}

static void *allocate(void *unused, void *ptr, size_t old_size, size_t size)
{
	ARG_UNUSED(unused);
	ARG_UNUSED(old_size);
	if (!size) {
		sys_heap_free(&heap, ptr);
		return NULL;
	}
	return sys_heap_realloc(&heap, ptr, size);
}

static void limit(lua_State *L, lua_Debug *debug)
{
	ARG_UNUSED(debug);
	if (++instructions >= 100) {
		luaL_error(L, "instruction budget exceeded");
	}
}

static int standby_lua(lua_State *L)
{
	if (lua_isboolean(L, 1) && !lua_toboolean(L, 1)) {
		standby_state.active = false;
		(void)desk_hub_network_resume();
		return 0;
	}
	if (!standby_state.active) {
		standby_state.active = true;
		standby_state.wifi_off = true;
		standby_state.deep = false;
		standby_state.sleep_ms = 60000;
	}
	if (lua_isnoneornil(L, 1)) {
		return 0;
	}
	luaL_checktype(L, 1, LUA_TTABLE);

	lua_getfield(L, 1, "wifi");
	if (lua_isboolean(L, -1)) {
		standby_state.wifi_off = !lua_toboolean(L, -1);
	}
	lua_pop(L, 1);

	lua_getfield(L, 1, "deep");
	if (lua_isboolean(L, -1)) {
		standby_state.deep = lua_toboolean(L, -1);
	}
	lua_pop(L, 1);

	lua_getfield(L, 1, "sleep_ms");
	if (lua_isnil(L, -1)) {
		lua_pop(L, 1);
		lua_getfield(L, 1, "interval");
	}
	if (lua_isnumber(L, -1)) {
		lua_Integer ms = lua_tointeger(L, -1);
		if (ms <= 0) {
			standby_state.sleep_ms = 0;
			standby_state.deep = true;
		} else {
			standby_state.sleep_ms = (int)CLAMP(ms, 1000, 3600000);
			standby_state.deep = false;
		}
	}
	lua_pop(L, 1);
	return 0;
}

static void open_app_environment(lua_State *L)
{
	luaL_requiref(L, "_G", luaopen_base, 1);
	lua_pop(L, 1);
	luaL_requiref(L, LUA_TABLIBNAME, luaopen_table, 1);
	lua_pop(L, 1);
	luaL_requiref(L, LUA_STRLIBNAME, luaopen_string, 1);
	lua_pop(L, 1);
	luaL_requiref(L, LUA_MATHLIBNAME, luaopen_math, 1);
	lua_pop(L, 1);
	static const char *const removed[] = {"dofile", "loadfile", "load",   "collectgarbage",
					      "print",  "pcall",    "xpcall", "setmetatable"};
	for (unsigned i = 0; i < ARRAY_SIZE(removed); ++i) {
		lua_pushnil(L);
		lua_setglobal(L, removed[i]);
	}
	lua_newtable(L);
	script_bindings_register(L, source, sizeof(source));
	lua_pushcfunction(L, standby_lua);
	lua_setfield(L, -2, "standby");
	script_util_register(L);
#ifdef CONFIG_HTTP_CLIENT
	script_http_register(L);
#endif
	draw_buf_register_lua(L);
	lua_pushinteger(L, app_ui_width());
	lua_setfield(L, -2, "width");
	lua_pushinteger(L, app_ui_height());
	lua_setfield(L, -2, "height");
	lua_setglobal(L, "hub");
	lua_gc(L, LUA_GCINC, 0);
	lua_gc(L, LUA_GCPARAM, LUA_GCPPAUSE, 115);
	lua_gc(L, LUA_GCPARAM, LUA_GCPSTEPMUL, 400);
	lua_sethook(L, limit, LUA_MASKCOUNT, 1000);
}

static int read_app_interval(lua_State *L, int fallback)
{
	lua_pushliteral(L, "interval");
	lua_rawget(L, 1);
	lua_Integer requested = lua_isinteger(L, -1) ? lua_tointeger(L, -1) : fallback;
	lua_pop(L, 1);
	return (int)CLAMP(requested, 50, 60000);
}

static void load_rig_module(lua_State *L)
{
	if (script_store_read_file("/data/lib/rig.lua", source, sizeof(source),
				   SCRIPT_SOURCE_MAX) != 0 ||
	    !source[0]) {
		return;
	}
	instructions = 0;
	if (luaL_loadbufferx(L, source, strlen(source), "rig", "t") == 0 &&
	    lua_pcall(L, 0, 1, 0) == 0 && lua_istable(L, -1)) {
		lua_getglobal(L, "hub");
		lua_insert(L, -2);
		lua_setfield(L, -2, "rig");
		lua_pop(L, 1);
	} else {
		lua_pop(L, 1);
	}
	lua_gc(L, LUA_GCCOLLECT, 0);
}

/* Leave the app table at stack index 1, or an error message on top. */
static int load_app(lua_State *L, int *interval)
{
	instructions = 0;
	int ret = luaL_loadbufferx(L, source, strlen(source), "app", "t");
	if (!ret) {
		load_rig_module(L);
		instructions = 0;
		ret = lua_pcall(L, 0, 1, 0);
	}
	if (!ret && !lua_istable(L, -1)) {
		lua_pushliteral(L, "app must return a table");
		ret = -EINVAL;
	}
	if (ret) {
		return ret;
	}
	lua_pushliteral(L, "render");
	lua_rawget(L, 1);
	if (!lua_isfunction(L, -1)) {
		lua_pop(L, 1);
		lua_pushliteral(L, "draw");
		lua_rawget(L, 1);
		bool is_card = lua_isfunction(L, -1);
		lua_pop(L, 1);
		if (is_card) {
			lua_getglobal(L, "hub");
			lua_getfield(L, -1, "module");
			lua_getfield(L, -1, "load");
			lua_pushliteral(L, "dashboard");
			instructions = 0;
			if (lua_pcall(L, 1, 1, 0) != 0) {
				return -EINVAL;
			}
			lua_getfield(L, -1, "app");
			lua_newtable(L);
			lua_pushvalue(L, 1);
			lua_setfield(L, -2, "card");
			instructions = 0;
			if (lua_pcall(L, 1, 1, 0) != 0) {
				return -EINVAL;
			}
			lua_replace(L, 1);
			lua_settop(L, 1);
		}
		lua_pushliteral(L, "render");
		lua_rawget(L, 1);
		if (!lua_isfunction(L, -1)) {
			lua_pushliteral(L, "app.render must be a function");
			return -EINVAL;
		}
	}
	lua_pop(L, 1);
	*interval = read_app_interval(L, 1000);
	lua_gc(L, LUA_GCCOLLECT, 0);
	return 0;
}

static bool standby_sleep_cycle(void)
{
	for (int i = 0; i < 4; ++i) {
		(void)app_ui_process();
		k_msleep(15);
	}
	if (script_launch_pending()) {
		return true;
	}
	if (standby_state.wifi_off) {
		(void)desk_hub_network_suspend();
	} else {
		(void)desk_hub_network_resume();
	}
	if (standby_state.deep || standby_state.sleep_ms <= 0) {
		if (desk_hub_platform_enter_standby() == 0) {
			return true;
		}
		while (true) {
			enum desk_hub_event wake_ev;
			if (app_runtime_next_event_timeout(&wake_ev, 100U) == 0 ||
			    script_launch_pending()) {
				return true;
			}
		}
	}
	bool woke_by_button = false;
	if (desk_hub_platform_standby_sleep((uint32_t)standby_state.sleep_ms, &woke_by_button) ==
	    0) {
		enum desk_hub_event dummy;
		while (desk_hub_event_get(&dummy, K_NO_WAIT) == 0) {
		}
		return woke_by_button || script_launch_pending();
	}
	int64_t deadline = k_uptime_get() + standby_state.sleep_ms;
	while (k_uptime_get() < deadline) {
		uint32_t slice = (uint32_t)MIN(deadline - k_uptime_get(), 100LL);
		enum desk_hub_event wake_ev;
		if (app_runtime_next_event_timeout(&wake_ev, slice) == 0 ||
		    script_launch_pending()) {
			return true;
		}
	}
	return false;
}

static int run_frames(lua_State *L, int interval)
{
	int ret;
	app_ui_clear(true);
	int64_t next = 0;
	while (true) {
		enum desk_hub_event event;
		int64_t now = k_uptime_get();
		uint32_t wait_ms = now < next ? (uint32_t)MIN(next - now, 100LL) : 0U;
		bool received = app_runtime_next_event_timeout(&event, wait_ms) == 0;
		if (received && event == DESK_HUB_EVENT_BACK) {
			break;
		}
		if (!received && k_uptime_get() < next) {
			continue;
		}
		int64_t frame_start = k_uptime_get();
		const char *name = !received                             ? "tick"
				   : event == DESK_HUB_EVENT_SHORT_LEFT  ? "left"
				   : event == DESK_HUB_EVENT_SHORT_RIGHT ? "right"
									 : "select";
		lua_settop(L, 1);
		lua_pushliteral(L, "render");
		lua_rawget(L, 1);
		lua_pushstring(L, name);
		instructions = 0;
		ret = lua_pcall(L, 1, 1, 0);
		if (ret) {
			return ret;
		}
		lua_pushcfunction(L, script_scene_draw);
		lua_insert(L, -2);
		instructions = 0;
		ret = lua_pcall(L, 1, 0, 0);
		if (ret) {
			return ret;
		}
		lua_settop(L, 1);
		if (lua_gc(L, LUA_GCCOUNT, 0) > 320) {
			lua_gc(L, LUA_GCCOLLECT, 0);
		} else {
			lua_gc(L, LUA_GCSTEP, 16);
		}
		if (standby_state.active) {
			if (standby_sleep_cycle()) {
				break;
			}
			next = 0;
			continue;
		}
		interval = read_app_interval(L, interval);
		next = frame_start + interval;
	}
	lua_settop(L, 1);
	lua_pushliteral(L, "on_exit");
	lua_rawget(L, 1);
	if (lua_isfunction(L, -1)) {
		instructions = 0;
		(void)lua_pcall(L, 0, 0, 0);
	}
	lua_settop(L, 1);
	return 0;
}

static void show_app_error(void)
{
	app_ui_clear(true);
	app_ui_text(12, 12, "APP ERROR", 3, false);
	app_ui_text(12, 52, last_error, 1, false);
	app_ui_text(12, 266, "Press any button to return", 1, false);
	while (true) {
		enum desk_hub_event event;
		if (app_runtime_next_event(&event) == 0) {
			break;
		}
	}
}

static int run_loaded_source(const char *tag, const struct lua_standby_state *initial_standby)
{
	sys_heap_init(&heap, lua_memory, sizeof(lua_memory));
	lua_State *L = lua_newstate(allocate, NULL, sys_rand32_get());
	if (!L) {
		return -ENOMEM;
	}
	script_bindings_reset();
	standby_state = initial_standby ? *initial_standby : (struct lua_standby_state){0};
	script_scene_reset();
	draw_buf_reset();
	script_report_error("");
	open_app_environment(L);
	int interval;
	int ret = load_app(L, &interval);
	if (!ret) {
		ret = run_frames(L, interval);
	}
	bool was_standby = standby_state.active;
	standby_state = (struct lua_standby_state){0};
	desk_hub_platform_standby_exit();
	(void)desk_hub_network_resume();
	if (was_standby) {
		enum desk_hub_event dummy;
		while (desk_hub_event_get(&dummy, K_NO_WAIT) == 0) {
		}
	}
	app_runtime_note_activity();
	if (ret) {
		const char *message = lua_tostring(L, -1);
		script_report_error(message ? message : "Lua error");
		LOG_ERR("app=%s phase=run error=%s", tag, last_error);
		ret = -EINVAL;
	}
	lua_close(L);
	if (ret) {
		show_app_error();
	}
	return ret;
}

int script_run(unsigned slot)
{
	int64_t started = k_uptime_get();
	LOG_INF("app=lua slot=%u lifecycle=start", slot + 1);
	int ret = script_store_read(slot, source, sizeof(source));
	if (ret) {
		LOG_ERR("app=lua slot=%u phase=load rc=%d", slot + 1, ret);
		return ret;
	}
	ret = run_loaded_source("lua", NULL);
	LOG_INF("app=lua slot=%u lifecycle=done rc=%d duration_ms=%lld", slot + 1, ret,
		k_uptime_get() - started);
	return ret;
}

int script_run_source(const char *tag, const char *code)
{
	if (!code) {
		return -EINVAL;
	}
	size_t len = strlen(code);
	if (!len || len > SCRIPT_SOURCE_MAX) {
		return -EINVAL;
	}
	memcpy(source, code, len + 1);
	return run_loaded_source(tag ? tag : "builtin", NULL);
}

int script_run_standby(void)
{
	struct hub_config cfg;
	hub_config_get(&cfg);
	const char *app = cfg.standby_app[0] ? cfg.standby_app : "standby";
	int sleep_ms = cfg.standby_update_sec <= 0 ? 0 : cfg.standby_update_sec * 1000;

	int len = snprintf(
		source, sizeof(source),
		"local m=hub.module.load('%s',true) or hub.module.load('standby',true)\n"
		"if m then return m end\n"
		"return {render=function() return {"
		"{text='STANDBY',x=0,y=96,width=400,scale=3,align='center'},"
		"{text='Press any button to wake',x=0,y=160,width=400,scale=2,align='center'}"
		"} end}\n",
		app);
	if (len <= 0 || (size_t)len >= sizeof(source)) {
		return -ENOSPC;
	}
	struct lua_standby_state init = {
		.active = true,
		.wifi_off = cfg.standby_wifi_off,
		.deep = sleep_ms <= 0,
		.sleep_ms = sleep_ms <= 0 ? 0 : CLAMP(sleep_ms, 1000, 3600000),
	};
	app_runtime_set_in_standby(true);
	int ret = run_loaded_source("standby", &init);
	app_runtime_set_in_standby(false);
	return ret;
}
