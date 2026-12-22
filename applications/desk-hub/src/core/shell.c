/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define _POSIX_C_SOURCE 200809L
#include "event.h"
#include "battery.h"
#include "hub_config.h"
#include "network.h"
#include "platform.h"
#include "script.h"
#include "store.h"

#include <errno.h>
#include <string.h>
#include <time.h>

#include <zephyr/app_version.h>
#include <zephyr/devicetree.h>
#include <zephyr/fs/fs.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>
#include <zephyr/sys/clock.h>

#define BUTTONS_NODE     DT_NODELABEL(desk_hub_buttons)
#define BUTTON_HOLD_MS   DT_PROP(BUTTONS_NODE, long_delay_ms)
#define BUTTON_SETTLE_MS 10

static void press_both(void)
{
	desk_hub_button_state(DESK_HUB_BUTTON_LEFT, true);
	desk_hub_button_state(DESK_HUB_BUTTON_RIGHT, true);
}

static void release_both(void)
{
	desk_hub_button_state(DESK_HUB_BUTTON_LEFT, false);
	desk_hub_button_state(DESK_HUB_BUTTON_RIGHT, false);
}

static int cmd_nav(const struct shell *shell, size_t argc, char **argv)
{
	ARG_UNUSED(argc);

	if (!strcmp(argv[1], "left") || !strcmp(argv[1], "right")) {
		enum desk_hub_button button =
			!strcmp(argv[1], "left") ? DESK_HUB_BUTTON_LEFT : DESK_HUB_BUTTON_RIGHT;

		desk_hub_button_state(button, true);
		k_sleep(K_MSEC(BUTTON_SETTLE_MS));
		desk_hub_button_state(button, false);
	} else if (!strcmp(argv[1], "select")) {
		press_both();
		k_sleep(K_MSEC(BUTTON_SETTLE_MS));
		release_both();
	} else if (!strcmp(argv[1], "back")) {
		press_both();
		k_sleep(K_MSEC(BUTTON_HOLD_MS + BUTTON_SETTLE_MS));
		release_both();
	} else {
		shell_error(shell, "Use left, right, select, or back");
		return -EINVAL;
	}

	return 0;
}

static void print_clock_line(const struct shell *shell)
{
	struct timespec now;
	struct tm utc;
	bool synced = false;
	int64_t age_sec = -1;
	desk_hub_network_clock_status(&synced, &age_sec);
	if (sys_clock_gettime(SYS_CLOCK_REALTIME, &now) == 0 && gmtime_r(&now.tv_sec, &utc)) {
		shell_print(shell, "clock: %04d-%02d-%02dT%02d:%02d:%02dZ synced=%s age=%llds",
			    utc.tm_year + 1900, utc.tm_mon + 1, utc.tm_mday, utc.tm_hour,
			    utc.tm_min, utc.tm_sec, synced ? "yes" : "no", (long long)age_sec);
	} else {
		shell_print(shell, "clock: unavailable synced=%s", synced ? "yes" : "no");
	}
}

static int cmd_clock(const struct shell *shell, size_t argc, char **argv)
{
	if (argc == 2) {
		if (strcmp(argv[1], "sync") != 0) {
			shell_error(shell, "Usage: hub clock [sync]");
			return -EINVAL;
		}
		int ret = desk_hub_network_sync_clock(true);
		if (ret != 0) {
			shell_error(shell, "Clock sync failed: %d", ret);
			return ret;
		}
	}
	print_clock_line(shell);
	struct desk_hub_battery_status bat;
	desk_hub_battery_status(&bat);
	if (bat.available) {
		shell_print(shell, "battery: %d.%02dV (%d%%)", (int)(bat.voltage_mv / 1000),
			    (int)((bat.voltage_mv % 1000) / 10), (int)bat.soc_pct);
	} else {
		shell_print(shell, "battery: unavailable");
	}
	shell_print(shell, "power: %s", hub_config_battery_mode() ? "saver" : "normal");
	return 0;
}

