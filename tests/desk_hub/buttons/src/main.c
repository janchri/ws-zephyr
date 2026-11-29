/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <zephyr/ztest.h>
#include "event.h"

static void expect(enum desk_hub_event expected)
{
	enum desk_hub_event event;

	zassert_ok(desk_hub_event_get(&event, K_MSEC(50)));
	zassert_equal(event, expected);
}

static void quiet(void)
{
	enum desk_hub_event event;

	zassert_not_equal(desk_hub_event_get(&event, K_MSEC(20)), 0);
}

ZTEST(buttons, test_single_buttons)
{
	for (int button = DESK_HUB_BUTTON_LEFT; button <= DESK_HUB_BUTTON_RIGHT; ++button) {
		desk_hub_button_state(button, true);
		quiet();
		desk_hub_button_state(button, false);
		expect(button == DESK_HUB_BUTTON_LEFT ? DESK_HUB_EVENT_SHORT_LEFT
						      : DESK_HUB_EVENT_SHORT_RIGHT);
		quiet();
	}
}

ZTEST(buttons, test_short_chord_orders)
{
	for (int first = 0; first < 2; ++first) {
		for (int released = 0; released < 2; ++released) {
			desk_hub_button_state(first, true);
			quiet();
			desk_hub_button_state(1 - first, true);
			quiet();
			desk_hub_button_state(released, false);
			expect(DESK_HUB_EVENT_SELECT);
			desk_hub_button_state(1 - released, false);
			quiet();
		}
	}
}

ZTEST(buttons, test_hold_chord)
{
	desk_hub_button_state(DESK_HUB_BUTTON_RIGHT, true);
	desk_hub_button_state(DESK_HUB_BUTTON_LEFT, true);
	k_sleep(K_MSEC(650));
	expect(DESK_HUB_EVENT_BACK);
	k_sleep(K_MSEC(650));
	quiet();
	desk_hub_button_state(DESK_HUB_BUTTON_LEFT, false);
	desk_hub_button_state(DESK_HUB_BUTTON_RIGHT, false);
	quiet();
}

ZTEST(buttons, test_single_hold_does_not_go_back)
{
	desk_hub_button_state(DESK_HUB_BUTTON_LEFT, true);
	k_sleep(K_MSEC(650));
	quiet();
	desk_hub_button_state(DESK_HUB_BUTTON_LEFT, false);
	expect(DESK_HUB_EVENT_SHORT_LEFT);
}

ZTEST(buttons, test_trailing_repress_is_swallowed)
{
	desk_hub_button_state(DESK_HUB_BUTTON_LEFT, true);
	desk_hub_button_state(DESK_HUB_BUTTON_RIGHT, true);
	desk_hub_button_state(DESK_HUB_BUTTON_LEFT, false);
	expect(DESK_HUB_EVENT_SELECT);
	desk_hub_button_state(DESK_HUB_BUTTON_LEFT, true);
	desk_hub_button_state(DESK_HUB_BUTTON_RIGHT, false);
	desk_hub_button_state(DESK_HUB_BUTTON_LEFT, false);
	quiet();
}

ZTEST_SUITE(buttons, NULL, NULL, NULL, NULL, NULL);
