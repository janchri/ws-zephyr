/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_CONFIG_H_
#define DESK_HUB_CONFIG_H_

#include <stdbool.h>
#include <stddef.h>

/** @brief Shared Desk Hub profile persisted in /data/hub.cfg and exposed to Lua via hub.config().
 */
struct hub_config {
	char city[32];
	char lat[16];
	char lon[16];
	char stop_id[32];
	char stop_name[24];
	int team_id;
	char tz[12];
	char cards[192];
	int focus_min;
	int break_min;
	int hydrate_min;
	int auto_rotate;
	bool auto_home;
	bool battery_mode;
	char ai_provider[16];
	char ai_url[160];
	char ai_model[64];
	char ai_key[160];
	char ntp_server[64];
	char standby_app[32];
	int standby_idle_min;
	int standby_update_sec;
	bool standby_wifi_off;
	bool standby_avatar;
	bool standby_clock;
	bool standby_battery;
	char active_avatar[32];
	bool calm_mode;
};

/** @brief Return true when an AI provider is enabled and has enough settings to call. */
bool hub_config_ai_ready(const struct hub_config *c);

/** @brief Load persisted Desk Hub profile from /data/hub.cfg, falling back to defaults. */
int hub_config_init(void);

/**
 * @brief Copy a thread-safe snapshot of the active Desk Hub profile.
 * @param out Destination structure receiving current settings.
 */
void hub_config_get(struct hub_config *out);

/** @brief Return whether Battery Saver mode is currently enabled. */
bool hub_config_battery_mode(void);

/** @brief Return the inactivity auto-standby timeout in minutes (0 when disabled). */
int hub_config_standby_idle_min(void);

/**
 * @brief Update and persist the inactivity auto-standby timeout.
 * @param minutes Timeout in minutes (0 to disable, clamped to 0..240).
 * @return Zero on success or negative errno when persistence fails.
 */
int hub_config_set_standby_idle_min(int minutes);

/** @brief Copy the persisted active avatar ID (empty string if unset). */
void hub_config_get_avatar(char *out, size_t capacity);
/** @brief Update and persist the active avatar ID in /data/hub.cfg. */
int hub_config_set_avatar(const char *name);
/** @brief Return whether companion calm mode is enabled. */
bool hub_config_get_calm(void);
/** @brief Update and persist companion calm mode in /data/hub.cfg. */
int hub_config_set_calm(bool calm);

/**
 * @brief Update one or more profile fields from URL-encoded form data and persist to LittleFS.
 * @param form NUL-terminated application/x-www-form-urlencoded payload.
 * @return Zero on success or negative errno.
 */
int hub_config_update_form(const char *form);

/**
 * @brief Serialize the active profile as a JSON object.
 * @param out Output buffer receiving NUL-terminated JSON.
 * @param capacity Size of out in bytes.
 * @return Zero on success or -ENOSPC if the buffer is too small.
 */
int hub_config_to_json(char *out, size_t capacity);

#endif /* DESK_HUB_CONFIG_H_ */
