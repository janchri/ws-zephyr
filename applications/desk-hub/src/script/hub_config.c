/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "hub_config.h"
#include "network.h"
#include "store.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/fs/fs.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#define HUB_CONFIG_PATH "/data/hub.cfg"

static K_MUTEX_DEFINE(cfg_lock);
static struct hub_config current_cfg;
static struct hub_config scratch_cfg;
static char io_buf[1536];
static bool initialized;

static void set_defaults(struct hub_config *c)
{
	memset(c, 0, sizeof(*c));
	snprintf(c->city, sizeof(c->city), "Munich");
	snprintf(c->lat, sizeof(c->lat), "48.137");
	snprintf(c->lon, sizeof(c->lon), "11.575");
	snprintf(c->stop_id, sizeof(c->stop_id), "de:09162:8");
	snprintf(c->stop_name, sizeof(c->stop_name), "DONNERSBERGERBR.");
	c->team_id = 87;
	snprintf(c->tz, sizeof(c->tz), "CET");
	snprintf(c->cards, sizeof(c->cards), "desk,transit,bundesliga,pomodoro,hydration");
	c->focus_min = 25;
	c->break_min = 5;
	c->hydrate_min = 45;
	c->auto_rotate = 30;
	c->auto_home = true;
	c->battery_mode = false;
	snprintf(c->ai_provider, sizeof(c->ai_provider), "off");
	snprintf(c->standby_app, sizeof(c->standby_app), "standby");
	c->standby_idle_min = 0;
	c->standby_update_sec = 60;
	c->standby_wifi_off = true;
	c->standby_avatar = true;
	c->standby_clock = true;
	c->standby_battery = true;
}

bool hub_config_ai_ready(const struct hub_config *c)
{
	if (!c || !c->ai_provider[0] || !strcmp(c->ai_provider, "off") || !c->ai_url[0]) {
		return false;
	}
	if (!strcmp(c->ai_provider, "lmstudio") || !strcmp(c->ai_provider, "custom")) {
		return true;
	}
	return c->ai_key[0] != '\0';
}

static void copy_clean(char *dst, size_t cap, const char *src)
{
	size_t n = 0;
	for (; *src && n + 1 < cap; ++src) {
		unsigned char ch = (unsigned char)*src;
		if (ch >= 32 && ch < 127 && ch != '"' && ch != '\\' && ch != '\r' && ch != '\n') {
			dst[n++] = (char)ch;
		}
	}
	dst[n] = '\0';
}

static bool copy_module_id(char *dst, size_t cap, const char *src)
{
	if (!src || !src[0]) {
		return false;
	}
	size_t len = strlen(src);
	if (len > 4 && !strcmp(src + len - 4, ".lua")) {
		len -= 4;
	}
	if (len == 0 || len >= cap) {
		return false;
	}
	char tmp[64];
	if (len >= sizeof(tmp)) {
		return false;
	}
	memcpy(tmp, src, len);
	tmp[len] = '\0';
	if (!script_valid_id(tmp, cap)) {
		return false;
	}
	memcpy(dst, tmp, len + 1);
	return true;
}

static bool parse_bool(const char *val)
{
	return !strcmp(val, "1") || !strcmp(val, "true");
}

#define HUB_CFG_STR_NONEMPTY(X)                                                                    \
	X(city)                                                                                    \
	X(lat)                                                                                     \
	X(lon)                                                                                     \
	X(stop_id)                                                                                 \
	X(stop_name)                                                                               \
	X(tz)                                                                                      \
	X(cards)                                                                                   \
	X(ai_provider)

#define HUB_CFG_STR_ALLOW_EMPTY(X)                                                                 \
	X(ai_url)                                                                                  \
	X(ai_model)                                                                                \
	X(ntp_server)

#define HUB_CFG_BOOL_FIELDS(X)                                                                     \
	X(auto_home)                                                                               \
	X(battery_mode)                                                                            \
	X(standby_wifi_off)                                                                        \
	X(standby_avatar)                                                                          \
	X(standby_clock)                                                                           \
	X(standby_battery)                                                                         \
	X(calm_mode)

