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

/** @brief Snapshot of current Wi-Fi / IPv4 network status. */
struct desk_hub_network_status {
	bool wifi_enabled;
	bool ap_mode;
	bool connected;
	char ssid[33];
	char ip[16];
	int8_t rssi;
};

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
/** @brief Fill a snapshot of the current network/IPv4 status. */
void desk_hub_network_status(struct desk_hub_network_status *out);
/** @brief Dispatch a Wi-Fi HTTP API request; return an HTTP status code. */
int desk_hub_network_web_request(const char *method, const char *path, const char *body,
				 size_t length, char *response, size_t capacity);
/** @brief Wait for network access and prepare the clock for verified TLS. */
int desk_hub_network_wait_station(void);
/**
 * @brief Synchronize the realtime clock over SNTP.
 * @param force When true, bypass the 6-hour freshness cache and query SNTP immediately.
 * @return Zero on success or negative errno (-ENETDOWN if station is not connected).
 */
int desk_hub_network_sync_clock(bool force);
/**
 * @brief Query SNTP synchronization status.
 * @param synced Optional output set to true if the clock has been synchronized.
 * @param age_sec Optional output set to seconds since last sync, or -1 if never synced.
 */
void desk_hub_network_clock_status(bool *synced, int64_t *age_sec);
/** @brief Connect to saved credentials after the HTTP response has completed. */
void desk_hub_network_connect_saved(void);
/** @brief Apply Wi-Fi station modem-sleep parameters for normal or battery-saver mode. */
void desk_hub_network_apply_power_mode(bool battery_mode);
/** @brief Temporarily shut down Wi-Fi for standby without altering saved NVS preferences. */
int desk_hub_network_suspend(void);
/** @brief Restore Wi-Fi after standby if Wi-Fi is enabled in user preferences. */
int desk_hub_network_resume(void);

#endif /* DESK_HUB_CORE_NETWORK_H_ */
