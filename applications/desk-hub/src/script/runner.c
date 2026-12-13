/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define _POSIX_C_SOURCE 200809L
#include "script.h"
#include "app_runtime.h"
#include "app_ui.h"
#include "avatar_store.h"
#include "battery.h"
#include "draw_buf.h"
#include "hub_config.h"
#include "network.h"
#include "platform.h"
#include "store.h"
#include "scene.h"
#include "script_memory.h"
#include "script_util.h"
#include <zephyr/fs/fs.h>
#ifdef CONFIG_HTTP_CLIENT
#include "http_service.h"
#endif
#include <zephyr/sys/atomic.h>
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
#include <errno.h>
#include <string.h>
#include <time.h>
#include <zephyr/sys/sys_heap.h>
#include <zephyr/random/random.h>
#include <zephyr/sys/clock.h>
#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(desk_hub_lua);

static uint8_t lua_memory[512 * 1024] SCRIPT_RAM;
static char source[SCRIPT_SOURCE_MAX + 1] SCRIPT_RAM;
static struct sys_heap heap;
static unsigned instructions;
static bool loading_avatar;
static bool loading_module;

static atomic_t launch = ATOMIC_INIT(-1);
/* The UI thread writes this text. HTTP readers take a snapshot under status_lock. */
static char last_error[192];
static K_MUTEX_DEFINE(status_lock);

