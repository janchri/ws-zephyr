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

int settings_next_auto_standby(int current_min)
{
	if (current_min < 5) {
		return 5;
	}
	if (current_min < 15) {
		return 15;
	}
	if (current_min < 30) {
		return 30;
	}
	if (current_min < 60) {
		return 60;
	}
	return 0;
}

enum settings_command settings_state_update(struct settings_state *state, enum desk_hub_event event)
{
	if (event == DESK_HUB_EVENT_SHORT_LEFT || event == DESK_HUB_EVENT_SHORT_RIGHT) {
		enum settings_item items[5];
		int count = 0;

		items[count++] = SETTINGS_WIFI;
		if (state->wifi_enabled && state->mode_supported) {
			items[count++] = SETTINGS_MODE;
		}
		items[count++] = SETTINGS_STANDBY;
		items[count++] = SETTINGS_AUTO_STANDBY;
		items[count++] = SETTINGS_VERSION;

		int index = 0;
		for (int i = 0; i < count; ++i) {
			if (items[i] == state->selected) {
				index = i;
				break;
			}
		}
		index = (index + (event == DESK_HUB_EVENT_SHORT_RIGHT ? 1 : count - 1)) % count;
		state->selected = items[index];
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
		if (state->selected == SETTINGS_STANDBY) {
			return SETTINGS_COMMAND_ENTER_STANDBY;
		}
		if (state->selected == SETTINGS_AUTO_STANDBY) {
			return SETTINGS_COMMAND_CYCLE_AUTO_STANDBY;
		}
	}
	return SETTINGS_COMMAND_NONE;
}
