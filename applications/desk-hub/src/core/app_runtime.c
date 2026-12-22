/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "app_runtime.h"
#include "app_ui.h"
#include "hub_config.h"
#include "script.h"
#include <errno.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/atomic.h>

LOG_MODULE_REGISTER(desk_hub_runtime);

static atomic_t last_activity_sec = ATOMIC_INIT(-1);
static atomic_t standby_active = ATOMIC_INIT(0);

void app_runtime_note_activity(void)
{
	atomic_set(&last_activity_sec, (atomic_val_t)(k_uptime_get() / 1000LL));
}

void app_runtime_set_in_standby(bool active)
{
	atomic_set(&standby_active, active ? 1 : 0);
}

size_t desk_hub_app_count(void)
{
	size_t count;

	STRUCT_SECTION_COUNT(desk_hub_app, &count);
	return count;
}

const struct desk_hub_app *desk_hub_app_at(size_t index)
{
	const struct desk_hub_app *app;

	if (index >= desk_hub_app_count()) {
		return NULL;
	}
	STRUCT_SECTION_GET(desk_hub_app, index, &app);
	return app;
}

int app_runtime_next_event_timeout(enum desk_hub_event *event, uint32_t max_wait_ms)
{
	uint32_t lv_wait = app_ui_process();
	int64_t now_sec = k_uptime_get() / 1000LL;
	if (atomic_get(&last_activity_sec) < 0) {
		atomic_set(&last_activity_sec, (atomic_val_t)now_sec);
	}
	if (script_launch_pending()) {
		*event = DESK_HUB_EVENT_BACK;
		return 0;
	}
	bool pressed = desk_hub_button_is_pressed(DESK_HUB_BUTTON_LEFT) ||
		       desk_hub_button_is_pressed(DESK_HUB_BUTTON_RIGHT);
	if (pressed) {
		atomic_set(&last_activity_sec, (atomic_val_t)now_sec);
	} else if (!atomic_get(&standby_active)) {
		int idle_min = hub_config_standby_idle_min();
		if (idle_min > 0 &&
		    (now_sec - (int64_t)atomic_get(&last_activity_sec)) >= (int64_t)idle_min * 60) {
			atomic_set(&last_activity_sec, (atomic_val_t)now_sec);
			script_request_launch(SCRIPT_LAUNCH_STANDBY);
			*event = DESK_HUB_EVENT_BACK;
			return 0;
		}
	}
	if (max_wait_ms == 0) {
		int ret = desk_hub_event_get(event, K_NO_WAIT);
		if (ret == 0) {
			app_runtime_note_activity();
		}
		return ret;
	}
	uint32_t cap = IS_ENABLED(CONFIG_BOARD_NATIVE_SIM) ? 50U : 100U;
	if (pressed) {
		cap = 10U;
	}
	uint32_t wait_ms = MIN(max_wait_ms, MIN(lv_wait, cap));
	if (wait_ms == 0) {
		wait_ms = 1U;
	}
	int ret = desk_hub_event_get(event, K_MSEC(wait_ms));
	if (ret == 0) {
		app_runtime_note_activity();
	}
	return ret;
}

int app_runtime_next_event(enum desk_hub_event *event)
{
	return app_runtime_next_event_timeout(event, 50U);
}

int app_runtime_run(const struct desk_hub_app *app)
{
	if (app == NULL || app->on_run == NULL) {
		return -EINVAL;
	}
	int64_t started = k_uptime_get();
	LOG_INF("app=%s lifecycle=start", app->name);
	app_ui_clear(false);
	int ret = 0;
	if (app->on_entry != NULL) {
		int64_t callback_started = k_uptime_get();
		LOG_INF("app=%s callback=on_entry phase=start", app->name);
		ret = app->on_entry();
		LOG_INF("app=%s callback=on_entry phase=done rc=%d duration_ms=%lld", app->name,
			ret, k_uptime_get() - callback_started);
	}

	if (ret == 0) {
		int64_t callback_started = k_uptime_get();
		LOG_INF("app=%s callback=on_run phase=start", app->name);
		ret = app->on_run();
		LOG_INF("app=%s callback=on_run phase=done rc=%d duration_ms=%lld", app->name, ret,
			k_uptime_get() - callback_started);
	} else {
		LOG_WRN("app=%s callback=on_run phase=skipped entry_rc=%d", app->name, ret);
	}
	if (app->on_exit != NULL) {
		int64_t callback_started = k_uptime_get();
		LOG_INF("app=%s callback=on_exit phase=start", app->name);
		app->on_exit();
		LOG_INF("app=%s callback=on_exit phase=done duration_ms=%lld", app->name,
			k_uptime_get() - callback_started);
	}
	app_ui_clear(false);
	LOG_INF("app=%s lifecycle=done rc=%d duration_ms=%lld", app->name, ret,
		k_uptime_get() - started);
	return ret;
}
