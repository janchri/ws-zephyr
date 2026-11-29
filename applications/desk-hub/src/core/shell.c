/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "event.h"

#include <errno.h>
#include <string.h>

#include <zephyr/devicetree.h>
#include <zephyr/kernel.h>
#include <zephyr/shell/shell.h>

#define BUTTONS_NODE     DT_NODELABEL(desk_hub_buttons)
#define BUTTON_HOLD_MS   DT_PROP(BUTTONS_NODE, long_delay_ms)
#define BUTTON_SETTLE_MS 10

static void press_both(void)
{
	desk_hub_button_state(DESK_HUB_BUTTON_LEFT, true);
	desk_hub_button_state(DESK_HUB_BUTTON_RIGHT, true);
}

static void release_both(void)
{
	desk_hub_button_state(DESK_HUB_BUTTON_LEFT, false);
	desk_hub_button_state(DESK_HUB_BUTTON_RIGHT, false);
}

static int cmd_nav(const struct shell *shell, size_t argc, char **argv)
{
	ARG_UNUSED(argc);

	if (!strcmp(argv[1], "left") || !strcmp(argv[1], "right")) {
		enum desk_hub_button button =
			!strcmp(argv[1], "left") ? DESK_HUB_BUTTON_LEFT : DESK_HUB_BUTTON_RIGHT;

		desk_hub_button_state(button, true);
		k_sleep(K_MSEC(BUTTON_SETTLE_MS));
		desk_hub_button_state(button, false);
	} else if (!strcmp(argv[1], "select")) {
		press_both();
		k_sleep(K_MSEC(BUTTON_SETTLE_MS));
		release_both();
	} else if (!strcmp(argv[1], "back")) {
		press_both();
		k_sleep(K_MSEC(BUTTON_HOLD_MS + BUTTON_SETTLE_MS));
		release_both();
	} else {
		shell_error(shell, "Use left, right, select, or back");
		return -EINVAL;
	}

	return 0;
}

SHELL_STATIC_SUBCMD_SET_CREATE(sub_hub,
			       SHELL_CMD_ARG(nav, NULL,
					     SHELL_HELP("Emit a Desk Hub navigation gesture",
							"<left|right|select|back>"),
					     cmd_nav, 2, 0),
			       SHELL_SUBCMD_SET_END);

SHELL_CMD_REGISTER(hub, &sub_hub, "Desk Hub navigation", NULL);