static void apply_kv(struct hub_config *c, const char *key, const char *val)
{
#define APPLY_STR_NE(f)                                                                            \
	if (!strcmp(key, #f) && val[0]) {                                                          \
		copy_clean(c->f, sizeof(c->f), val);                                               \
		return;                                                                            \
	}
	HUB_CFG_STR_NONEMPTY(APPLY_STR_NE)
#undef APPLY_STR_NE
#define APPLY_STR_AE(f)                                                                            \
	if (!strcmp(key, #f)) {                                                                    \
		copy_clean(c->f, sizeof(c->f), val);                                               \
		return;                                                                            \
	}
	HUB_CFG_STR_ALLOW_EMPTY(APPLY_STR_AE)
#undef APPLY_STR_AE
#define APPLY_BOOL(f)                                                                              \
	if (!strcmp(key, #f)) {                                                                    \
		c->f = parse_bool(val);                                                            \
		return;                                                                            \
	}
	HUB_CFG_BOOL_FIELDS(APPLY_BOOL)
#undef APPLY_BOOL

	if (!strcmp(key, "team_id")) {
		int v = atoi(val);
		if (v >= 1 && v <= 99999) {
			c->team_id = v;
		}
	} else if (!strcmp(key, "focus_min")) {
		c->focus_min = CLAMP(atoi(val), 1, 90);
	} else if (!strcmp(key, "break_min")) {
		c->break_min = CLAMP(atoi(val), 1, 30);
	} else if (!strcmp(key, "hydrate_min")) {
		c->hydrate_min = CLAMP(atoi(val), 5, 180);
	} else if (!strcmp(key, "auto_rotate")) {
		int v = atoi(val);
		c->auto_rotate = v <= 0 ? 0 : CLAMP(v, 30, 300);
	} else if (!strcmp(key, "ai_key") && val[0]) {
		copy_clean(c->ai_key, sizeof(c->ai_key), val);
	} else if (!strcmp(key, "ai_clear_key") && parse_bool(val)) {
		c->ai_key[0] = '\0';
	} else if (!strcmp(key, "standby_app") && val[0]) {
		char mod[sizeof(c->standby_app)];
		if (copy_module_id(mod, sizeof(mod), val)) {
			memcpy(c->standby_app, mod, sizeof(c->standby_app));
		}
	} else if (!strcmp(key, "standby_idle_min")) {
		int v = atoi(val);
		c->standby_idle_min = v <= 0 ? 0 : CLAMP(v, 1, 240);
	} else if (!strcmp(key, "standby_update_sec")) {
		int v = atoi(val);
		c->standby_update_sec = v <= 0 ? 0 : CLAMP(v, 10, 3600);
	} else if (!strcmp(key, "active_avatar")) {
		if (!val[0]) {
			c->active_avatar[0] = '\0';
		} else if (script_valid_id(val, sizeof(c->active_avatar))) {
			snprintf(c->active_avatar, sizeof(c->active_avatar), "%s", val);
		}
	}
}

static int save_locked(const struct hub_config *c)
{
	int len = snprintf(io_buf, sizeof(io_buf),
			   "city=%s\nlat=%s\nlon=%s\nstop_id=%s\nstop_name=%s\nteam_id=%d\n"
			   "tz=%s\ncards=%s\nfocus_min=%d\nbreak_min=%d\nhydrate_min=%d\n"
			   "auto_rotate=%d\nauto_home=%d\nbattery_mode=%d\nai_provider=%s\n"
			   "ai_url=%s\nai_model=%s\nai_key=%s\nntp_server=%s\n"
			   "standby_app=%s\nstandby_idle_min=%d\nstandby_update_sec=%d\n"
			   "standby_wifi_off=%d\nstandby_avatar=%d\nstandby_clock=%d\n"
			   "standby_battery=%d\nactive_avatar=%s\ncalm_mode=%d\n",
			   c->city, c->lat, c->lon, c->stop_id, c->stop_name, c->team_id, c->tz,
			   c->cards, c->focus_min, c->break_min, c->hydrate_min, c->auto_rotate,
			   c->auto_home ? 1 : 0, c->battery_mode ? 1 : 0, c->ai_provider, c->ai_url,
			   c->ai_model, c->ai_key, c->ntp_server, c->standby_app,
			   c->standby_idle_min, c->standby_update_sec, c->standby_wifi_off ? 1 : 0,
			   c->standby_avatar ? 1 : 0, c->standby_clock ? 1 : 0,
			   c->standby_battery ? 1 : 0, c->active_avatar, c->calm_mode ? 1 : 0);
	if (len <= 0 || (size_t)len >= sizeof(io_buf)) {
		return -ENOSPC;
	}
	return script_store_write_file_atomic(HUB_CONFIG_PATH, io_buf, (size_t)len);
}

int hub_config_init(void)
{
	k_mutex_lock(&cfg_lock, K_FOREVER);
	set_defaults(&current_cfg);
	struct fs_file_t f;
	fs_file_t_init(&f);
	if (fs_open(&f, HUB_CONFIG_PATH, FS_O_READ) == 0) {
		ssize_t n = fs_read(&f, io_buf, sizeof(io_buf) - 1);
		(void)fs_close(&f);
		if (n > 0) {
			io_buf[n] = '\0';
			char *line = io_buf;
			while (line && *line) {
				char *nl = strchr(line, '\n');
				if (nl) {
					*nl = '\0';
				}
				char *eq = strchr(line, '=');
				if (eq) {
					*eq = '\0';
					apply_kv(&current_cfg, line, eq + 1);
				}
				line = nl ? nl + 1 : NULL;
			}
		}
	}
	initialized = true;
	k_mutex_unlock(&cfg_lock);
	return 0;
}

void hub_config_get(struct hub_config *out)
{
	k_mutex_lock(&cfg_lock, K_FOREVER);
	if (!initialized) {
		set_defaults(&current_cfg);
		initialized = true;
	}
	*out = current_cfg;
	k_mutex_unlock(&cfg_lock);
}

bool hub_config_battery_mode(void)
{
	k_mutex_lock(&cfg_lock, K_FOREVER);
	if (!initialized) {
		set_defaults(&current_cfg);
		initialized = true;
	}
	bool mode = current_cfg.battery_mode;
	k_mutex_unlock(&cfg_lock);
	return mode;
}

int hub_config_standby_idle_min(void)
{
	k_mutex_lock(&cfg_lock, K_FOREVER);
	if (!initialized) {
		set_defaults(&current_cfg);
		initialized = true;
	}
	int idle_min = current_cfg.standby_idle_min;
	k_mutex_unlock(&cfg_lock);
	return idle_min;
}

int hub_config_set_standby_idle_min(int minutes)
{
	int clamped = minutes <= 0 ? 0 : CLAMP(minutes, 1, 240);
	k_mutex_lock(&cfg_lock, K_FOREVER);
	if (!initialized) {
		set_defaults(&current_cfg);
		initialized = true;
	}
	if (current_cfg.standby_idle_min == clamped) {
		k_mutex_unlock(&cfg_lock);
		return 0;
	}
	scratch_cfg = current_cfg;
	scratch_cfg.standby_idle_min = clamped;
	int ret = script_store_available() ? save_locked(&scratch_cfg) : 0;
	if (!ret) {
		current_cfg = scratch_cfg;
	}
	k_mutex_unlock(&cfg_lock);
	return ret;
}

void hub_config_get_avatar(char *out, size_t capacity)
{
	if (!out || !capacity) {
		return;
	}
	k_mutex_lock(&cfg_lock, K_FOREVER);
	if (!initialized) {
		set_defaults(&current_cfg);
		initialized = true;
	}
	snprintf(out, capacity, "%s", current_cfg.active_avatar);
	k_mutex_unlock(&cfg_lock);
}

int hub_config_set_avatar(const char *name)
{
	if (!name) {
		return -EINVAL;
	}
	if (name[0] && !script_valid_id(name, sizeof(current_cfg.active_avatar))) {
		return -EINVAL;
	}
	k_mutex_lock(&cfg_lock, K_FOREVER);
	if (!initialized) {
		set_defaults(&current_cfg);
		initialized = true;
	}
	if (!strcmp(current_cfg.active_avatar, name)) {
		k_mutex_unlock(&cfg_lock);
		return 0;
	}
	scratch_cfg = current_cfg;
	snprintf(scratch_cfg.active_avatar, sizeof(scratch_cfg.active_avatar), "%s", name);
	int ret = script_store_available() ? save_locked(&scratch_cfg) : 0;
	if (!ret) {
		current_cfg = scratch_cfg;
	}
	k_mutex_unlock(&cfg_lock);
	return ret;
}

bool hub_config_get_calm(void)
{
	k_mutex_lock(&cfg_lock, K_FOREVER);
	if (!initialized) {
		set_defaults(&current_cfg);
		initialized = true;
	}
	bool calm = current_cfg.calm_mode;
	k_mutex_unlock(&cfg_lock);
	return calm;
}

int hub_config_set_calm(bool calm)
{
	k_mutex_lock(&cfg_lock, K_FOREVER);
	if (!initialized) {
		set_defaults(&current_cfg);
		initialized = true;
	}
	if (current_cfg.calm_mode == calm) {
		k_mutex_unlock(&cfg_lock);
		return 0;
	}
	scratch_cfg = current_cfg;
	scratch_cfg.calm_mode = calm;
	int ret = script_store_available() ? save_locked(&scratch_cfg) : 0;
	if (!ret) {
		current_cfg = scratch_cfg;
	}
	k_mutex_unlock(&cfg_lock);
	return ret;
}

int hub_config_update_form(const char *form)
{
	if (!form) {
		return -EINVAL;
	}
	k_mutex_lock(&cfg_lock, K_FOREVER);
	if (!initialized) {
		set_defaults(&current_cfg);
		initialized = true;
	}
	scratch_cfg = current_cfg;
	const char *p = form;
	while (p && *p) {
		const char *amp = strchr(p, '&');
		size_t seg = amp ? (size_t)(amp - p) : strlen(p);
		const char *eq = memchr(p, '=', seg);
		if (eq && eq > p) {
			char key[24], val[192];
			size_t klen = MIN((size_t)(eq - p), sizeof(key) - 1);
			memcpy(key, p, klen);
			key[klen] = '\0';
			(void)script_url_decode(val, sizeof(val), eq + 1,
						seg - (size_t)(eq - p) - 1, false);
			apply_kv(&scratch_cfg, key, val);
		}
		p = amp ? amp + 1 : NULL;
	}
	if (memcmp(&scratch_cfg, &current_cfg, sizeof(scratch_cfg)) == 0) {
		k_mutex_unlock(&cfg_lock);
		return 0;
	}
	bool power_changed = scratch_cfg.battery_mode != current_cfg.battery_mode;
	bool new_battery_mode = scratch_cfg.battery_mode;
	int ret = save_locked(&scratch_cfg);
	if (!ret) {
		current_cfg = scratch_cfg;
	}
	k_mutex_unlock(&cfg_lock);
	if (!ret && power_changed) {
		desk_hub_network_apply_power_mode(new_battery_mode);
	}
	return ret;
}

int hub_config_to_json(char *out, size_t capacity)
{
	k_mutex_lock(&cfg_lock, K_FOREVER);
	if (!initialized) {
		set_defaults(&current_cfg);
		initialized = true;
	}
	const struct hub_config *c = &current_cfg;
	int n = snprintf(out, capacity,
			 "{\"city\":\"%s\",\"lat\":\"%s\",\"lon\":\"%s\",\"stop_id\":\"%s\","
			 "\"stop_name\":\"%s\",\"team_id\":%d,\"tz\":\"%s\",\"cards\":\"%s\","
			 "\"focus_min\":%d,\"break_min\":%d,\"hydrate_min\":%d,"
			 "\"auto_rotate\":%d,\"auto_home\":%s,\"battery_mode\":%s,"
			 "\"ai_provider\":\"%s\",\"ai_url\":\"%s\",\"ai_model\":\"%s\","
			 "\"ai_has_key\":%s,\"ai_enabled\":%s,\"ntp_server\":\"%s\","
			 "\"standby_app\":\"%s\",\"standby_idle_min\":%d,"
			 "\"standby_update_sec\":%d,\"standby_wifi_off\":%s,"
			 "\"standby_avatar\":%s,\"standby_clock\":%s,\"standby_battery\":%s}",
			 c->city, c->lat, c->lon, c->stop_id, c->stop_name, c->team_id, c->tz,
			 c->cards, c->focus_min, c->break_min, c->hydrate_min, c->auto_rotate,
			 c->auto_home ? "true" : "false", c->battery_mode ? "true" : "false",
			 c->ai_provider, c->ai_url, c->ai_model, c->ai_key[0] ? "true" : "false",
			 hub_config_ai_ready(c) ? "true" : "false", c->ntp_server, c->standby_app,
			 c->standby_idle_min, c->standby_update_sec,
			 c->standby_wifi_off ? "true" : "false",
			 c->standby_avatar ? "true" : "false", c->standby_clock ? "true" : "false",
			 c->standby_battery ? "true" : "false");
	k_mutex_unlock(&cfg_lock);
	return (n < 0 || (size_t)n >= capacity) ? -ENOSPC : 0;
}
