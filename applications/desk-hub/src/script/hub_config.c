/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "hub_config.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zephyr/fs/fs.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/util.h>

#define HUB_CONFIG_PATH "/data/hub.cfg"
#define HUB_CONFIG_TMP  "/data/hub.tmp"

static K_MUTEX_DEFINE(cfg_lock);
static struct hub_config current_cfg;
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
	snprintf(c->ai_provider, sizeof(c->ai_provider), "off");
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

static int hex_val(char c)
{
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'a' && c <= 'f') {
		return c - 'a' + 10;
	}
	if (c >= 'A' && c <= 'F') {
		return c - 'A' + 10;
	}
	return -1;
}

static void url_decode(char *dst, size_t cap, const char *src, size_t len)
{
	size_t out = 0;
	for (size_t i = 0; i < len && out + 1 < cap; ++i) {
		if (src[i] == '+') {
			dst[out++] = ' ';
		} else if (src[i] == '%' && i + 2 < len) {
			int hi = hex_val(src[i + 1]);
			int lo = hex_val(src[i + 2]);
			if (hi >= 0 && lo >= 0) {
				dst[out++] = (char)((hi << 4) | lo);
				i += 2;
			}
		} else {
			dst[out++] = src[i];
		}
	}
	dst[out] = '\0';
}

static void apply_kv(struct hub_config *c, const char *key, const char *val)
{
	if (!strcmp(key, "city") && val[0]) {
		copy_clean(c->city, sizeof(c->city), val);
	} else if (!strcmp(key, "lat") && val[0]) {
		copy_clean(c->lat, sizeof(c->lat), val);
	} else if (!strcmp(key, "lon") && val[0]) {
		copy_clean(c->lon, sizeof(c->lon), val);
	} else if (!strcmp(key, "stop_id") && val[0]) {
		copy_clean(c->stop_id, sizeof(c->stop_id), val);
	} else if (!strcmp(key, "stop_name") && val[0]) {
		copy_clean(c->stop_name, sizeof(c->stop_name), val);
	} else if (!strcmp(key, "team_id")) {
		int v = atoi(val);
		if (v >= 1 && v <= 99999) {
			c->team_id = v;
		}
	} else if (!strcmp(key, "tz") && val[0]) {
		copy_clean(c->tz, sizeof(c->tz), val);
	} else if (!strcmp(key, "cards") && val[0]) {
		copy_clean(c->cards, sizeof(c->cards), val);
	} else if (!strcmp(key, "focus_min")) {
		c->focus_min = CLAMP(atoi(val), 1, 90);
	} else if (!strcmp(key, "break_min")) {
		c->break_min = CLAMP(atoi(val), 1, 30);
	} else if (!strcmp(key, "hydrate_min")) {
		c->hydrate_min = CLAMP(atoi(val), 5, 180);
	} else if (!strcmp(key, "auto_rotate")) {
		int v = atoi(val);
		c->auto_rotate = v <= 0 ? 0 : CLAMP(v, 30, 300);
	} else if (!strcmp(key, "auto_home")) {
		c->auto_home = !strcmp(val, "1") || !strcmp(val, "true");
	} else if (!strcmp(key, "ai_provider") && val[0]) {
		copy_clean(c->ai_provider, sizeof(c->ai_provider), val);
	} else if (!strcmp(key, "ai_url")) {
		copy_clean(c->ai_url, sizeof(c->ai_url), val);
	} else if (!strcmp(key, "ai_model")) {
		copy_clean(c->ai_model, sizeof(c->ai_model), val);
	} else if (!strcmp(key, "ai_key") && val[0]) {
		copy_clean(c->ai_key, sizeof(c->ai_key), val);
	} else if (!strcmp(key, "ai_clear_key") && (!strcmp(val, "1") || !strcmp(val, "true"))) {
		c->ai_key[0] = '\0';
	}
}

static int save_locked(const struct hub_config *c)
{
	char buf[1024];
	int len = snprintf(buf, sizeof(buf),
			   "city=%s\nlat=%s\nlon=%s\nstop_id=%s\nstop_name=%s\nteam_id=%d\n"
			   "tz=%s\ncards=%s\nfocus_min=%d\nbreak_min=%d\nhydrate_min=%d\n"
			   "auto_rotate=%d\nauto_home=%d\nai_provider=%s\nai_url=%s\n"
			   "ai_model=%s\nai_key=%s\n",
			   c->city, c->lat, c->lon, c->stop_id, c->stop_name, c->team_id, c->tz,
			   c->cards, c->focus_min, c->break_min, c->hydrate_min, c->auto_rotate,
			   c->auto_home ? 1 : 0, c->ai_provider, c->ai_url, c->ai_model, c->ai_key);
	if (len <= 0 || (size_t)len >= sizeof(buf)) {
		return -ENOSPC;
	}
	struct fs_file_t f;
	fs_file_t_init(&f);
	int ret = fs_open(&f, HUB_CONFIG_TMP, FS_O_CREATE | FS_O_WRITE | FS_O_TRUNC);
	if (ret) {
		return ret;
	}
	if (fs_write(&f, buf, (size_t)len) != len) {
		ret = -EIO;
	}
	if (!ret) {
		ret = fs_sync(&f);
	}
	int cret = fs_close(&f);
	if (!ret) {
		ret = cret;
	}
	if (!ret) {
		ret = fs_rename(HUB_CONFIG_TMP, HUB_CONFIG_PATH);
	}
	return ret;
}

int hub_config_init(void)
{
	k_mutex_lock(&cfg_lock, K_FOREVER);
	set_defaults(&current_cfg);
	struct fs_file_t f;
	fs_file_t_init(&f);
	if (fs_open(&f, HUB_CONFIG_PATH, FS_O_READ) == 0) {
		char buf[1024] = {0};
		ssize_t n = fs_read(&f, buf, sizeof(buf) - 1);
		(void)fs_close(&f);
		if (n > 0) {
			char *line = buf;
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
	struct hub_config next = current_cfg;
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
			url_decode(val, sizeof(val), eq + 1, seg - (size_t)(eq - p) - 1);
			apply_kv(&next, key, val);
		}
		p = amp ? amp + 1 : NULL;
	}
	int ret = save_locked(&next);
	if (!ret) {
		current_cfg = next;
	}
	k_mutex_unlock(&cfg_lock);
	return ret;
}

int hub_config_to_json(char *out, size_t capacity)
{
	struct hub_config c;
	hub_config_get(&c);
	int n = snprintf(out, capacity,
			 "{\"city\":\"%s\",\"lat\":\"%s\",\"lon\":\"%s\",\"stop_id\":\"%s\","
			 "\"stop_name\":\"%s\",\"team_id\":%d,\"tz\":\"%s\",\"cards\":\"%s\","
			 "\"focus_min\":%d,\"break_min\":%d,\"hydrate_min\":%d,"
			 "\"auto_rotate\":%d,\"auto_home\":%s,\"ai_provider\":\"%s\","
			 "\"ai_url\":\"%s\",\"ai_model\":\"%s\",\"ai_has_key\":%s,"
			 "\"ai_enabled\":%s}",
			 c.city, c.lat, c.lon, c.stop_id, c.stop_name, c.team_id, c.tz, c.cards,
			 c.focus_min, c.break_min, c.hydrate_min, c.auto_rotate,
			 c.auto_home ? "true" : "false", c.ai_provider, c.ai_url, c.ai_model,
			 c.ai_key[0] ? "true" : "false",
			 hub_config_ai_ready(&c) ? "true" : "false");
	return (n < 0 || (size_t)n >= capacity) ? -ENOSPC : 0;
}
