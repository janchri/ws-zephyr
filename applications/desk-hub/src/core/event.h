/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_EVENT_H_
#define DESK_HUB_EVENT_H_

#include <stdbool.h>

#include <zephyr/kernel.h>

/** @brief Logical navigation buttons on the device or emulator. */
enum desk_hub_button {
	DESK_HUB_BUTTON_LEFT,
	DESK_HUB_BUTTON_RIGHT,
};

/** Normalized gestures; a combined press suppresses individual button events. */
enum desk_hub_event {
	DESK_HUB_EVENT_SHORT_LEFT,
	DESK_HUB_EVENT_SHORT_RIGHT,
	DESK_HUB_EVENT_BACK,   /**< Both buttons held for 600 ms; emitted once. */
	DESK_HUB_EVENT_SELECT, /**< Short combined press, emitted on first release. */
};

/**
 * @brief Submit an emulator button press/release to Zephyr's input subsystem.
 *
 * @param button Button that changed state.
 * @param pressed True while held, false when released.
 */
void desk_hub_button_state(enum desk_hub_button button, bool pressed);

/** @brief Return whether a physical button is currently held. */
bool desk_hub_button_is_pressed(enum desk_hub_button button);

/**
 * @brief Wait for the next normalized button event.
 *
 * @param event Receives the event.
 * @param timeout Maximum wait duration.
 * @return 0 on success, or a negative errno value on timeout/error.
 */
int desk_hub_event_get(enum desk_hub_event *event, k_timeout_t timeout);

#endif /* DESK_HUB_EVENT_H_ */
