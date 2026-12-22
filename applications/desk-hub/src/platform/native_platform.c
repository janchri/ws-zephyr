/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "platform.h"
#include "web.h"

#include <errno.h>

int desk_hub_platform_storage_init(void)
{
	return 0;
}

int desk_hub_platform_start_services(void)
{
	return desk_hub_web_server_start();
}

const char *desk_hub_platform_setup_hint(void)
{
	return "http://127.0.0.1:8080";
}

const char *desk_hub_platform_network_label(void)
{
	return "NETWORK";
}

bool desk_hub_platform_has_wifi_modes(void)
{
	return false;
}

bool desk_hub_platform_has_wifi_settings(void)
{
	return false;
}

int desk_hub_platform_enter_standby(void)
{
	return -ENOTSUP;
}

int desk_hub_platform_standby_sleep(uint32_t sleep_ms, bool *woke_by_button)
{
	(void)sleep_ms;
	if (woke_by_button) {
		*woke_by_button = false;
	}
	return -ENOTSUP;
}

void desk_hub_platform_standby_exit(void)
{
}

void desk_hub_platform_set_standby_resume(int target)
{
	(void)target;
}

bool desk_hub_platform_take_standby_resume(int *target)
{
	(void)target;
	return false;
}
