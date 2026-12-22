/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Include Espressif HAL headers before Zephyr headers to avoid BIT() macro clashes. */
#include <esp_wifi.h>

#include "network.h"
#include "clock.h"
#include "hub_config.h"
#include "store.h"
#include "web.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include <zephyr/data/json.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/net/dhcpv4_server.h>
#include <zephyr/net/net_if.h>
#include <zephyr/net/net_ip.h>
#include <zephyr/net/net_mgmt.h>
#include <zephyr/net/wifi_credentials.h>
#include <zephyr/net/wifi_mgmt.h>
#include <zephyr/net/sntp.h>
#include <zephyr/net/socket.h>
#include <zephyr/sys/clock.h>

LOG_MODULE_REGISTER(desk_hub_network);

static K_SEM_DEFINE(ipv4_ready, 0, 1);
static K_MUTEX_DEFINE(time_sync_lock);
static bool time_synchronized;
static int64_t time_synchronized_at;

static struct net_if *station;
static struct net_if *access_point;
static struct net_mgmt_event_callback network_events;
static struct net_mgmt_event_callback ipv4_events;
static bool wifi_enabled;
static bool wifi_suspended;
static bool station_enabled;
static bool ap_mode;
static bool station_ready;
static bool setup_server_running;
static bool setup_ap_ready;
static bool default_attempted;
static bool preferred_attempted;
static char preferred_ssid[WIFI_SSID_MAX_LEN + 1];
static int load_network_setting(const char *key, size_t length, settings_read_cb read, void *arg)
{
	if (!strcmp(key, "preferred")) {
		if (length > WIFI_SSID_MAX_LEN) {
			return -EINVAL;
		}
		int n = read(arg, preferred_ssid, length);
		if (n < 0) {
			return n;
		}
		preferred_ssid[n] = 0;
		return 0;
	}
	if (!strcmp(key, "wifi_enabled") || !strcmp(key, "ap_mode")) {
		uint8_t value;
		if (length != sizeof(value)) {
			return -EINVAL;
		}
		int n = read(arg, &value, sizeof(value));
		if (n < 0) {
			return n;
		}
		if (key[0] == 'w') {
			wifi_enabled = value != 0;
		} else {
			ap_mode = value != 0;
		}
		return 0;
	}
	return -ENOENT;
}
SETTINGS_STATIC_HANDLER_DEFINE(desk_network, "desk_network", NULL, load_network_setting, NULL,
			       NULL);
static size_t saved_network_index;

#define SETUP_SSID     "Desk-Hub-Setup"
#define SETUP_SCAN_MAX 12
#define SETUP_FORM_MAX 384

struct scanned_network {
	char ssid[WIFI_SSID_MAX_LEN + 1];
	uint8_t length;
	enum wifi_security_type security;
	int8_t rssi;
	uint8_t channel;
};

static struct scanned_network scan_results[SETUP_SCAN_MAX];
static size_t scan_count;
static K_MUTEX_DEFINE(scan_lock);
static bool scanning;
static int scan_error;
static int64_t scan_started;

static int save_radio_state(void)
{
	uint8_t wifi = wifi_enabled;
	uint8_t ap = ap_mode;
	int ret = settings_save_one("desk_network/wifi_enabled", &wifi, sizeof(wifi));

	if (ret == 0) {
		ret = settings_save_one("desk_network/ap_mode", &ap, sizeof(ap));
	}
	return ret;
}