int script_take_launch(void)
{
	return atomic_set(&launch, -1);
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

static void integer(lua_State *L, const char *key, lua_Integer value)
{
	lua_pushinteger(L, value);
	lua_setfield(L, -2, key);
}

static void text(lua_State *L, const char *key, const char *value)
{
	lua_pushstring(L, value);
	lua_setfield(L, -2, key);
}

static int clock_source(lua_State *L)
{
	struct timespec now;
	struct tm utc;

	if (sys_clock_gettime(SYS_CLOCK_REALTIME, &now) || !gmtime_r(&now.tv_sec, &utc)) {
		return luaL_error(L, "clock unavailable");
	}
	char time_text[9], date_text[11];
	if (!strftime(time_text, sizeof(time_text), "%H:%M:%S", &utc) ||
	    !strftime(date_text, sizeof(date_text), "%Y-%m-%d", &utc)) {
		return luaL_error(L, "clock out of range");
	}
	bool synced = false;
	desk_hub_network_clock_status(&synced, NULL);
	lua_newtable(L);
	text(L, "time", time_text);
	text(L, "date", date_text);
	integer(L, "hour", utc.tm_hour);
	integer(L, "minute", utc.tm_min);
	integer(L, "second", utc.tm_sec);
	integer(L, "year", utc.tm_year + 1900);
	integer(L, "month", utc.tm_mon + 1);
	integer(L, "day", utc.tm_mday);
	lua_pushboolean(L, synced);
	lua_setfield(L, -2, "synced");
	return 1;
}

static int buttons_source(lua_State *L)
{
	lua_newtable(L);
	lua_pushboolean(L, desk_hub_button_is_pressed(DESK_HUB_BUTTON_LEFT));
	lua_setfield(L, -2, "left");
	lua_pushboolean(L, desk_hub_button_is_pressed(DESK_HUB_BUTTON_RIGHT));
	lua_setfield(L, -2, "right");
	return 1;
}

static int avatar_list_lua(lua_State *L)
{
	char names[AVATAR_LIST_MAX][AVATAR_NAME_MAX];
	size_t count = avatar_store_list(names, ARRAY_SIZE(names));
	lua_createtable(L, (int)count, 0);
	for (size_t i = 0; i < count; ++i) {
		lua_pushstring(L, names[i]);
		lua_rawseti(L, -2, (lua_Integer)(i + 1));
	}
	return 1;
}

static int avatar_current_lua(lua_State *L)
{
	char name[AVATAR_NAME_MAX];
	if (avatar_store_get_active(name, sizeof(name)) != 0) {
		lua_pushnil(L);
	} else {
		lua_pushstring(L, name);
	}
	return 1;
}

static int avatar_load_lua(lua_State *L)
{
	if (loading_avatar) {
		return luaL_error(L, "nested avatar load is not allowed");
	}
	char name[AVATAR_NAME_MAX];
	if (lua_isnoneornil(L, 1)) {
		if (avatar_store_get_active(name, sizeof(name)) != 0) {
			return luaL_error(L, "no avatars installed");
		}
	} else {
		const char *arg = luaL_checkstring(L, 1);
		if (strlen(arg) >= sizeof(name)) {
			return luaL_error(L, "invalid avatar name");
		}
		snprintk(name, sizeof(name), "%s", arg);
	}
	/* Reuse the static source buffer; caller chunk is already compiled to bytecode. */
	int ret = avatar_store_read(name, source, sizeof(source));
	if (ret) {
		return luaL_error(L, "avatar '%s' unavailable (%d)", name, ret);
	}
	loading_avatar = true;
	lua_gc(L, LUA_GCCOLLECT, 0);
	ret = luaL_loadbufferx(L, source, strlen(source), name, "t");
	if (ret) {
		loading_avatar = false;
		return lua_error(L);
	}
	int call_rc = lua_pcall(L, 0, 1, 0);
	loading_avatar = false;
	if (call_rc) {
		return lua_error(L);
	}
	if (!lua_istable(L, -1)) {
		return luaL_error(L, "avatar '%s' must return a table", name);
	}
	return 1;
}

static int avatar_set_active_lua(lua_State *L)
{
	const char *name = luaL_checkstring(L, 1);
	lua_pushboolean(L, avatar_store_set_active(name) == 0);
	return 1;
}

static int avatar_calm_lua(lua_State *L)
{
	if (!lua_isnoneornil(L, 1)) {
		(void)avatar_store_set_calm(lua_toboolean(L, 1));
	}
	lua_pushboolean(L, avatar_store_get_calm());
	return 1;
}

static void register_avatar_service(lua_State *L)
{
	lua_newtable(L);
	const luaL_Reg funcs[] = {
		{"list", avatar_list_lua},
		{"current", avatar_current_lua},
		{"set_active", avatar_set_active_lua},
		{"calm", avatar_calm_lua},
		{"load", avatar_load_lua},
		{NULL, NULL},
	};
	luaL_setfuncs(L, funcs, 0);
	lua_setfield(L, -2, "avatar");
}

static bool valid_module_name(const char *name)
{
	if (!name || !name[0]) {
		return false;
	}
	size_t n = 0;
	for (; name[n]; ++n) {
		char c = name[n];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
		      c == '_' || c == '-')) {
			return false;
		}
	}
	return n >= 1 && n < 32;
}

static int module_load_lua(lua_State *L)
{
	if (loading_module || loading_avatar) {
		return luaL_error(L, "nested module load is not allowed");
	}
	const char *name = luaL_checkstring(L, 1);
	bool optional = lua_toboolean(L, 2);
	if (!valid_module_name(name)) {
		if (optional) {
			lua_pushnil(L);
			return 1;
		}
		return luaL_error(L, "invalid module name");
	}
	char path[96];
	struct fs_dirent info;
	snprintk(path, sizeof(path), "/data/lib/%.31s.lua", name);
	int ret = fs_stat(path, &info);
	if (ret) {
		snprintk(path, sizeof(path), "/data/apps/%.31s.lua", name);
		ret = fs_stat(path, &info);
	}
	if (ret || info.type != FS_DIR_ENTRY_FILE || info.size == 0 ||
	    info.size > SCRIPT_SOURCE_MAX) {
		if (optional) {
			lua_pushnil(L);
			return 1;
		}
		return luaL_error(L, "module '%s' unavailable (%d)", name, ret ? ret : -EINVAL);
	}
	struct fs_file_t f;
	fs_file_t_init(&f);
	ret = fs_open(&f, path, FS_O_READ);
	if (ret) {
		return luaL_error(L, "module '%s' open failed (%d)", name, ret);
	}
	ssize_t n = fs_read(&f, source, info.size);
	int cret = fs_close(&f);
	if (n < 0 || (size_t)n != info.size || cret) {
		return luaL_error(L, "module '%s' read failed", name);
	}
	source[info.size] = '\0';
	loading_module = true;
	lua_gc(L, LUA_GCCOLLECT, 0);
	ret = luaL_loadbufferx(L, source, info.size, name, "t");
	if (ret) {
		loading_module = false;
		return lua_error(L);
	}
	int call_rc = lua_pcall(L, 0, 1, 0);
	loading_module = false;
	if (call_rc) {
		return lua_error(L);
	}
	if (!lua_istable(L, -1)) {
		return luaL_error(L, "module '%s' must return a table", name);
	}
	return 1;
}

