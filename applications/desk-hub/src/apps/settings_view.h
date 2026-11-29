/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_SETTINGS_VIEW_H_
#define DESK_HUB_SETTINGS_VIEW_H_

#include "settings_state.h"

/** @brief Create Settings widgets on the UI thread; return 0 or negative errno. */
int settings_view_create(void);
/** @brief Render a state snapshot on the UI thread without accessing services. */
void settings_view_render(const struct settings_state *state);

#endif
