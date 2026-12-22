/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "network.h"
#include "web.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/sys/atomic.h>

/* The simulator starts with host networking enabled. */
static atomic_t network_enabled = ATOMIC_INIT(1);
static atomic_t network_suspended = ATOMIC_INIT(0);

int desk_hub_network_wifi_enable(void)
{
	atomic_set(&network_suspended, 0);
	int ret = desk_hub_web_server_start();

	if (ret == 0 || ret == -EALREADY) {
		atomic_set(&network_enabled, 1);
		return 0;
	}
	return ret;
}

int desk_hub_network_wifi_disable(void)
{
	atomic_set(&network_suspended, 0);
	atomic_set(&network_enabled, 0);
	int ret = desk_hub_web_server_stop();

	return ret == -EALREADY ? 0 : ret;
}

bool desk_hub_network_wifi_is_enabled(void)
{
	return atomic_get(&network_enabled) != 0 && atomic_get(&network_suspended) == 0;
}

int desk_hub_network_suspend(void)
{
	atomic_set(&network_suspended, 1);
	return 0;
}

int desk_hub_network_resume(void)
{
	atomic_set(&network_suspended, 0);
	return 0;
}

int desk_hub_network_wait_station(void)
{
	return desk_hub_network_wifi_is_enabled() ? 0 : -ENETDOWN;
}

int desk_hub_network_sync_clock(bool force)
{
	(void)force;
	return desk_hub_network_wifi_is_enabled() ? 0 : -ENETDOWN;
}

void desk_hub_network_clock_status(bool *synced, int64_t *age_sec)
{
	if (synced) {
		*synced = true;
	}
	if (age_sec) {
		*age_sec = 0;
	}
}

void desk_hub_network_status(struct desk_hub_network_status *out)
{
	if (!out) {
		return;
	}
	memset(out, 0, sizeof(*out));
	out->wifi_enabled = desk_hub_network_wifi_is_enabled();
	out->connected = out->wifi_enabled;
	if (out->wifi_enabled) {
		snprintf(out->ssid, sizeof(out->ssid), "simulator");
		snprintf(out->ip, sizeof(out->ip), "127.0.0.1");
	}
}

int desk_hub_network_sta_enable(void)
{
	return -ENOTSUP;
}

int desk_hub_network_ap_enable(void)
{
	return -ENOTSUP;
}

bool desk_hub_network_ap_is_enabled(void)
{
	return false;
}

int desk_hub_network_web_request(const char *method, const char *path, const char *body,
				 size_t length, char *response, size_t capacity)
{
	(void)method;
	(void)path;
	(void)body;
	(void)length;
	snprintf(response, capacity, "Wi-Fi settings are unavailable in the simulator.");
	return 501;
}

void desk_hub_network_connect_saved(void)
{
}

void desk_hub_network_apply_power_mode(bool battery_mode)
{
	(void)battery_mode;
}
