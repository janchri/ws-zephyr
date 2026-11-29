/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_CORE_NETWORK_H_
#define DESK_HUB_CORE_NETWORK_H_

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

/** @brief Enable Wi-Fi in the selected STA or AP mode. */
int desk_hub_network_wifi_enable(void);
/** @brief Disable Wi-Fi, STA mode, and the setup access point. */
int desk_hub_network_wifi_disable(void);
/** @brief Return whether Wi-Fi is enabled. */
bool desk_hub_network_wifi_is_enabled(void);
/** @brief Enable Wi-Fi station mode and connect to the saved network. */
int desk_hub_network_sta_enable(void);
/** @brief Select AP mode and start the Desk-Hub-Setup network. */
int desk_hub_network_ap_enable(void);
/** @brief Return whether AP mode is selected. */
bool desk_hub_network_ap_is_enabled(void);
/** @brief Dispatch a Wi-Fi HTTP API request; return an HTTP status code. */
int desk_hub_network_web_request(const char *method, const char *path, const char *body,
				 size_t length, char *response, size_t capacity);
/** @brief Wait for network access and prepare the clock for verified TLS. */
int desk_hub_network_wait_station(void);
/** @brief Connect to saved credentials after the HTTP response has completed. */
void desk_hub_network_connect_saved(void);

#endif /* DESK_HUB_CORE_NETWORK_H_ */
