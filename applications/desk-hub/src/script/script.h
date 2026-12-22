/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_SCRIPT_H_
#define DESK_HUB_SCRIPT_H_
#include <stddef.h>
#include <stdbool.h>
#include "store.h"

#define SCRIPT_LAUNCH_COMPANIONS SCRIPT_SLOTS
#define SCRIPT_LAUNCH_HOME       (SCRIPT_SLOTS + 1)
#define SCRIPT_LAUNCH_STANDBY    (SCRIPT_SLOTS + 2)
/**
 * @brief Load a slot snapshot and run its Lua callbacks on the UI thread.
 * @param slot Zero-based persistent slot number.
 * @return Zero on Back or relaunch, or negative errno on load or execution failure.
 * A Lua error stays on screen until Back or another launch.
 */
int script_run(unsigned slot);
/**
 * @brief Run an inline Lua snippet directly without using an app slot.
 * @param tag Short name for logs.
 * @param code NUL-terminated Lua source.
 * @return Zero on Back or relaunch, or negative errno on load or execution failure.
 */
int script_run_source(const char *tag, const char *code);
/**
 * @brief Launch the user-configured Lua standby app with hardware power-saving defaults.
 * @return Zero on wake or relaunch, or negative errno on load or execution failure.
 */
int script_run_standby(void);
/** @brief Queue a valid slot for the UI thread. The latest request wins. */
void script_request_launch(unsigned slot);
/** @brief Consume a requested app slot, or return -1. UI thread only. */
int script_take_launch(void);
/** @brief Peek the pending launch target without consuming it, or return -1. Thread safe. */
int script_peek_launch(void);
/** @brief Return whether a website launch is waiting. Thread safe. */
bool script_launch_pending(void);
/** @brief Copy the runtime status as NUL-terminated text when capacity is positive.
 *  Starting a new Lua state clears the previous error. Safe to call from HTTP handlers. */
void script_get_error(char *error, size_t capacity);
#endif