static int cmd_status(const struct shell *shell, size_t argc, char **argv)
{
	ARG_UNUSED(argc);
	ARG_UNUSED(argv);
	struct desk_hub_network_status net;
	desk_hub_network_status(&net);
	shell_print(shell, "version: %s uptime=%llds cpu=%uMHz", APP_VERSION_STRING,
		    (long long)(k_uptime_get() / 1000),
		    (unsigned)(sys_clock_hw_cycles_per_sec() / 1000000U));
	shell_print(shell, "network: wifi=%s mode=%s connected=%s ssid=%s ip=%s rssi=%d",
		    net.wifi_enabled ? "on" : "off", net.ap_mode ? "ap" : "sta",
		    net.connected ? "yes" : "no", net.ssid[0] ? net.ssid : "-",
		    net.ip[0] ? net.ip : "-", (int)net.rssi);
	print_clock_line(shell);
	struct desk_hub_battery_status bat;
	desk_hub_battery_status(&bat);
	if (bat.available) {
		shell_print(shell, "battery: %d.%02dV (%d%%)", (int)(bat.voltage_mv / 1000),
			    (int)((bat.voltage_mv % 1000) / 10), (int)bat.soc_pct);
	} else {
		shell_print(shell, "battery: unavailable");
	}
	shell_print(shell, "power: %s", hub_config_battery_mode() ? "saver" : "normal");
	if (script_store_available()) {
		struct fs_statvfs stat;
		if (fs_statvfs("/data", &stat) == 0) {
			uint64_t total_kb = ((uint64_t)stat.f_blocks * stat.f_frsize) / 1024U;
			uint64_t free_kb = ((uint64_t)stat.f_bfree * stat.f_frsize) / 1024U;
			shell_print(shell, "storage: /data free=%llu KiB total=%llu KiB",
				    (unsigned long long)free_kb, (unsigned long long)total_kb);
		}
	} else {
		shell_print(shell, "storage: unavailable");
	}
	return 0;
}

static int cmd_power(const struct shell *shell, size_t argc, char **argv)
{
	if (argc == 2) {
		const char *form = NULL;
		if (!strcmp(argv[1], "saver") || !strcmp(argv[1], "on")) {
			form = "battery_mode=1";
		} else if (!strcmp(argv[1], "normal") || !strcmp(argv[1], "off")) {
			form = "battery_mode=0";
		} else {
			shell_error(shell, "Usage: hub power [normal|saver]");
			return -EINVAL;
		}
		int ret = hub_config_update_form(form);
		if (ret != 0) {
			shell_error(shell, "Could not update power mode: %d", ret);
			return ret;
		}
	}
	shell_print(shell, "power: %s", hub_config_battery_mode() ? "saver" : "normal");
	return 0;
}

static int cmd_sleep(const struct shell *shell, size_t argc, char **argv)
{
	if (argc == 2 && !strcmp(argv[1], "deep")) {
		shell_print(shell, "Entering deep sleep standby (press any button to wake)...");
		k_msleep(50);
		int ret = desk_hub_platform_enter_standby();
		if (ret != 0) {
			shell_error(shell, "Deep sleep standby not supported: %d", ret);
		}
		return ret;
	}
	if (argc > 1) {
		shell_error(shell, "Usage: hub sleep [deep]");
		return -EINVAL;
	}
	script_request_launch(SCRIPT_LAUNCH_STANDBY);
	shell_print(shell, "Standby app launch requested");
	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(
	sub_hub,
	SHELL_CMD_ARG(nav, NULL,
		      SHELL_HELP("Emit a Desk Hub navigation gesture", "<left|right|select|back>"),
		      cmd_nav, 2, 0),
	SHELL_CMD_ARG(clock, NULL, SHELL_HELP("Show or force-sync the UTC clock", "[sync]"),
		      cmd_clock, 1, 1),
	SHELL_CMD_ARG(power, NULL, SHELL_HELP("Show or set power mode", "[normal|saver]"),
		      cmd_power, 1, 1),
	SHELL_CMD_ARG(sleep, NULL,
		      SHELL_HELP("Enter standby app (or 'deep' for Deep Sleep)", "[deep]"),
		      cmd_sleep, 1, 1),
	SHELL_CMD_ARG(status, NULL, SHELL_HELP("Show Desk Hub status and diagnostics", ""),
		      cmd_status, 1, 0),
	SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(hub, &sub_hub, "Desk Hub control and diagnostics", NULL);
