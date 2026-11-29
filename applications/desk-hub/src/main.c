/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/logging/log.h>

#include "selector.h"
#include "app_ui.h"
#include "display_backend.h"
#include "store.h"
#include "clock.h"
#include "platform.h"

LOG_MODULE_REGISTER(desk_hub);

int main(void)
{
	int ret = desk_hub_display_backend_init();

	if (ret < 0) {
		LOG_ERR("Display initialization failed: %d", ret);
		return ret;
	}

	ret = app_ui_init();
	if (ret < 0) {
		LOG_ERR("UI initialization failed: %d", ret);
		return ret;
	}
	ret = desk_hub_platform_storage_init();
	if (ret < 0) {
		LOG_ERR("Platform storage initialization failed: %d", ret);
		return ret;
	}
	ret = script_store_init();
	if (ret < 0) {
		LOG_ERR("App storage initialization failed: %d", ret);
		return ret;
	}
	ret = desk_hub_platform_start_services();
	if (ret < 0) {
		LOG_ERR("Platform services initialization failed: %d", ret);
		return ret;
	}
	desk_hub_clock_init();
	return desk_hub_selector_run();
}
