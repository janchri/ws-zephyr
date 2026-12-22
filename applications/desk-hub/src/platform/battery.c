/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "battery.h"

#include <string.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/util.h>

#if IS_ENABLED(CONFIG_FUEL_GAUGE) && DT_NODE_HAS_STATUS_OKAY(DT_ALIAS(fuel_gauge0))
#include <zephyr/drivers/fuel_gauge.h>
#define HAS_FUEL_GAUGE 1
#else
#define HAS_FUEL_GAUGE 0
#endif

LOG_MODULE_REGISTER(desk_hub_battery);

#if HAS_FUEL_GAUGE
#define BATTERY_CACHE_MS 5000

static K_MUTEX_DEFINE(battery_lock);
static struct desk_hub_battery_status cached_status;
static bool cache_valid;
static int64_t cached_at;

void desk_hub_battery_status(struct desk_hub_battery_status *out)
{
	if (!out) {
		return;
	}
	k_mutex_lock(&battery_lock, K_FOREVER);
	int64_t now = k_uptime_get();
	if (cache_valid && (now - cached_at) < BATTERY_CACHE_MS) {
		*out = cached_status;
		k_mutex_unlock(&battery_lock);
		return;
	}

	struct desk_hub_battery_status next = {.available = false, .voltage_mv = 0, .soc_pct = -1};
	const struct device *fg = DEVICE_DT_GET(DT_ALIAS(fuel_gauge0));
	if (device_is_ready(fg)) {
		union fuel_gauge_prop_val val = {0};
		int ret = fuel_gauge_get_prop(fg, FUEL_GAUGE_VOLTAGE_UV, &val);
		if (ret == 0 && val.voltage_uv > 0) {
			next.available = true;
			next.voltage_mv = val.voltage_uv / 1000;
			union fuel_gauge_prop_val soc = {0};
			if (fuel_gauge_get_prop(fg, FUEL_GAUGE_RELATIVE_STATE_OF_CHARGE_PCT,
						&soc) == 0) {
				next.soc_pct =
					CLAMP((int32_t)soc.relative_state_of_charge_pct, 0, 100);
			}
		} else if (ret != 0) {
			LOG_WRN("Fuel gauge voltage read failed: %d", ret);
		}
	} else {
		LOG_WRN("Fuel gauge device not ready");
	}
	cached_status = next;
	cache_valid = true;
	cached_at = now;
	*out = cached_status;
	k_mutex_unlock(&battery_lock);
}

void desk_hub_battery_invalidate(void)
{
	k_mutex_lock(&battery_lock, K_FOREVER);
	cache_valid = false;
	k_mutex_unlock(&battery_lock);
}
#else
void desk_hub_battery_status(struct desk_hub_battery_status *out)
{
	if (!out) {
		return;
	}
	out->available = false;
	out->voltage_mv = 0;
	out->soc_pct = -1;
}

void desk_hub_battery_invalidate(void)
{
}
#endif
