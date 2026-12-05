/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "app_registry.h"
#include "app_runtime.h"
#include "app_ui.h"
#include "avatar_store.h"
#include "script.h"

#include <string.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(desk_hub_companions);

static int show_empty_state(void)
{
	app_ui_clear(true);
	app_ui_text(16, 40, "NO COMPANIONS FOUND", 3, false);
	app_ui_text(16, 100, "Provision /data/avatars/\nwith companion Lua files.", 2, false);
	app_ui_text(16, 220, "Hold Left+Right to return", 1, false);
	while (true) {
		enum desk_hub_event event;
		if (app_runtime_next_event(&event) == 0 && event == DESK_HUB_EVENT_BACK) {
			return 0;
		}
	}
}

static int companions_run(void)
{
	char names[AVATAR_LIST_MAX][AVATAR_NAME_MAX];
	size_t count = avatar_store_list(names, ARRAY_SIZE(names));
	if (count == 0) {
		return show_empty_state();
	}

	char active[AVATAR_NAME_MAX] = {0};
	size_t index = 0;
	if (avatar_store_get_active(active, sizeof(active)) == 0) {
		for (size_t i = 0; i < count; ++i) {
			if (!strcmp(names[i], active)) {
				index = i;
				break;
			}
		}
	}

	bool calm = avatar_store_get_calm();
	while (true) {
		enum desk_hub_event exit_event = DESK_HUB_EVENT_BACK;
		int ret = script_run_avatar(names[index], &calm, &exit_event);
		if (ret != 0 || exit_event == DESK_HUB_EVENT_BACK) {
			return ret;
		}
		if (exit_event == DESK_HUB_EVENT_SHORT_LEFT) {
			index = index ? index - 1 : count - 1;
		} else if (exit_event == DESK_HUB_EVENT_SHORT_RIGHT) {
			index = (index + 1) % count;
		}
		(void)avatar_store_set_active(names[index]);
	}
}

DESK_HUB_APP_REGISTER(app_c_companions, "COMPANIONS", companions_run);
