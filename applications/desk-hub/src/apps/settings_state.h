/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_SETTINGS_STATE_H_
#define DESK_HUB_SETTINGS_STATE_H_

#include <stdbool.h>
#include "event.h"

enum settings_item {
	SETTINGS_WIFI,
	SETTINGS_MODE,
	SETTINGS_VERSION,
};

/** @brief App state, independent of widgets and network service calls. */
struct settings_state {
	enum settings_item selected;
	bool wifi_enabled;
	bool ap_enabled;
	bool mode_supported;
	char status_line[48];
	char info_line[48];
	char battery_line[48];
};

enum settings_command {
	SETTINGS_COMMAND_NONE,
	SETTINGS_COMMAND_WIFI_ENABLE,
	SETTINGS_COMMAND_WIFI_DISABLE,
	SETTINGS_COMMAND_STA_ENABLE,
	SETTINGS_COMMAND_AP_ENABLE,
};

/** @brief Apply a service snapshot, repair selection, and report visible changes. */
bool settings_state_sync(struct settings_state *state, bool wifi_enabled, bool ap_enabled);
/** @brief Update navigation and return the service command requested by an event. */
enum settings_command settings_state_update(struct settings_state *state,
					    enum desk_hub_event event);

#endif
