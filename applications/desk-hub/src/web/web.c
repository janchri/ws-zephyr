/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "web.h"
#include "script.h"
#include "store.h"
#include "network.h"
#include "platform.h"
#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>

static int slot_path(const char *path, const char *prefix)
{
	size_t n = strlen(prefix);
	return strncmp(path, prefix, n) == 0 && path[n] >= '0' && path[n] < '0' + SCRIPT_SLOTS &&
			       path[n + 1] == 0
		       ? path[n] - '0'
		       : -1;
}

static int list_apps(char *response, size_t capacity)
{
	struct script_slot_info slots[SCRIPT_SLOTS];
	script_store_list(slots);
	size_t pos = 0;
	pos += snprintf(response + pos, capacity - pos, "[");
	for (unsigned i = 0; i < SCRIPT_SLOTS; ++i) {
		int written = snprintf(response + pos, capacity - pos,
				       "%s{\"id\":%u,\"name\":\"%s\",\"used\":%s}", i ? "," : "", i,
				       slots[i].name, slots[i].used ? "true" : "false");
		if (written < 0 || (size_t)written >= capacity - pos) {
			return 500;
		}
		pos += written;
	}
	snprintf(response + pos, capacity - pos, "]");
	return 200;
}

int web_request(const char *method, const char *path, const char *body, size_t length,
		char *response, size_t capacity, const char **content_type)
{
	*content_type = "text/plain; charset=utf-8";
	if (capacity < WEB_RESPONSE_MAX) {
		if (capacity) {
			response[0] = 0;
		}
		return 500;
	}
	response[0] = 0;
	if (!strcmp(method, "GET") && !strcmp(path, "/api/device")) {
		*content_type = "application/json";
		snprintf(response, capacity, "{\"wifi\":%s,\"firmware\":%s}",
			 desk_hub_platform_has_wifi_settings() ? "true" : "false",
			 IS_ENABLED(CONFIG_DESK_HUB_FIRMWARE_UPDATE) ? "true" : "false");
		return 200;
	}
	if (!strcmp(path, "/api/wifi") || !strcmp(path, "/api/wifi/scan") ||
	    !strcmp(path, "/api/wifi/connect")) {
		if (desk_hub_platform_has_wifi_settings() && !strcmp(method, "GET") &&
		    !strcmp(path, "/api/wifi")) {
			*content_type = "application/json";
		}
		return desk_hub_network_web_request(method, path, body, length, response, capacity);
	}
	if (!strcmp(method, "GET") && !strcmp(path, "/api/status")) {
		script_get_error(response, capacity);
		return 200;
	}
	if (!strcmp(method, "GET") && !strcmp(path, "/api/apps")) {
		*content_type = "application/json";
		return list_apps(response, capacity);
	}
	int slot = slot_path(path, "/api/apps/");
	if (slot >= 0) {
		if (!strcmp(method, "GET")) {
			int ret = script_store_read(slot, response, capacity);
			if (ret) {
				snprintf(response, capacity, "App not found");
				return 404;
			}
			return 200;
		}
		if (!strcmp(method, "PUT") || !strcmp(method, "DELETE")) {
			if (!strcmp(method, "DELETE")) {
				length = 0;
			}
			int ret = script_store_write(slot, body, length);
			snprintf(response, capacity, "%s",
				 ret ? "Could not save app (source too large, invalid, or storage "
				       "unavailable)"
				     : "Saved");
			return ret ? 400 : 200;
		}
		return 405;
	}
	slot = slot_path(path, "/api/run/");
	if (slot >= 0 && !strcmp(method, "POST")) {
		if (!script_store_contains(slot)) {
			snprintf(response, capacity, "App not found");
			return 404;
		}
		script_request_launch(slot);
		snprintf(response, capacity, "Launch requested");
		return 202;
	}
	snprintf(response, capacity, "Not found");
	return 404;
}
