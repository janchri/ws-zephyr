/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_SELECTOR_H_
#define DESK_HUB_SELECTOR_H_

/**
 * @brief Run the menu and dispatch local selections and queued Lua launches.
 * @pre Call on the main thread after display, UI and slot storage initialization.
 * @note The selector runs for the lifetime of the device.
 */
int desk_hub_selector_run(void);

#endif /* DESK_HUB_SELECTOR_H_ */
