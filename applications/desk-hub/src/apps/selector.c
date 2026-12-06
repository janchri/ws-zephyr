/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "selector.h"
#include "app_runtime.h"
#include "app_ui.h"
#include "hub_config.h"
#include "script.h"
#include "store.h"
#include "platform.h"
#include <string.h>

/* Occupied Lua slots come first, followed by linker-registered system apps. */
struct menu {
	struct script_slot_info info[SCRIPT_SLOTS];
	unsigned slots[SCRIPT_SLOTS];
	size_t scripts;
	size_t total;
	size_t selected;
	unsigned revision;
};

static void refresh_menu(struct menu *menu)
{
	menu->revision = script_store_list(menu->info);
	menu->scripts = 0;
	for (unsigned i = 0; i < SCRIPT_SLOTS; ++i) {
		if (menu->info[i].used) {
			menu->slots[menu->scripts++] = i;
		}
	}
	menu->total = menu->scripts + desk_hub_app_count();
	if (menu->selected >= menu->total) {
		menu->selected = 0;
	}
}

static void draw_menu(const struct menu *menu)
{
	if (menu->total == 0) {
		app_ui_clear(true);
		app_ui_text(16, 32, "YOUR APPS START HERE", 3, false);
		app_ui_text(16, 100, "Open the Desk Hub website\nto create your first Lua app.", 2,
			    false);
		app_ui_text(16, 190, desk_hub_platform_setup_hint(), 2, false);
		return;
	}

	const int width = app_ui_width();
	const int peek = MIN(72, width / 4);
	const int inset = peek + 10;
	const char *name = menu->selected < menu->scripts
				   ? menu->info[menu->slots[menu->selected]].name
				   : desk_hub_app_at(menu->selected - menu->scripts)->name;

	app_ui_clear(false);
	if (!script_store_available()) {
		app_ui_text(8, 8, "APP CARD UNAVAILABLE - RESTART AFTER INSERT", 1, true);
	}
	if (menu->total > 1) {
		app_ui_rect(4, 116, peek - 8, 96, true);
		app_ui_rect(width - peek + 4, 116, peek - 8, 96, true);
	}
	app_ui_fill_rect(inset, 100, width - 2 * inset, 128, true);
	app_ui_text_center_at(width / 2, 153, name, 2, false);
}

static void run_named_system_app(const char *target)
{
	for (size_t i = 0; i < desk_hub_app_count(); ++i) {
		const struct desk_hub_app *app = desk_hub_app_at(i);
		if (app && !strcmp(app->name, target)) {
			app_runtime_run(app);
			return;
		}
	}
}

int desk_hub_selector_run(void)
{
	struct menu menu = {0};
	bool redraw = true;

	refresh_menu(&menu);
	if (script_store_available()) {
		struct hub_config cfg;
		hub_config_get(&cfg);
		if (cfg.auto_home && !script_launch_pending()) {
			run_named_system_app("HOME");
		}
	}
	while (true) {
		if (menu.revision != script_store_revision()) {
			refresh_menu(&menu);
			redraw = true;
		}
		if (redraw) {
			draw_menu(&menu);
			redraw = false;
		}
		int launch = script_take_launch();
		if (launch == SCRIPT_LAUNCH_HOME) {
			run_named_system_app("HOME");
			redraw = true;
			continue;
		}
		if (launch == SCRIPT_LAUNCH_COMPANIONS) {
			run_named_system_app("COMPANIONS");
			redraw = true;
			continue;
		}
		if (launch >= 0) {
			script_run(launch);
			redraw = true;
			continue;
		}

		enum desk_hub_event event;
		if (app_runtime_next_event(&event) || menu.total == 0) {
			continue;
		}
		switch (event) {
		case DESK_HUB_EVENT_SHORT_LEFT:
			menu.selected = menu.selected ? menu.selected - 1 : menu.total - 1;
			break;
		case DESK_HUB_EVENT_SHORT_RIGHT:
			menu.selected = (menu.selected + 1) % menu.total;
			break;
		case DESK_HUB_EVENT_SELECT:
			if (menu.selected < menu.scripts) {
				script_run(menu.slots[menu.selected]);
			} else {
				app_runtime_run(desk_hub_app_at(menu.selected - menu.scripts));
			}
			break;
		default:
			continue;
		}
		redraw = true;
	}
}
