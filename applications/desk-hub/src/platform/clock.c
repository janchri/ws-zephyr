/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "clock.h"
#include <time.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/clock.h>
#include <zephyr/sys/timeutil.h>
#include <zephyr/logging/log.h>
#ifdef CONFIG_BOARD_NATIVE_SIM
#include <native_rtc.h>
#endif
#ifdef CONFIG_SOC_ESP32S3
#include "network.h"
#endif

LOG_MODULE_REGISTER(desk_hub_clock);

#ifdef CONFIG_SOC_ESP32S3
static void clock_sync_thread(void *a, void *b, void *c)
{
	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);
	while (true) {
		int ret = desk_hub_network_wait_station();
		if (ret != 0) {
			LOG_WRN("Clock synchronization failed: %d; retrying", ret);
		}
		k_sleep(ret == 0 ? K_HOURS(6) : K_SECONDS(60));
	}
}
K_THREAD_DEFINE(clock_sync_tid, 4096, clock_sync_thread, NULL, NULL, NULL, 8, 0, -1);
#endif

static int build_month_number(const char *month)
{
	static const char *const names[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
					    "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

	for (int i = 0; i < ARRAY_SIZE(names); i++) {
		if (month[0] == names[i][0] && month[1] == names[i][1] && month[2] == names[i][2]) {
			return i + 1;
		}
	}
	return 1;
}

static int64_t build_time_epoch(void)
{
	const char date[] = __DATE__;
	const char time[] = __TIME__;
	const int month = build_month_number(date);
	const int day = (date[4] == ' ' ? 0 : date[4] - '0') * 10 + date[5] - '0';
	const int year = (date[7] - '0') * 1000 + (date[8] - '0') * 100 + (date[9] - '0') * 10 +
			 date[10] - '0';
	const int hour = (time[0] - '0') * 10 + time[1] - '0';
	const int minute = (time[3] - '0') * 10 + time[4] - '0';
	const int second = (time[6] - '0') * 10 + time[7] - '0';
	const struct tm utc = {
		.tm_year = year - 1900,
		.tm_mon = month - 1,
		.tm_mday = day,
		.tm_hour = hour,
		.tm_min = minute,
		.tm_sec = second,
	};

	return timeutil_timegm64(&utc);
}

void desk_hub_clock_init(void)
{
	struct timespec now;

#ifdef CONFIG_BOARD_NATIVE_SIM
	uint32_t nsec;
	uint64_t sec;

	native_rtc_gettime(RTC_CLOCK_REALTIME, &nsec, &sec);
	now.tv_sec = (time_t)sec;
	now.tv_nsec = nsec;
	if (sys_clock_settime(SYS_CLOCK_REALTIME, &now) == 0) {
		LOG_INF("Clock initialized from simulator RTC");
		return;
	}
#endif
	if (sys_clock_gettime(SYS_CLOCK_REALTIME, &now) != 0 || now.tv_sec < 1577836800) {
		now.tv_sec = build_time_epoch();
		now.tv_nsec = 0;
		(void)sys_clock_settime(SYS_CLOCK_REALTIME, &now);
		LOG_INF("Clock initialized from firmware build time");
	}
#ifdef CONFIG_SOC_ESP32S3
	k_thread_start(clock_sync_tid);
#endif
}
