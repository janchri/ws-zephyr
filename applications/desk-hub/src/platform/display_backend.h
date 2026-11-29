/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_DISPLAY_BACKEND_H_
#define DESK_HUB_DISPLAY_BACKEND_H_

/** @brief Set pixel format, logical orientation and unblank. Return 0 or negative errno. */
int desk_hub_display_backend_init(void);

#endif /* DESK_HUB_DISPLAY_BACKEND_H_ */
