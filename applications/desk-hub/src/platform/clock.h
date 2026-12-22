/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_CLOCK_H_
#define DESK_HUB_CLOCK_H_

#include <stdbool.h>
#include <time.h>

/** @brief Initialize UTC time and start background synchronization when available. */
void desk_hub_clock_init(void);
/** @brief Read the onboard hardware RTC into SYS_CLOCK_REALTIME; return true if valid. */
bool desk_hub_clock_sync_from_rtc(void);
/** @brief Persist a synchronized UTC timestamp to the onboard hardware RTC when present. */
void desk_hub_clock_save_rtc(const struct timespec *ts);
#endif
