/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "app_registry.h"
#include "app_runtime.h"
#include "network.h"
#include "platform.h"
#include "settings_state.h"
#include "settings_view.h"

#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(desk_hub_settings);

static struct settings_state state;

static bool sync_state(void)
{
	return settings_state_sync(&state, desk_hub_network_wifi_is_enabled(),
				   desk_hub_network_ap_is_enabled());
}

static int settings_on_entry(void)
{
	state = (struct settings_state){.selected = SETTINGS_WIFI,
					.mode_supported = desk_hub_platform_has_wifi_modes()};
	sync_state();
	int ret = settings_view_create();

	if (ret == 0) {
		settings_view_render(&state);
	}
	return ret;
}

static int execute(enum settings_command command)
{
	switch (command) {
	case SETTINGS_COMMAND_WIFI_ENABLE:
		return desk_hub_network_wifi_enable();
	case SETTINGS_COMMAND_WIFI_DISABLE:
		return desk_hub_network_wifi_disable();
	case SETTINGS_COMMAND_STA_ENABLE:
		return desk_hub_network_sta_enable();
	case SETTINGS_COMMAND_AP_ENABLE:
		return desk_hub_network_ap_enable();
	default:
		return 0;
	}
}

static int settings_run(void)
{
	while (true) {
		enum desk_hub_event event;
		bool received = app_runtime_next_event(&event) == 0;
		bool changed = sync_state();

		if (received && event == DESK_HUB_EVENT_BACK) {
			return 0;
		}
		if (received) {
			int ret = execute(settings_state_update(&state, event));

			if (ret != 0) {
				LOG_WRN("Radio toggle failed: %d", ret);
			}
			sync_state();
		}
		if (received || changed) {
			settings_view_render(&state);
		}
	}
}

DESK_HUB_APP_REGISTER(app_d_settings, "SETTINGS", settings_run, .on_entry = settings_on_entry);
