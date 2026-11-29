/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "platform.h"

int desk_hub_platform_storage_init(void)
{
	return 0;
}

int desk_hub_platform_start_services(void)
{
	return 0;
}

const char *desk_hub_platform_setup_hint(void)
{
	return "Wi-Fi setup: Desk-Hub-Setup\nhttp://192.168.0.1";
}

const char *desk_hub_platform_network_label(void)
{
	return "WI-FI";
}

bool desk_hub_platform_has_wifi_modes(void)
{
	return true;
}

bool desk_hub_platform_has_wifi_settings(void)
{
	return true;
}
