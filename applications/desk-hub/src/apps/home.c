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
	int ret = script_run_template("companion_dashboard.lua");
	if (ret != 0) {
		LOG_WRN("Living Home template unavailable (%d)", ret);
	}
	return ret;
}

static int companions_run(void)
{
	int ret = script_run_template("companion_solo.lua");
	if (ret != 0) {
		LOG_WRN("Solo Companion template unavailable (%d)", ret);
	}
	return ret;
}

DESK_HUB_APP_REGISTER(app_a_home, "HOME", home_run);
DESK_HUB_APP_REGISTER(app_c_companions, "COMPANIONS", companions_run);
