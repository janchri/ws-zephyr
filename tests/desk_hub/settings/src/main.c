/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/ztest.h>
#include "settings_state.h"

ZTEST(settings, test_navigation_skips_hidden_mode)
{
	struct settings_state state = {.selected = SETTINGS_WIFI, .mode_supported = true};

	settings_state_update(&state, DESK_HUB_EVENT_SHORT_LEFT);
	zassert_equal(state.selected, SETTINGS_VERSION);
	settings_state_update(&state, DESK_HUB_EVENT_SHORT_RIGHT);
	zassert_equal(state.selected, SETTINGS_WIFI);
	settings_state_update(&state, DESK_HUB_EVENT_SHORT_RIGHT);
	zassert_equal(state.selected, SETTINGS_STANDBY);
	settings_state_update(&state, DESK_HUB_EVENT_SHORT_RIGHT);
	zassert_equal(state.selected, SETTINGS_AUTO_STANDBY);
	settings_state_update(&state, DESK_HUB_EVENT_SHORT_RIGHT);
	zassert_equal(state.selected, SETTINGS_VERSION);
	settings_state_update(&state, DESK_HUB_EVENT_SHORT_RIGHT);
	zassert_equal(state.selected, SETTINGS_WIFI);

	settings_state_sync(&state, true, false);
	settings_state_update(&state, DESK_HUB_EVENT_SHORT_RIGHT);
	zassert_equal(state.selected, SETTINGS_MODE);
	settings_state_update(&state, DESK_HUB_EVENT_SHORT_RIGHT);
	zassert_equal(state.selected, SETTINGS_STANDBY);
	settings_state_update(&state, DESK_HUB_EVENT_SHORT_RIGHT);
	zassert_equal(state.selected, SETTINGS_AUTO_STANDBY);
	settings_state_update(&state, DESK_HUB_EVENT_SHORT_RIGHT);
	zassert_equal(state.selected, SETTINGS_VERSION);
	settings_state_update(&state, DESK_HUB_EVENT_SHORT_RIGHT);
	zassert_equal(state.selected, SETTINGS_WIFI);
}

ZTEST(settings, test_service_changes_repair_selection)
{
	struct settings_state state = {.selected = SETTINGS_MODE, .wifi_enabled = true};

	zassert_true(settings_state_sync(&state, false, false));
	zassert_equal(state.selected, SETTINGS_WIFI);
	zassert_false(settings_state_sync(&state, false, false));
	state.selected = SETTINGS_VERSION;
	settings_state_sync(&state, true, true);
	zassert_equal(state.selected, SETTINGS_VERSION);
	zassert_true(settings_state_sync(&state, true, false));
}

ZTEST(settings, test_commands_follow_service_state)
{
	struct settings_state state = {.selected = SETTINGS_WIFI, .mode_supported = true};

	zassert_equal(settings_state_update(&state, DESK_HUB_EVENT_SELECT),
		      SETTINGS_COMMAND_WIFI_ENABLE);
	/* A rejected command leaves the last observed state unchanged. */
	zassert_false(state.wifi_enabled);
	settings_state_sync(&state, true, false);
	zassert_equal(settings_state_update(&state, DESK_HUB_EVENT_SELECT),
		      SETTINGS_COMMAND_WIFI_DISABLE);
	state.selected = SETTINGS_MODE;
	zassert_equal(settings_state_update(&state, DESK_HUB_EVENT_SELECT),
		      SETTINGS_COMMAND_AP_ENABLE);
	settings_state_sync(&state, true, true);
	zassert_equal(settings_state_update(&state, DESK_HUB_EVENT_SELECT),
		      SETTINGS_COMMAND_STA_ENABLE);
	state.selected = SETTINGS_STANDBY;
	zassert_equal(settings_state_update(&state, DESK_HUB_EVENT_SELECT),
		      SETTINGS_COMMAND_ENTER_STANDBY);
	state.selected = SETTINGS_AUTO_STANDBY;
	zassert_equal(settings_state_update(&state, DESK_HUB_EVENT_SELECT),
		      SETTINGS_COMMAND_CYCLE_AUTO_STANDBY);
	state.selected = SETTINGS_VERSION;
	zassert_equal(settings_state_update(&state, DESK_HUB_EVENT_SELECT), SETTINGS_COMMAND_NONE);
	zassert_equal(settings_state_update(&state, DESK_HUB_EVENT_BACK), SETTINGS_COMMAND_NONE);
}

ZTEST(settings, test_auto_standby_cycle)
{
	zassert_equal(settings_next_auto_standby(0), 5);
	zassert_equal(settings_next_auto_standby(5), 15);
	zassert_equal(settings_next_auto_standby(15), 30);
	zassert_equal(settings_next_auto_standby(30), 60);
	zassert_equal(settings_next_auto_standby(60), 0);
}

ZTEST(settings, test_unsupported_mode_is_hidden)
{
	struct settings_state state = {.selected = SETTINGS_WIFI, .mode_supported = false};

	settings_state_sync(&state, true, false);
	settings_state_update(&state, DESK_HUB_EVENT_SHORT_RIGHT);
	zassert_equal(state.selected, SETTINGS_STANDBY);
	state.selected = SETTINGS_MODE;
	zassert_equal(settings_state_update(&state, DESK_HUB_EVENT_SELECT), SETTINGS_COMMAND_NONE);
}

ZTEST_SUITE(settings, NULL, NULL, NULL, NULL, NULL);
