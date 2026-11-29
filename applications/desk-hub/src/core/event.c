/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "event.h"

#include <zephyr/input/input.h>

K_MSGQ_DEFINE(button_events, sizeof(enum desk_hub_event), 8, 4);

#define BUTTONS_NODE DT_NODELABEL(desk_hub_buttons)
#define BOTH_BUTTONS (BIT(DESK_HUB_BUTTON_LEFT) | BIT(DESK_HUB_BUTTON_RIGHT))
#define HOLD_MS      DT_PROP(BUTTONS_NODE, long_delay_ms)

static struct k_spinlock button_lock;
static unsigned pressed_buttons;
static bool chord;
static bool chord_handled;
static int64_t chord_started;

static void emit(enum desk_hub_event event)
{
	(void)k_msgq_put(&button_events, &event, K_NO_WAIT);
}

static void hold_expired(struct k_timer *timer)
{
	ARG_UNUSED(timer);
	k_spinlock_key_t key = k_spin_lock(&button_lock);

	if (pressed_buttons == BOTH_BUTTONS && !chord_handled &&
	    k_uptime_get() - chord_started >= HOLD_MS) {
		chord_handled = true;
		emit(DESK_HUB_EVENT_BACK);
	}
	k_spin_unlock(&button_lock, key);
}

K_TIMER_DEFINE(hold_timer, hold_expired, NULL);

static void button_event(struct input_event *input, void *user_data)
{
	ARG_UNUSED(user_data);
	if (input->type != INPUT_EV_KEY || (input->value != 0 && input->value != 1)) {
		return;
	}

	unsigned bit;

	if (input->code == DT_PROP_BY_IDX(BUTTONS_NODE, input_codes, 0)) {
		bit = BIT(DESK_HUB_BUTTON_LEFT);
	} else if (input->code == DT_PROP_BY_IDX(BUTTONS_NODE, input_codes, 1)) {
		bit = BIT(DESK_HUB_BUTTON_RIGHT);
	} else {
		return;
	}
	k_spinlock_key_t key = k_spin_lock(&button_lock);

	if (input->value) {
		if (!(pressed_buttons & bit)) {
			pressed_buttons |= bit;
			if (pressed_buttons == BOTH_BUTTONS && !chord) {
				chord = true;
				chord_started = k_uptime_get();
				k_timer_start(&hold_timer, K_MSEC(HOLD_MS), K_NO_WAIT);
			}
		}
	} else if (pressed_buttons & bit) {
		if (pressed_buttons == BOTH_BUTTONS && !chord_handled) {
			/* Check elapsed time too, in case the timer callback was delayed. */
			emit(k_uptime_get() - chord_started >= HOLD_MS ? DESK_HUB_EVENT_BACK
								       : DESK_HUB_EVENT_SELECT);
			chord_handled = true;
		} else if (!chord) {
			emit(bit == BIT(DESK_HUB_BUTTON_LEFT) ? DESK_HUB_EVENT_SHORT_LEFT
							      : DESK_HUB_EVENT_SHORT_RIGHT);
		}
		pressed_buttons &= ~bit;
		k_timer_stop(&hold_timer);
		/* Swallow trailing releases/represses until the whole chord is released. */
		if (!pressed_buttons) {
			chord = false;
			chord_handled = false;
		}
	}
	k_spin_unlock(&button_lock, key);
}

INPUT_CALLBACK_DEFINE(NULL, button_event, NULL);

void desk_hub_button_state(enum desk_hub_button button, bool pressed)
{
	if (button != DESK_HUB_BUTTON_LEFT && button != DESK_HUB_BUTTON_RIGHT) {
		return;
	}
	(void)input_report_key(NULL,
			       button == DESK_HUB_BUTTON_LEFT
				       ? DT_PROP_BY_IDX(BUTTONS_NODE, input_codes, 0)
				       : DT_PROP_BY_IDX(BUTTONS_NODE, input_codes, 1),
			       pressed, true, K_NO_WAIT);
}

bool desk_hub_button_is_pressed(enum desk_hub_button button)
{
	if (button != DESK_HUB_BUTTON_LEFT && button != DESK_HUB_BUTTON_RIGHT) {
		return false;
	}

	k_spinlock_key_t key = k_spin_lock(&button_lock);
	bool pressed = (pressed_buttons & BIT(button)) != 0;
	k_spin_unlock(&button_lock, key);
	return pressed;
}

int desk_hub_event_get(enum desk_hub_event *event, k_timeout_t timeout)
{
	return k_msgq_get(&button_events, event, timeout);
}