static int module_list_lua(lua_State *L)
{
	lua_newtable(L);
	struct fs_dir_t dir;
	struct fs_dirent entry;
	fs_dir_t_init(&dir);
	if (fs_opendir(&dir, "/data/apps") != 0) {
		return 1;
	}
	lua_Integer idx = 1;
	while (fs_readdir(&dir, &entry) == 0 && entry.name[0]) {
		size_t n = strlen(entry.name);
		if (entry.type != FS_DIR_ENTRY_FILE || n <= 4 || n - 4 >= 32 ||
		    strcmp(entry.name + n - 4, ".lua") != 0) {
			continue;
		}
		char id[32];
		memcpy(id, entry.name, n - 4);
		id[n - 4] = '\0';
		if (!valid_module_name(id)) {
			continue;
		}
		lua_pushstring(L, id);
		lua_rawseti(L, -2, idx++);
	}
	(void)fs_closedir(&dir);
	return 1;
}

static void register_module_service(lua_State *L)
{
	lua_newtable(L);
	static const luaL_Reg funcs[] = {
		{"load", module_load_lua},
		{"list", module_list_lua},
		{NULL, NULL},
	};
	luaL_setfuncs(L, funcs, 0);
	lua_setfield(L, -2, "module");
}

static int memory_read_lua(lua_State *L)
{
	const char *name = luaL_checkstring(L, 1);
	char buf[COMPANION_MEMORY_MAX + 1];
	if (avatar_store_memory_read(name, buf, sizeof(buf)) != 0) {
		lua_pushnil(L);
	} else {
		lua_pushstring(L, buf);
	}
	return 1;
}

static int memory_read_life_lua(lua_State *L)
{
	char buf[COMPANION_LIFE_MAX + 1];
	if (avatar_store_life_read(buf, sizeof(buf)) != 0) {
		lua_pushnil(L);
	} else {
		lua_pushstring(L, buf);
	}
	return 1;
}

static int memory_write_life_lua(lua_State *L)
{
	size_t len = 0;
	const char *text = luaL_checklstring(L, 1, &len);
	lua_pushboolean(L, avatar_store_life_write(text, len) == 0);
	return 1;
}

static void register_memory_service(lua_State *L)
{
	lua_newtable(L);
	static const luaL_Reg funcs[] = {
		{"read", memory_read_lua},
		{"read_life", memory_read_life_lua},
		{"write_life", memory_write_life_lua},
		{NULL, NULL},
	};
	luaL_setfuncs(L, funcs, 0);
	lua_setfield(L, -2, "memory");
}

