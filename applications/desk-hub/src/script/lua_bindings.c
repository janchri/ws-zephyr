/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define _POSIX_C_SOURCE 200809L
#include "lua_bindings.h"
#include "avatar_store.h"
#include "battery.h"
#include "event.h"
#include "hub_config.h"
#include "network.h"
#include "platform.h"
#include "store.h"

#include <errno.h>
#include <lauxlib.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <zephyr/fs/fs.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/clock.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(desk_hub_lua_bindings);

static char *shared_source;
static size_t shared_source_cap;
static bool loading_avatar;
static bool loading_module;

void script_bindings_reset(void)
{
	loading_avatar = false;
	loading_module = false;
}

static void integer_field(lua_State *L, const char *key, lua_Integer value)
{
	lua_pushinteger(L, value);
	lua_setfield(L, -2, key);
}

static void text_field(lua_State *L, const char *key, const char *value)
{
	lua_pushstring(L, value);
	lua_setfield(L, -2, key);
}

static void bool_field(lua_State *L, const char *key, bool value)
{
	lua_pushboolean(L, value);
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
	text_field(L, "time", time_text);
	text_field(L, "date", date_text);
	integer_field(L, "hour", utc.tm_hour);
	integer_field(L, "minute", utc.tm_min);
	integer_field(L, "second", utc.tm_sec);
	integer_field(L, "year", utc.tm_year + 1900);
	integer_field(L, "month", utc.tm_mon + 1);
	integer_field(L, "day", utc.tm_mday);
	bool_field(L, "synced", synced);
	return 1;
}

static int buttons_source(lua_State *L)
{
	lua_newtable(L);
	bool_field(L, "left", desk_hub_button_is_pressed(DESK_HUB_BUTTON_LEFT));
	bool_field(L, "right", desk_hub_button_is_pressed(DESK_HUB_BUTTON_RIGHT));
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
	int ret = avatar_store_read(name, shared_source, shared_source_cap);
	if (ret) {
		return luaL_error(L, "avatar '%s' unavailable (%d)", name, ret);
	}
	loading_avatar = true;
	lua_gc(L, LUA_GCCOLLECT, 0);
	ret = luaL_loadbufferx(L, shared_source, strlen(shared_source), name, "t");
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
	static const luaL_Reg funcs[] = {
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

static int module_load_lua(lua_State *L)
{
	if (loading_module || loading_avatar) {
		return luaL_error(L, "nested module load is not allowed");
	}
	const char *name = luaL_checkstring(L, 1);
	bool optional = lua_toboolean(L, 2);
	if (!script_valid_id(name, 32)) {
		if (optional) {
			lua_pushnil(L);
			return 1;
		}
		return luaL_error(L, "invalid module name");
	}
	char path[96];
	snprintk(path, sizeof(path), "/data/lib/%.31s.lua", name);
	int ret = script_store_read_file(path, shared_source, shared_source_cap, SCRIPT_SOURCE_MAX);
	if (ret == -ENOENT) {
		snprintk(path, sizeof(path), "/data/apps/%.31s.lua", name);
		ret = script_store_read_file(path, shared_source, shared_source_cap,
					     SCRIPT_SOURCE_MAX);
	}
	if (ret || !shared_source[0]) {
		if (optional) {
			lua_pushnil(L);
			return 1;
		}
		return luaL_error(L, "module '%s' unavailable (%d)", name, ret ? ret : -EINVAL);
	}
	loading_module = true;
	lua_gc(L, LUA_GCCOLLECT, 0);
	ret = luaL_loadbufferx(L, shared_source, strlen(shared_source), name, "t");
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
		if (!script_valid_id(id, sizeof(id))) {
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
	text_field(L, "city", c.city);
	text_field(L, "lat", c.lat);
	text_field(L, "lon", c.lon);
	text_field(L, "stop_id", c.stop_id);
	text_field(L, "stop_name", c.stop_name);
	integer_field(L, "team_id", c.team_id);
	text_field(L, "tz", c.tz);
	text_field(L, "cards", c.cards);
	integer_field(L, "focus_min", c.focus_min);
	integer_field(L, "break_min", c.break_min);
	integer_field(L, "hydrate_min", c.hydrate_min);
	integer_field(L, "auto_rotate", c.auto_rotate);
	bool_field(L, "auto_home", c.auto_home);
	bool_field(L, "battery_mode", c.battery_mode);
	text_field(L, "ai_provider", c.ai_provider);
	text_field(L, "ai_model", c.ai_model);
	bool_field(L, "ai_enabled", hub_config_ai_ready(&c));
	text_field(L, "standby_app", c.standby_app);
	integer_field(L, "standby_idle_min", c.standby_idle_min);
	integer_field(L, "standby_update_sec", c.standby_update_sec);
	bool_field(L, "standby_wifi_off", c.standby_wifi_off);
	bool_field(L, "standby_avatar", c.standby_avatar);
	bool_field(L, "standby_clock", c.standby_clock);
	bool_field(L, "standby_battery", c.standby_battery);
	return 1;
}

static int device_source(lua_State *L)
{
	struct desk_hub_battery_status bat;
	desk_hub_battery_status(&bat);
	lua_newtable(L);
	bool_field(L, "wifi_enabled", desk_hub_network_wifi_is_enabled());
	bool_field(L, "ap_mode", desk_hub_network_ap_is_enabled());
	text_field(L, "setup_hint", desk_hub_platform_setup_hint());
	bool_field(L, "battery_available", bat.available);
	if (bat.available) {
		integer_field(L, "battery_mv", bat.voltage_mv);
		if (bat.soc_pct >= 0) {
			integer_field(L, "battery_pct", bat.soc_pct);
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

void script_bindings_register(lua_State *L, char *scratch, size_t scratch_cap)
{
	shared_source = scratch;
	shared_source_cap = scratch_cap;
	static const luaL_Reg functions[] = {
		{"clock", clock_source},   {"buttons", buttons_source}, {"config", config_source},
		{"device", device_source}, {"log", log_source},         {NULL, NULL},
	};
	luaL_setfuncs(L, functions, 0);
	register_avatar_service(L);
	register_module_service(L);
	register_memory_service(L);
}
