/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "settings_state.h"

bool settings_state_sync(struct settings_state *state, bool wifi_enabled, bool ap_enabled)
{
	bool changed = state->wifi_enabled != wifi_enabled || state->ap_enabled != ap_enabled;

	state->wifi_enabled = wifi_enabled;
	state->ap_enabled = ap_enabled;
	if (!wifi_enabled && state->selected == SETTINGS_MODE) {
		state->selected = SETTINGS_WIFI;
		changed = true;
	}
	return changed;
}

enum settings_command settings_state_update(struct settings_state *state, enum desk_hub_event event)
{
	if (event == DESK_HUB_EVENT_SHORT_LEFT || event == DESK_HUB_EVENT_SHORT_RIGHT) {
		int count = state->wifi_enabled && state->mode_supported ? 3 : 2;
		int index = state->selected == SETTINGS_VERSION ? count - 1 : state->selected;

		index = (index + (event == DESK_HUB_EVENT_SHORT_RIGHT ? 1 : count - 1)) % count;
		state->selected = index == count - 1 ? SETTINGS_VERSION : (enum settings_item)index;
	} else if (event == DESK_HUB_EVENT_SELECT) {
		if (state->selected == SETTINGS_WIFI) {
			return state->wifi_enabled ? SETTINGS_COMMAND_WIFI_DISABLE
						   : SETTINGS_COMMAND_WIFI_ENABLE;
		}
		if (state->selected == SETTINGS_MODE && state->wifi_enabled &&
		    state->mode_supported) {
			return state->ap_enabled ? SETTINGS_COMMAND_STA_ENABLE
						 : SETTINGS_COMMAND_AP_ENABLE;
		}
	}
	return SETTINGS_COMMAND_NONE;
}
