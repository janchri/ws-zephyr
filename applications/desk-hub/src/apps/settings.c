/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "app_registry.h"
#include "app_runtime.h"
#include "battery.h"
#include "hub_config.h"
#include "network.h"
#include "platform.h"
#include "script.h"
#include "settings_state.h"
#include "settings_view.h"

#include <stdio.h>
#include <string.h>
#include <zephyr/logging/log.h>
#ifdef CONFIG_DESK_HUB_FIRMWARE_UPDATE
#include <zephyr/dfu/mcuboot.h>
#endif

LOG_MODULE_REGISTER(desk_hub_settings);

static struct settings_state state;

static bool sync_state(void)
{
	struct desk_hub_network_status net;
	desk_hub_network_status(&net);
	bool changed = settings_state_sync(&state, net.wifi_enabled, net.ap_mode);

	char next_status[sizeof(state.status_line)] = {0};
	if (!net.wifi_enabled) {
		snprintf(next_status, sizeof(next_status), "NETWORK OFF");
	} else if (net.ap_mode) {
		snprintf(next_status, sizeof(next_status), "AP %.15s | %.24s",
			 net.ip[0] ? net.ip : "starting...", net.ssid);
	} else if (net.connected && net.ip[0]) {
		if (net.ssid[0]) {
			snprintf(next_status, sizeof(next_status), "%.15s | %.28s", net.ip,
				 net.ssid);
		} else {
			snprintf(next_status, sizeof(next_status), "%.15s", net.ip);
		}
	} else {
		snprintf(next_status, sizeof(next_status), "STA CONNECTING...");
	}

	char next_info[sizeof(state.info_line)] = {0};
	bool fw_unconfirmed = false;
#ifdef CONFIG_DESK_HUB_FIRMWARE_UPDATE
	fw_unconfirmed = !boot_is_img_confirmed();
#endif
	if (fw_unconfirmed) {
		snprintf(next_info, sizeof(next_info), "TEST FW - CONFIRM IN WEB UI");
	} else {
		bool synced = false;
		desk_hub_network_clock_status(&synced, NULL);
		if (IS_ENABLED(CONFIG_MDNS_RESPONDER)) {
			snprintf(next_info, sizeof(next_info), "desk-hub.local | CLOCK %s",
				 synced ? "SYNCED" : "UNSYNCED");
		} else {
			snprintf(next_info, sizeof(next_info), "CLOCK %s",
				 synced ? "SYNCED" : "UNSYNCED");
		}
	}

	if (strcmp(state.status_line, next_status) != 0) {
		snprintf(state.status_line, sizeof(state.status_line), "%s", next_status);
		changed = true;
	}
	if (strcmp(state.info_line, next_info) != 0) {
		snprintf(state.info_line, sizeof(state.info_line), "%s", next_info);
		changed = true;
	}

	struct desk_hub_battery_status bat;
	desk_hub_battery_status(&bat);
	struct hub_config cfg;
	hub_config_get(&cfg);
	if (state.auto_standby_min != cfg.standby_idle_min) {
		state.auto_standby_min = cfg.standby_idle_min;
		changed = true;
	}
	const char *mode_tag = cfg.battery_mode ? " | SAVER" : "";
	char next_battery[sizeof(state.battery_line)] = {0};
	if (bat.available) {
		int volts = bat.voltage_mv / 1000;
		int centivolts = (bat.voltage_mv % 1000) / 10;
		if (bat.soc_pct >= 0) {
			snprintf(next_battery, sizeof(next_battery), "BATTERY %d.%02dV (%d%%)%s",
				 volts, centivolts, (int)bat.soc_pct, mode_tag);
		} else {
			snprintf(next_battery, sizeof(next_battery), "BATTERY %d.%02dV%s", volts,
				 centivolts, mode_tag);
		}
	} else {
		snprintf(next_battery, sizeof(next_battery), "BATTERY N/A%s", mode_tag);
	}
	if (strcmp(state.battery_line, next_battery) != 0) {
		snprintf(state.battery_line, sizeof(state.battery_line), "%s", next_battery);
		changed = true;
	}
	return changed;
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
	case SETTINGS_COMMAND_CYCLE_AUTO_STANDBY:
		return hub_config_set_standby_idle_min(
			settings_next_auto_standby(state.auto_standby_min));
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
			enum settings_command command = settings_state_update(&state, event);
			if (command == SETTINGS_COMMAND_ENTER_STANDBY) {
				script_request_launch(SCRIPT_LAUNCH_STANDBY);
				return 0;
			}
			int ret = execute(command);

			if (ret != 0) {
				LOG_WRN("Settings action failed: %d", ret);
			}
			sync_state();
		}
		if (received || changed) {
			settings_view_render(&state);
		}
	}
}

DESK_HUB_APP_REGISTER(app_d_settings, "SETTINGS", settings_run, .on_entry = settings_on_entry);
