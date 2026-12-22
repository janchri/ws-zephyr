/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_SETTINGS_STATE_H_
#define DESK_HUB_SETTINGS_STATE_H_

#include <stdbool.h>
#include "event.h"

/** @brief Selectable rows in the device Settings menu. */
enum settings_item {
	SETTINGS_WIFI,
	SETTINGS_MODE,
	SETTINGS_STANDBY,
	SETTINGS_AUTO_STANDBY,
	SETTINGS_VERSION,
};

/** @brief App state, independent of widgets and network service calls. */
struct settings_state {
	enum settings_item selected;
	bool wifi_enabled;
	bool ap_enabled;
	bool mode_supported;
	int auto_standby_min;
	char status_line[48];
	char info_line[48];
	char battery_line[48];
};

/** @brief Service action requested by a Settings user event. */
enum settings_command {
	SETTINGS_COMMAND_NONE,
	SETTINGS_COMMAND_WIFI_ENABLE,
	SETTINGS_COMMAND_WIFI_DISABLE,
	SETTINGS_COMMAND_STA_ENABLE,
	SETTINGS_COMMAND_AP_ENABLE,
	SETTINGS_COMMAND_ENTER_STANDBY,
	SETTINGS_COMMAND_CYCLE_AUTO_STANDBY,
};

/** @brief Apply a service snapshot, repair selection, and report visible changes. */
bool settings_state_sync(struct settings_state *state, bool wifi_enabled, bool ap_enabled);
/** @brief Update navigation and return the service command requested by an event. */
enum settings_command settings_state_update(struct settings_state *state,
					    enum desk_hub_event event);
/** @brief Return the next auto-standby timeout in the cycle (0 -> 5 -> 15 -> 30 -> 60 -> 0). */
int settings_next_auto_standby(int current_min);

#endif