static void start_setup_ap_work(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(start_setup_ap, start_setup_ap_work);
static void start_setup_http_work(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(start_setup_http, start_setup_http_work);
static void connect_saved_network_work(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(connect_saved_network, connect_saved_network_work);

static void connect_work_handler(struct k_work *work);
K_WORK_DELAYABLE_DEFINE(connect_work, connect_work_handler);

struct saved_connection {
	size_t index;
	int result;
};

static void connect_saved_profile(void *context, const char *ssid, size_t ssid_len)
{
	struct saved_connection *connection = context;
	if (connection->index++ != saved_network_index) {
		return;
	}
	struct wifi_credentials_personal creds;
	connection->result = wifi_credentials_get_by_ssid_personal_struct(ssid, ssid_len, &creds);
	if (connection->result != 0) {
		return;
	}
	struct wifi_connect_req_params params = {
		.ssid = creds.header.ssid,
		.ssid_length = creds.header.ssid_len,
		.psk = creds.password,
		.psk_length = creds.password_len,
		.security = creds.header.type,
		.channel = creds.header.channel ? creds.header.channel : WIFI_CHANNEL_ANY,
		.band = WIFI_FREQ_BAND_UNKNOWN,
		.mfp = WIFI_MFP_OPTIONAL,
		.timeout = 30,
	};
	LOG_INF("Trying saved Wi-Fi profile: %.*s", (int)ssid_len, ssid);
	connection->result = net_mgmt(NET_REQUEST_WIFI_CONNECT, station, &params, sizeof(params));
}

static int connect_station(void)
{
	if (station == NULL) {
		return -ENODEV;
	}
	if (!preferred_attempted && preferred_ssid[0]) {
		preferred_attempted = true;
		struct saved_connection connection = {0};
		connect_saved_profile(&connection, preferred_ssid, strlen(preferred_ssid));
		if (connection.result != -ENOENT) {
			return connection.result;
		}
	}
#if defined(CONFIG_WIFI_CREDENTIALS_STATIC)
	if (!default_attempted) {
		default_attempted = true;
		struct wifi_connect_req_params params = {
			.ssid = (const uint8_t *)CONFIG_WIFI_CREDENTIALS_STATIC_SSID,
			.ssid_length = sizeof(CONFIG_WIFI_CREDENTIALS_STATIC_SSID) - 1,
			.psk = (const uint8_t *)CONFIG_WIFI_CREDENTIALS_STATIC_PASSWORD,
			.psk_length = sizeof(CONFIG_WIFI_CREDENTIALS_STATIC_PASSWORD) - 1,
			.channel = WIFI_CHANNEL_ANY,
			.band = WIFI_FREQ_BAND_UNKNOWN,
			.mfp = WIFI_MFP_OPTIONAL,
			.timeout = 30,
#if defined(CONFIG_WIFI_CREDENTIALS_STATIC_TYPE_OPEN)
			.security = WIFI_SECURITY_TYPE_NONE,
#elif defined(CONFIG_WIFI_CREDENTIALS_STATIC_TYPE_OWE)
			.security = WIFI_SECURITY_TYPE_OWE,
#elif defined(CONFIG_WIFI_CREDENTIALS_STATIC_TYPE_PSK_SHA256)
			.security = WIFI_SECURITY_TYPE_PSK_SHA256,
#elif defined(CONFIG_WIFI_CREDENTIALS_STATIC_TYPE_WPA_PSK)
			.security = WIFI_SECURITY_TYPE_WPA_PSK,
#elif defined(CONFIG_WIFI_CREDENTIALS_STATIC_TYPE_SAE)
			.security = WIFI_SECURITY_TYPE_SAE,
#else
			.security = WIFI_SECURITY_TYPE_PSK,
#endif
		};
		LOG_INF("Trying wifi.conf network first: %s", CONFIG_WIFI_CREDENTIALS_STATIC_SSID);
		return net_mgmt(NET_REQUEST_WIFI_CONNECT, station, &params, sizeof(params));
	}
#endif
	struct saved_connection connection = {.result = -ENOENT};
	wifi_credentials_for_each_ssid(connect_saved_profile, &connection);
	saved_network_index++;
	return connection.result;
}

static void connect_work_handler(struct k_work *work)
{
	ARG_UNUSED(work);
	if (!wifi_enabled || wifi_suspended || !station_enabled || setup_server_running ||
	    station_ready) {
		return;
	}
	LOG_INF("Requesting Wi-Fi connection");
	int ret = connect_station();

	if (ret != 0) {
		LOG_WRN("Wi-Fi reconnect request failed: %d", ret);
		if (ret == -ENOENT) {
			if (default_attempted || preferred_attempted || saved_network_index > 1) {
				default_attempted = false;
				preferred_attempted = false;
				saved_network_index = 0;
				k_work_reschedule(&connect_work, K_SECONDS(5));
			}
		} else {
			k_work_reschedule(&connect_work, K_SECONDS(1));
		}
	}
}

static void apply_station_power_save_work(struct k_work *work)
{
	ARG_UNUSED(work);
	if (!station || !wifi_enabled || wifi_suspended || ap_mode || !station_ready) {
		return;
	}
	struct wifi_ps_params ps = {
		.type = WIFI_PS_PARAM_STATE,
		.enabled = WIFI_PS_ENABLED,
		.listen_interval = 10,
	};
	int ret = net_mgmt(NET_REQUEST_WIFI_PS, station, &ps, sizeof(ps));
	if (ret == 0) {
		LOG_INF("Wi-Fi modem-sleep enabled (listen_interval=%u)", ps.listen_interval);
	} else {
		LOG_WRN("Could not configure Wi-Fi power save: %d", ret);
	}
}
static K_WORK_DEFINE(power_save_work, apply_station_power_save_work);

void desk_hub_network_apply_power_mode(bool battery_mode)
{
	ARG_UNUSED(battery_mode);
	k_work_submit(&power_save_work);
}

static void network_event_handler(struct net_mgmt_event_callback *callback, uint64_t event,
				  struct net_if *iface)
{
	ARG_UNUSED(callback);
	if (iface != station) {
		return;
	}

	switch (event) {
	case NET_EVENT_WIFI_CONNECT_RESULT:
#if defined(CONFIG_NET_MGMT_EVENT_INFO)
		const struct wifi_status *status = callback->info;
		if (status != NULL && status->status != 0) {
			LOG_WRN("Wi-Fi connection failed: %d", status->status);
			k_work_reschedule(&connect_work, K_SECONDS(1));
			break;
		}
#endif
		LOG_INF("Wi-Fi connected");
		break;
	case NET_EVENT_WIFI_DISCONNECT_RESULT:
		if (station_ready) {
			default_attempted = false;
			preferred_attempted = false;
			saved_network_index = 0;
		}
		station_ready = false;
		k_sem_reset(&ipv4_ready);
		LOG_WRN("Wi-Fi disconnected; reconnecting");
		if (wifi_enabled && !wifi_suspended && station_enabled && !setup_server_running) {
			k_work_schedule(&connect_work, K_SECONDS(5));
		}
		break;
	case NET_EVENT_IPV4_ADDR_ADD:
		if (iface == station) {
			station_ready = true;
			k_sem_give(&ipv4_ready);
			k_work_cancel_delayable(&start_setup_ap);
			LOG_INF("Wi-Fi station received IPv4 address");
			const struct net_in_addr *address =
				net_if_ipv4_get_global_addr(iface, NET_ADDR_PREFERRED);
			char text[NET_IPV4_ADDR_LEN];

			if (address != NULL) {
				LOG_INF("Desk Hub address: %s",
					net_addr_ntop(NET_AF_INET, address, text, sizeof(text)));
			}
			k_work_submit(&power_save_work);
			k_work_reschedule(&start_setup_http, K_NO_WAIT);
		}
		break;
	default:
		break;
	}
}

static void scan_event_handler(struct net_mgmt_event_callback *callback, uint64_t event,
			       struct net_if *iface)
{
	if (iface != station) {
		return;
	}
	k_mutex_lock(&scan_lock, K_FOREVER);
	if (event == NET_EVENT_WIFI_SCAN_DONE) {
		const struct wifi_status *status = callback->info;

		scan_error = status ? status->status : 0;
		scanning = false;
		k_mutex_unlock(&scan_lock);
		if (setup_ap_ready) {
			k_work_reschedule(&start_setup_http, K_NO_WAIT);
		}
		return;
	}
	if (!scanning || event != NET_EVENT_WIFI_SCAN_RESULT || callback->info == NULL) {
		goto out;
	}
	const struct wifi_scan_result *result = callback->info;
	if (result->ssid_length == 0 || result->ssid_length > WIFI_SSID_MAX_LEN) {
		goto out;
	}
	for (size_t i = 0; i < scan_count; i++) {
		if (scan_results[i].length == result->ssid_length &&
		    memcmp(scan_results[i].ssid, result->ssid, result->ssid_length) == 0) {
			if (result->rssi > scan_results[i].rssi) {
				scan_results[i].rssi = result->rssi;
				scan_results[i].channel = result->channel;
				scan_results[i].security = result->security;
			}
			goto out;
		}
	}
	if (scan_count == ARRAY_SIZE(scan_results)) {
		goto out;
	}
	struct scanned_network *entry = &scan_results[scan_count++];
	memcpy(entry->ssid, result->ssid, result->ssid_length);
	entry->ssid[result->ssid_length] = '\0';
	entry->length = result->ssid_length;
	entry->security = result->security;
	entry->rssi = result->rssi;
	entry->channel = result->channel;
out:
	k_mutex_unlock(&scan_lock);
}

static int start_scan(void)
{
	if (!wifi_enabled || (!station_enabled && !ap_mode) || station == NULL) {
		return -ENETDOWN;
	}
	k_mutex_lock(&scan_lock, K_FOREVER);
	if (scanning && k_uptime_get() - scan_started < 15000) {
		k_mutex_unlock(&scan_lock);
		return -EBUSY;
	}
	scanning = true;
	scan_error = 0;
	scan_count = 0;
	scan_started = k_uptime_get();
	k_mutex_unlock(&scan_lock);
	int ret = net_mgmt(NET_REQUEST_WIFI_SCAN, station, NULL, 0);

	if (ret) {
		k_mutex_lock(&scan_lock, K_FOREVER);
		scanning = false;
		scan_error = ret;
		k_mutex_unlock(&scan_lock);
	}
	return ret;
}

static bool personal_security(enum wifi_security_type security)
{
	return security == WIFI_SECURITY_TYPE_NONE || security == WIFI_SECURITY_TYPE_PSK ||
	       security == WIFI_SECURITY_TYPE_PSK_SHA256 ||
	       security == WIFI_SECURITY_TYPE_WPA_PSK || security == WIFI_SECURITY_TYPE_SAE;
}

static int store_form_credentials(const char *form_data, size_t form_length)
{
	char ssid[WIFI_SSID_MAX_LEN + 1] = {0};
	char password[WIFI_PSK_MAX_LEN] = {0};
	const char *cursor = form_data;
	const char *end = form_data + form_length;

	while (cursor < end) {
		const char *pair_end = memchr(cursor, '&', end - cursor);
		if (pair_end == NULL) {
			pair_end = end;
		}
		const char *equals = memchr(cursor, '=', pair_end - cursor);
		if (equals != NULL) {
			if ((size_t)(equals - cursor) == 4 && memcmp(cursor, "ssid", 4) == 0) {
				if (script_url_decode(ssid, sizeof(ssid), equals + 1,
						      pair_end - equals - 1, true)) {
					return -EINVAL;
				}
			} else if ((size_t)(equals - cursor) == 8 &&
				   memcmp(cursor, "password", 8) == 0) {
				if (script_url_decode(password, sizeof(password), equals + 1,
						      pair_end - equals - 1, true)) {
					return -EINVAL;
				}
			}
		}
		cursor = pair_end + (pair_end < end);
	}

	size_t ssid_len = strlen(ssid);
	size_t password_len = strlen(password);
	if (ssid_len == 0 || ssid_len > WIFI_SSID_MAX_LEN ||
	    (password_len != 0 && (password_len < 8 || password_len > 63))) {
		return -EINVAL;
	}
	enum wifi_security_type security =
		password_len ? WIFI_SECURITY_TYPE_PSK : WIFI_SECURITY_TYPE_NONE;
	k_mutex_lock(&scan_lock, K_FOREVER);
	for (size_t i = 0; i < scan_count; i++) {
		if (scan_results[i].length == ssid_len &&
		    memcmp(scan_results[i].ssid, ssid, ssid_len) == 0) {
			security = scan_results[i].security;
			break;
		}
	}
	k_mutex_unlock(&scan_lock);
	if (!personal_security(security)) {
		return -ENOTSUP;
	}
	if ((security == WIFI_SECURITY_TYPE_NONE && password_len) ||
	    (security != WIFI_SECURITY_TYPE_NONE && !password_len)) {
		return -EINVAL;
	}
	int ret = wifi_credentials_set_personal(ssid, ssid_len, security, NULL, 0,
						password_len ? password : NULL, password_len, 0,
						WIFI_CHANNEL_ANY, 30);
	if (ret == 0) {
		int pref_ret = settings_save_one("desk_network/preferred", ssid, ssid_len);
		if (pref_ret != 0) {
			return pref_ret;
		}
		memcpy(preferred_ssid, ssid, ssid_len + 1);
		LOG_INF("Saved Wi-Fi profile for SSID %s", ssid);
	}
	return ret;
}

static void connect_saved_network_work(struct k_work *work)
{
	ARG_UNUSED(work);
	if (!wifi_enabled || !station_enabled) {
		return;
	}
	(void)desk_hub_web_server_stop();
	setup_server_running = false;
	k_work_cancel_delayable(&start_setup_http);
	if (setup_ap_ready) {
		setup_ap_ready = false;
		(void)net_dhcpv4_server_stop(access_point);
		int ret = net_mgmt(NET_REQUEST_WIFI_AP_DISABLE, access_point, NULL, 0);
		if (ret != 0) {
			LOG_ERR("Could not stop setup access point: %d", ret);
			return;
		}
	} else if (station_ready) {
		(void)net_mgmt(NET_REQUEST_WIFI_DISCONNECT, station, NULL, 0);
	}
	station_ready = false;
	k_sem_reset(&ipv4_ready);
	default_attempted = false;
	preferred_attempted = false;
	saved_network_index = 0;
	/* The ESP32 changes its radio mode asynchronously. */
	k_work_reschedule(&connect_work, K_SECONDS(1));
}

void desk_hub_network_connect_saved(void)
{
	k_work_reschedule(&connect_saved_network, K_MSEC(500));
}

struct wifi_network_view {
	const char *ssid;
	const char *security;
	int rssi;
	bool connectable;
};
static const struct json_obj_descr wifi_network_descr[] = {
	JSON_OBJ_DESCR_PRIM(struct wifi_network_view, ssid, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct wifi_network_view, security, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct wifi_network_view, rssi, JSON_TOK_NUMBER),
	JSON_OBJ_DESCR_PRIM(struct wifi_network_view, connectable, JSON_TOK_TRUE),
};
struct wifi_view {
	bool enabled;
	bool sta_enabled;
	bool ap_mode;
	bool connected;
	const char *ssid;
	bool scanning;
	int scan_error;
	struct wifi_network_view networks[SETUP_SCAN_MAX];
	size_t count;
};
static const struct json_obj_descr wifi_descr[] = {
	JSON_OBJ_DESCR_PRIM(struct wifi_view, enabled, JSON_TOK_TRUE),
	JSON_OBJ_DESCR_PRIM(struct wifi_view, sta_enabled, JSON_TOK_TRUE),
	JSON_OBJ_DESCR_PRIM(struct wifi_view, ap_mode, JSON_TOK_TRUE),
	JSON_OBJ_DESCR_PRIM(struct wifi_view, connected, JSON_TOK_TRUE),
	JSON_OBJ_DESCR_PRIM(struct wifi_view, ssid, JSON_TOK_STRING),
	JSON_OBJ_DESCR_PRIM(struct wifi_view, scanning, JSON_TOK_TRUE),
	JSON_OBJ_DESCR_PRIM(struct wifi_view, scan_error, JSON_TOK_NUMBER),
	JSON_OBJ_DESCR_OBJ_ARRAY(struct wifi_view, networks, SETUP_SCAN_MAX, count,
				 wifi_network_descr, ARRAY_SIZE(wifi_network_descr)),
};

int desk_hub_network_web_request(const char *method, const char *path, const char *body,
				 size_t length, char *response, size_t capacity)
{
	if (!strcmp(path, "/api/wifi") && !strcmp(method, "GET")) {
		struct wifi_iface_status iface_status = {0};
		struct wifi_view view = {.enabled = wifi_enabled,
					 .sta_enabled = station_enabled,
					 .ap_mode = ap_mode,
					 .connected = station_ready,
					 .ssid = ""};

		if (wifi_enabled && station_enabled && station &&
		    !net_mgmt(NET_REQUEST_WIFI_IFACE_STATUS, station, &iface_status,
			      sizeof(iface_status))) {
			iface_status.ssid[MIN(iface_status.ssid_len, WIFI_SSID_MAX_LEN)] = 0;
			view.ssid = iface_status.ssid;
		}
		k_mutex_lock(&scan_lock, K_FOREVER);
		if (scanning && k_uptime_get() - scan_started >= 15000) {
			scanning = false;
			scan_error = -ETIMEDOUT;
		}
		view.scanning = scanning;
		view.scan_error = scan_error;
		view.count = wifi_enabled ? scan_count : 0;
		for (size_t i = 0; i < view.count; ++i) {
			enum wifi_security_type security = scan_results[i].security;
			view.networks[i] = (struct wifi_network_view){
				.ssid = scan_results[i].ssid,
				.rssi = scan_results[i].rssi,
				.connectable = personal_security(security),
				.security = security == WIFI_SECURITY_TYPE_NONE  ? "Open"
					    : security == WIFI_SECURITY_TYPE_SAE ? "WPA3"
					    : personal_security(security)        ? "WPA/WPA2"
										 : "Unsupported",
			};
		}
		int ret = json_obj_encode_buf(wifi_descr, ARRAY_SIZE(wifi_descr), &view, response,
					      capacity);
		k_mutex_unlock(&scan_lock);
		return ret ? 500 : 200;
	}
	if (!wifi_enabled) {
		snprintf(response, capacity, "Wi-Fi is off. Enable it on the device first.");
		return 409;
	}
	if (!station_enabled && !ap_mode) {
		snprintf(response, capacity,
			 "STA is off. Select STA mode in device Settings first.");
		return 409;
	}
	if (!strcmp(path, "/api/wifi/scan") && !strcmp(method, "POST")) {
		int ret = start_scan();

		snprintf(response, capacity, "%s",
			 ret == -EBUSY ? "Scan already in progress"
			 : ret         ? "Could not start Wi-Fi scan. Try again."
				       : "Scan started");
		return ret == -EBUSY ? 409 : ret ? 503 : 202;
	}
	if (!strcmp(path, "/api/wifi/connect") && !strcmp(method, "POST")) {
		int ret = length > SETUP_FORM_MAX ? -E2BIG : store_form_credentials(body, length);

		snprintf(response, capacity, "%s",
			 ret ? "Could not save network. Check the network name and password (8-63 "
			       "characters for secured networks)."
			 : ap_mode ? "Network saved. Select STA mode in device Settings to connect."
				   : "Network saved. Desk Hub is connecting. Reopen it at its new "
				     "address.");
		return ret ? 400 : 202;
	}
	snprintf(response, capacity, "Unsupported Wi-Fi request");
	return 405;
}

static int start_access_point(void)
{
	if (!wifi_enabled || wifi_suspended || !ap_mode || setup_server_running || station_ready) {
		return 0;
	}
	access_point = net_if_get_wifi_sap();
	if (access_point == NULL) {
		LOG_ERR("Wi-Fi AP interface is unavailable");
		return -ENODEV;
	}
	struct wifi_connect_req_params ap = {
		.ssid = (const uint8_t *)SETUP_SSID,
		.ssid_length = sizeof(SETUP_SSID) - 1,
		.security = WIFI_SECURITY_TYPE_NONE,
		.channel = 1,
		.band = WIFI_FREQ_BAND_2_4_GHZ,
	};
	int ret = net_mgmt(NET_REQUEST_WIFI_AP_ENABLE, access_point, &ap, sizeof(ap));
	if (ret != 0) {
		LOG_ERR("Could not start setup access point: %d", ret);
		return ret;
	}
	struct net_in_addr address = {.s4_addr = {192, 168, 0, 1}};
	struct net_in_addr mask = {.s4_addr = {255, 255, 255, 0}};
	(void)net_if_ipv4_addr_add(access_point, &address, NET_ADDR_MANUAL, 0);
	(void)net_if_ipv4_set_netmask_by_addr(access_point, &address, &mask);
	struct net_in_addr pool = {.s4_addr = {192, 168, 0, 2}};
	ret = net_dhcpv4_server_start(access_point, &pool);
	if (ret != 0) {
		LOG_ERR("Could not start setup DHCP server: %d", ret);
		return ret;
	}
	setup_ap_ready = true;
	ret = start_scan();
	if (ret == 0) {
		k_work_reschedule(&start_setup_http, K_SECONDS(10));
	} else {
		if (ret != -ENETDOWN) {
			LOG_WRN("Wi-Fi scan request failed: %d", ret);
		}
		k_work_reschedule(&start_setup_http, K_NO_WAIT);
	}
	return 0;
}

static void start_setup_http_work(struct k_work *work)
{
	ARG_UNUSED(work);
	if (!wifi_enabled || wifi_suspended || (!setup_ap_ready && !station_ready)) {
		return;
	}
	int ret = desk_hub_web_server_start();
	if (ret == 0) {
		setup_server_running = setup_ap_ready;
		LOG_INF("Settings website ready (%s)",
			setup_ap_ready ? "http://192.168.0.1" : "station address");
	} else if (ret != -EALREADY) {
		LOG_ERR("Could not start Wi-Fi setup page: %d", ret);
	}
}

static void start_setup_ap_work(struct k_work *work)
{
	ARG_UNUSED(work);
	(void)start_access_point();
}

static int network_init(void)
{
	station = net_if_get_wifi_sta();
	if (station == NULL) {
		LOG_ERR("Wi-Fi station interface is unavailable");
		return -ENODEV;
	}

	net_mgmt_init_event_callback(&network_events, network_event_handler,
				     NET_EVENT_WIFI_CONNECT_RESULT |
					     NET_EVENT_WIFI_DISCONNECT_RESULT);
	net_mgmt_add_event_callback(&network_events);
	/* Wi-Fi and IPv4 events use different management layers and need separate listeners. */
	net_mgmt_init_event_callback(&ipv4_events, network_event_handler, NET_EVENT_IPV4_ADDR_ADD);
	net_mgmt_add_event_callback(&ipv4_events);
	static struct net_mgmt_event_callback scan_events;
	net_mgmt_init_event_callback(&scan_events, scan_event_handler,
				     NET_EVENT_WIFI_SCAN_RESULT | NET_EVENT_WIFI_SCAN_DONE);
	net_mgmt_add_event_callback(&scan_events);
	wifi_enabled = true;
	ap_mode = false;
	station_enabled = true;
	int ret = settings_load();
	if (ret != 0) {
		LOG_WRN("Could not load saved settings: %d", ret);
	}
	if (!wifi_enabled) {
		station_enabled = false;
	} else if (ap_mode) {
		station_enabled = false;
		/* Start the setup network only when AP mode was selected in Settings. */
		k_work_schedule(&start_setup_ap, K_SECONDS(2));
	} else {
		station_enabled = true;
		/* STA is the default; try the saved profile and wifi.conf credentials. */
		k_work_schedule(&connect_work, K_SECONDS(2));
	}
	return 0;
}

SYS_INIT(network_init, APPLICATION, 91);

int desk_hub_network_wifi_enable(void)
{
	wifi_suspended = false;
	if (wifi_enabled) {
		return 0;
	}
	wifi_enabled = true;
	station_enabled = !ap_mode;
	default_attempted = false;
	preferred_attempted = false;
	saved_network_index = 0;
	int ret = save_radio_state();
	if (ap_mode) {
		k_work_reschedule(&start_setup_ap, K_SECONDS(1));
	} else {
		k_work_reschedule(&connect_saved_network, K_NO_WAIT);
	}
	return ret;
}

int desk_hub_network_wifi_disable(void)
{
	wifi_suspended = false;
	bool was_enabled = wifi_enabled;
	wifi_enabled = false;
	station_enabled = false;
	int save_ret = was_enabled ? save_radio_state() : 0;
	k_mutex_lock(&scan_lock, K_FOREVER);
	scanning = false;
	scan_count = 0;
	scan_error = 0;
	k_mutex_unlock(&scan_lock);
	station_ready = false;
	k_sem_reset(&ipv4_ready);
	k_work_cancel_delayable(&start_setup_ap);
	k_work_cancel_delayable(&start_setup_http);
	k_work_cancel_delayable(&connect_work);
	k_work_cancel_delayable(&connect_saved_network);
	(void)desk_hub_web_server_stop();
	setup_server_running = false;
	if (setup_ap_ready) {
		setup_ap_ready = false;
		(void)net_dhcpv4_server_stop(access_point);
		(void)net_mgmt(NET_REQUEST_WIFI_AP_DISABLE, access_point, NULL, 0);
	}
	int ret =
		station == NULL ? -ENODEV : net_mgmt(NET_REQUEST_WIFI_DISCONNECT, station, NULL, 0);
	return ret != 0 ? ret : save_ret;
}

bool desk_hub_network_wifi_is_enabled(void)
{
	return wifi_enabled && !wifi_suspended;
}

int desk_hub_network_suspend(void)
{
	if (wifi_suspended) {
		return 0;
	}
	wifi_suspended = true;
	k_mutex_lock(&scan_lock, K_FOREVER);
	scanning = false;
	scan_count = 0;
	scan_error = 0;
	k_mutex_unlock(&scan_lock);
	station_ready = false;
	k_sem_reset(&ipv4_ready);
	k_work_cancel_delayable(&start_setup_ap);
	k_work_cancel_delayable(&start_setup_http);
	k_work_cancel_delayable(&connect_work);
	k_work_cancel_delayable(&connect_saved_network);
	(void)desk_hub_web_server_stop();
	setup_server_running = false;
	if (setup_ap_ready) {
		setup_ap_ready = false;
		(void)net_dhcpv4_server_stop(access_point);
		(void)net_mgmt(NET_REQUEST_WIFI_AP_DISABLE, access_point, NULL, 0);
	} else if (station != NULL) {
		(void)net_mgmt(NET_REQUEST_WIFI_DISCONNECT, station, NULL, 0);
	}
	(void)esp_wifi_stop();
	return 0;
}

int desk_hub_network_resume(void)
{
	if (!wifi_suspended) {
		return 0;
	}
	wifi_suspended = false;
	if (!wifi_enabled) {
		return 0;
	}
	station_enabled = !ap_mode;
	default_attempted = false;
	preferred_attempted = false;
	saved_network_index = 0;
	if (ap_mode) {
		k_work_reschedule(&start_setup_ap, K_MSEC(200));
	} else {
		k_work_reschedule(&connect_work, K_MSEC(200));
	}
	return 0;
}

int desk_hub_network_sta_enable(void)
{
	if (!wifi_enabled) {
		return -ENETDOWN;
	}
	if (!ap_mode && station_enabled) {
		return 0;
	}
	ap_mode = false;
	station_enabled = true;
	default_attempted = false;
	preferred_attempted = false;
	saved_network_index = 0;
	int ret = save_radio_state();
	k_work_reschedule(&connect_saved_network, K_NO_WAIT);
	return ret;
}

int desk_hub_network_ap_enable(void)
{
	if (!wifi_enabled) {
		return -ENETDOWN;
	}
	if (ap_mode) {
		return 0;
	}
	ap_mode = true;
	station_enabled = false;
	int save_ret = save_radio_state();
	k_work_cancel_delayable(&connect_work);
	k_work_cancel_delayable(&connect_saved_network);
	k_work_cancel_delayable(&start_setup_ap);
	k_work_cancel_delayable(&start_setup_http);
	(void)desk_hub_web_server_stop();
	setup_server_running = false;
	k_mutex_lock(&scan_lock, K_FOREVER);
	scanning = false;
	scan_count = 0;
	scan_error = 0;
	k_mutex_unlock(&scan_lock);
	station_ready = false;
	k_sem_reset(&ipv4_ready);
	int ret =
		station == NULL ? -ENODEV : net_mgmt(NET_REQUEST_WIFI_DISCONNECT, station, NULL, 0);
	k_work_reschedule(&start_setup_ap, K_SECONDS(1));
	return ret != 0 ? ret : save_ret;
}

bool desk_hub_network_ap_is_enabled(void)
{
	return ap_mode;
}

void desk_hub_network_status(struct desk_hub_network_status *out)
{
	if (!out) {
		return;
	}
	memset(out, 0, sizeof(*out));
	out->wifi_enabled = wifi_enabled && !wifi_suspended;
	out->ap_mode = ap_mode;
	out->connected = station_ready && !wifi_suspended;
	if (!out->wifi_enabled) {
		return;
	}
	if (ap_mode) {
		snprintf(out->ssid, sizeof(out->ssid), "%s", SETUP_SSID);
		if (setup_ap_ready) {
			snprintf(out->ip, sizeof(out->ip), "192.168.0.1");
		}
		return;
	}
	if (station != NULL) {
		struct wifi_iface_status iface_status = {0};
		if (!net_mgmt(NET_REQUEST_WIFI_IFACE_STATUS, station, &iface_status,
			      sizeof(iface_status))) {
			size_t len = MIN(iface_status.ssid_len, sizeof(out->ssid) - 1);
			memcpy(out->ssid, iface_status.ssid, len);
			out->ssid[len] = '\0';
			out->rssi = (int8_t)iface_status.rssi;
		}
		const struct net_in_addr *address =
			net_if_ipv4_get_global_addr(station, NET_ADDR_PREFERRED);
		if (address != NULL) {
			(void)net_addr_ntop(NET_AF_INET, address, out->ip, sizeof(out->ip));
		}
	}
}

static int synchronize_clock(bool force)
{
	k_mutex_lock(&time_sync_lock, K_FOREVER);
	if (!force && time_synchronized &&
	    k_uptime_get() - time_synchronized_at < 6 * 60 * 60 * 1000LL) {
		k_mutex_unlock(&time_sync_lock);
		return 0;
	}
	struct hub_config cfg;
	hub_config_get(&cfg);
	const char *servers[4];
	size_t count = 0;
	if (cfg.ntp_server[0]) {
		servers[count++] = cfg.ntp_server;
	}
	servers[count++] = "pool.ntp.org";
	servers[count++] = "time.cloudflare.com";
	servers[count++] = "time.google.com";

	int ret = -ETIMEDOUT;
	struct sntp_time timestamp;
	for (size_t i = 0; i < count; ++i) {
		ret = sntp_simple(servers[i], 5000, &timestamp);
		if (ret == 0) {
			struct timespec now = {
				.tv_sec = (time_t)timestamp.seconds,
				.tv_nsec =
					(long)((uint64_t)timestamp.fraction * 1000000000ULL >> 32)};
			ret = sys_clock_settime(SYS_CLOCK_REALTIME, &now);
			if (ret == 0) {
				time_synchronized = true;
				time_synchronized_at = k_uptime_get();
				desk_hub_clock_save_rtc(&now);
				LOG_INF("Clock synchronized with SNTP (%s)", servers[i]);
				break;
			}
		} else {
			LOG_WRN("SNTP query to %s failed: %d", servers[i], ret);
		}
	}
	k_mutex_unlock(&time_sync_lock);
	return ret;
}

int desk_hub_network_sync_clock(bool force)
{
	if (!wifi_enabled || wifi_suspended || !station_ready) {
		return -ENETDOWN;
	}
	return synchronize_clock(force);
}

void desk_hub_network_clock_status(bool *synced, int64_t *age_sec)
{
	k_mutex_lock(&time_sync_lock, K_FOREVER);
	if (synced) {
		*synced = time_synchronized;
	}
	if (age_sec) {
		*age_sec = time_synchronized ? (k_uptime_get() - time_synchronized_at) / 1000 : -1;
	}
	k_mutex_unlock(&time_sync_lock);
}

int desk_hub_network_wait_station(void)
{
	if (k_sem_take(&ipv4_ready, K_SECONDS(30)) != 0) {
		return -ENETDOWN;
	}
	k_sem_give(&ipv4_ready);
	return synchronize_clock(false);
}
