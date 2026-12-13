/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define _POSIX_C_SOURCE 200809L
#include "app_registry.h"
#include "app_ui.h"
#include "battery.h"
#include "platform.h"

#include <stdio.h>
#include <time.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/clock.h>

static void render_standby_screen(void)
{
	int cx = app_ui_width() / 2;
	app_ui_clear(true);
	app_ui_text_center_at(cx, 28, "STANDBY", 3, false);

	struct timespec now;
	struct tm utc;
	char time_buf[32] = "--:-- UTC";
	char date_buf[32] = "";
	if (sys_clock_gettime(SYS_CLOCK_REALTIME, &now) == 0 && gmtime_r(&now.tv_sec, &utc)) {
		snprintf(time_buf, sizeof(time_buf), "%02d:%02d UTC", utc.tm_hour, utc.tm_min);
		snprintf(date_buf, sizeof(date_buf), "%04d-%02d-%02d", utc.tm_year + 1900,
			 utc.tm_mon + 1, utc.tm_mday);
	}
	app_ui_text_center_at(cx, 96, time_buf, 3, false);
	if (date_buf[0]) {
		app_ui_text_center_at(cx, 148, date_buf, 2, false);
	}

	struct desk_hub_battery_status bat;
	desk_hub_battery_status(&bat);
	if (bat.available) {
		char bat_buf[40];
		int v = bat.voltage_mv / 1000;
		int cv = (bat.voltage_mv % 1000) / 10;
		if (bat.soc_pct >= 0) {
			snprintf(bat_buf, sizeof(bat_buf), "BATTERY %d.%02dV (%d%%)", v, cv,
				 (int)bat.soc_pct);
		} else {
			snprintf(bat_buf, sizeof(bat_buf), "BATTERY %d.%02dV", v, cv);
		}
		app_ui_text_center_at(cx, 196, bat_buf, 2, false);
	}

	app_ui_text_center_at(cx, 246, "Press any button to wake", 2, false);
	/* Flush LVGL to the ST7306 GRAM before entering Deep Sleep. */
	for (int i = 0; i < 4; ++i) {
		(void)app_ui_process();
		k_msleep(25);
	}
}

static int standby_run(void)
{
	render_standby_screen();
	return desk_hub_platform_enter_standby();
}

DESK_HUB_APP_REGISTER(app_e_standby, "STANDBY", standby_run);
