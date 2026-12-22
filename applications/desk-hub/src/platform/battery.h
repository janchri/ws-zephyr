/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_BATTERY_H_
#define DESK_HUB_BATTERY_H_

#include <stdbool.h>
#include <stdint.h>

/** @brief Battery voltage and estimated state-of-charge snapshot. */
struct desk_hub_battery_status {
	bool available;
	int32_t voltage_mv;
	int32_t soc_pct;
};

/**
 * @brief Read battery voltage and state of charge (thread-safe, cached).
 * @param out Destination structure receiving current battery status.
 */
void desk_hub_battery_status(struct desk_hub_battery_status *out);

/**
 * @brief Invalidate the cached battery snapshot so the next read queries the fuel gauge.
 */
void desk_hub_battery_invalidate(void);

#endif /* DESK_HUB_BATTERY_H_ */
