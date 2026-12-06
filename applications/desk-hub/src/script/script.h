/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_SCRIPT_H_
#define DESK_HUB_SCRIPT_H_
#include <stddef.h>
#include <stdbool.h>
#include "event.h"
#include "store.h"

#define SCRIPT_LAUNCH_COMPANIONS SCRIPT_SLOTS
#define SCRIPT_LAUNCH_HOME       (SCRIPT_SLOTS + 1)
/**
 * @brief Load a slot snapshot and run its Lua callbacks on the UI thread.
 * @param slot Zero-based persistent slot number.
 * @return Zero on Back or relaunch, or negative errno on load or execution failure.
 * A Lua error stays on screen until Back or another launch.
 */
int script_run(unsigned slot);
/**
 * @brief Run a built-in Lua template directly from /data/templates/ without using an app slot.
 * @param filename Safe template filename such as "companion_dashboard.lua".
 * @return Zero on Back or relaunch, or negative errno on load or execution failure.
 */
int script_run_template(const char *filename);
/**
 * @brief Run an installed avatar directly from /data/avatars/ without using an app slot.
 * @param name Avatar ID (without .lua extension).
 * @param calm_mode Pointer to current calm pacing flag; toggled on Select.
 * @param exit_event Output receiving the event that exited (BACK, SHORT_LEFT, SHORT_RIGHT).
 * @return Zero on clean exit or negative errno on load or execution failure.
 */
int script_run_avatar(const char *name, bool *calm_mode, enum desk_hub_event *exit_event);
/** @brief Queue a valid slot for the UI thread. The latest request wins. */
void script_request_launch(unsigned slot);
/** @brief Consume a requested app slot, or return -1. UI thread only. */
int script_take_launch(void);
/** @brief Return whether a website launch is waiting. Thread safe. */
bool script_launch_pending(void);
/** @brief Copy the runtime status as NUL-terminated text when capacity is positive.
 *  Starting a new Lua state clears the previous error. Safe to call from HTTP handlers. */
void script_get_error(char *error, size_t capacity);
#endif
