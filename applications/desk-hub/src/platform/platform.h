/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_PLATFORM_H_
#define DESK_HUB_PLATFORM_H_

#include <stdbool.h>
#include <stdint.h>

/** @brief Prepare platform storage before loading apps. */
int desk_hub_platform_storage_init(void);
/** @brief Start services that do not depend on a network readiness event. */
int desk_hub_platform_start_services(void);
/** @brief Return the setup instructions shown in an empty app menu. */
const char *desk_hub_platform_setup_hint(void);
/** @brief Return the network switch label for the settings app. */
const char *desk_hub_platform_network_label(void);
/** @brief Return whether AP and station mode can be selected. */
bool desk_hub_platform_has_wifi_modes(void);
/** @brief Return whether Wi-Fi credentials can be configured on the website. */
bool desk_hub_platform_has_wifi_settings(void);
/**
 * @brief Enter Deep Sleep standby keeping the current LCD image visible until a button press.
 * @return Negative errno when unsupported; does not return on success.
 */
int desk_hub_platform_enter_standby(void);
/**
 * @brief Enter low-power standby for up to sleep_ms, waking early on any button press.
 * @param sleep_ms Sleep duration in milliseconds (> 0).
 * @param woke_by_button Set to true when woken by a button press, false on timer expiry.
 * @return Zero on success, or -ENOTSUP when the caller should fall back to runtime event polling.
 */
int desk_hub_platform_standby_sleep(uint32_t sleep_ms, bool *woke_by_button);
/** @brief Restore display high-power mode and normal button interrupts when leaving standby. */
void desk_hub_platform_standby_exit(void);
/** @brief Record the screen identifier to resume after waking from Deep Sleep standby. */
void desk_hub_platform_set_standby_resume(int target);
/** @brief Consume a pending post-Deep-Sleep resume screen identifier, if waking from standby. */
bool desk_hub_platform_take_standby_resume(int *target);

#endif
