/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "app_registry.h"
#include "app_runtime.h"
#include "app_ui.h"
#include "script.h"

#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(desk_hub_home);

static int home_run(void)
{
	int ret = script_run_source("home", "return hub.module.load('dashboard').app()");
	if (ret != 0) {
		LOG_WRN("Living Home unavailable (%d)", ret);
	}
	return ret;
}

static int companions_run(void)
{
	int ret = script_run_source("companions",
				    "return hub.module.load('dashboard').app({solo = true})");
	if (ret != 0) {
		LOG_WRN("Solo Companion unavailable (%d)", ret);
	}
	return ret;
}

DESK_HUB_APP_REGISTER(app_a_home, "HOME", home_run);
DESK_HUB_APP_REGISTER(app_c_companions, "COMPANIONS", companions_run);