static int config_source(lua_State *L)
{
	struct hub_config c;
	hub_config_get(&c);
	lua_newtable(L);
	text(L, "city", c.city);
	text(L, "lat", c.lat);
	text(L, "lon", c.lon);
	text(L, "stop_id", c.stop_id);
	text(L, "stop_name", c.stop_name);
	integer(L, "team_id", c.team_id);
	text(L, "tz", c.tz);
	text(L, "cards", c.cards);
	integer(L, "focus_min", c.focus_min);
	integer(L, "break_min", c.break_min);
	integer(L, "hydrate_min", c.hydrate_min);
	integer(L, "auto_rotate", c.auto_rotate);
	lua_pushboolean(L, c.auto_home);
	lua_setfield(L, -2, "auto_home");
	lua_pushboolean(L, c.battery_mode);
	lua_setfield(L, -2, "battery_mode");
	text(L, "ai_provider", c.ai_provider);
	text(L, "ai_model", c.ai_model);
	lua_pushboolean(L, hub_config_ai_ready(&c));
	lua_setfield(L, -2, "ai_enabled");
	return 1;
}

static int device_source(lua_State *L)
{
	struct desk_hub_battery_status bat;
	desk_hub_battery_status(&bat);
	lua_newtable(L);
	lua_pushboolean(L, desk_hub_network_wifi_is_enabled());
	lua_setfield(L, -2, "wifi_enabled");
	lua_pushboolean(L, desk_hub_network_ap_is_enabled());
	lua_setfield(L, -2, "ap_mode");
	text(L, "setup_hint", desk_hub_platform_setup_hint());
	lua_pushboolean(L, bat.available);
	lua_setfield(L, -2, "battery_available");
	if (bat.available) {
		integer(L, "battery_mv", bat.voltage_mv);
		if (bat.soc_pct >= 0) {
			integer(L, "battery_pct", bat.soc_pct);
		}
	}
	return 1;
}

static int log_source(lua_State *L)
{
	const char *msg = luaL_checkstring(L, 1);

	LOG_INF("%s", msg);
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
	const char *removed[] = {"dofile", "loadfile", "load",   "collectgarbage",
				 "print",  "pcall",    "xpcall", "setmetatable"};
	for (unsigned i = 0; i < ARRAY_SIZE(removed); ++i) {
		lua_pushnil(L);
		lua_setglobal(L, removed[i]);
	}
	lua_newtable(L);
	const luaL_Reg functions[] = {{"clock", clock_source},   {"buttons", buttons_source},
				      {"config", config_source}, {"device", device_source},
				      {"log", log_source},       {NULL, NULL}};
	luaL_setfuncs(L, functions, 0);
	register_avatar_service(L);
	register_module_service(L);
	register_memory_service(L);
	script_util_register(L);
#ifdef CONFIG_HTTP_CLIENT
	script_http_register(L);
#endif
	draw_buf_register_lua(L);
	integer(L, "width", app_ui_width());
	integer(L, "height", app_ui_height());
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
	struct fs_dirent info;
	if (fs_stat("/data/lib/rig.lua", &info) != 0 || info.type != FS_DIR_ENTRY_FILE ||
	    info.size == 0 || info.size > SCRIPT_SOURCE_MAX) {
		return;
	}
	struct fs_file_t f;
	fs_file_t_init(&f);
	if (fs_open(&f, "/data/lib/rig.lua", FS_O_READ) != 0) {
		return;
	}
	ssize_t n = fs_read(&f, source, info.size);
	int cret = fs_close(&f);
	if (n != (ssize_t)info.size || cret != 0) {
		return;
	}
	source[info.size] = '\0';
	instructions = 0;
	if (luaL_loadbufferx(L, source, info.size, "rig", "t") == 0 && lua_pcall(L, 0, 1, 0) == 0 &&
	    lua_istable(L, -1)) {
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

static int run_loaded_source(const char *tag)
{
	sys_heap_init(&heap, lua_memory, sizeof(lua_memory));
	lua_State *L = lua_newstate(allocate, NULL, sys_rand32_get());
	if (!L) {
		return -ENOMEM;
	}
	loading_avatar = false;
	loading_module = false;
	script_scene_reset();
	draw_buf_reset();
	script_report_error("");
	open_app_environment(L);
	int interval;
	int ret = load_app(L, &interval);
	if (!ret) {
		ret = run_frames(L, interval);
	}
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
	ret = run_loaded_source("lua");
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
	return run_loaded_source(tag ? tag : "builtin");
}
