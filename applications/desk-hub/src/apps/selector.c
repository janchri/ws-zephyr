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

#define STANDBY_RESUME_MENU (-1)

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
		app_ui_text(8, 8, "STORAGE UNAVAILABLE - PROVISION LITTLEFS", 1, true);
	}
	if (menu->total > 1) {
		app_ui_rect(4, 116, peek - 8, 96, true);
		app_ui_rect(width - peek + 4, 116, peek - 8, 96, true);
	}
	app_ui_fill_rect(inset, 100, width - 2 * inset, 128, true);
	app_ui_text_center_at(width / 2, 153, name, 2, false);
}

static int system_app_resume_id(const struct desk_hub_app *app)
{
	if (!app || !app->name) {
		return STANDBY_RESUME_MENU;
	}
	if (!strcmp(app->name, "HOME")) {
		return SCRIPT_LAUNCH_HOME;
	}
	if (!strcmp(app->name, "COMPANIONS")) {
		return SCRIPT_LAUNCH_COMPANIONS;
	}
	return STANDBY_RESUME_MENU;
}

static void record_interrupted_screen(int running_screen, int *last_active_screen)
{
	*last_active_screen = script_peek_launch() == SCRIPT_LAUNCH_STANDBY ? running_screen
									    : STANDBY_RESUME_MENU;
}

static void run_named_system_app(const char *target, int *last_active_screen)
{
	for (size_t i = 0; i < desk_hub_app_count(); ++i) {
		const struct desk_hub_app *app = desk_hub_app_at(i);
		if (app && !strcmp(app->name, target)) {
			int running = system_app_resume_id(app);
			app_runtime_run(app);
			record_interrupted_screen(running, last_active_screen);
			return;
		}
	}
}

int desk_hub_selector_run(void)
{
	struct menu menu = {0};
	bool redraw = true;
	int last_active_screen = STANDBY_RESUME_MENU;

	refresh_menu(&menu);
	int deep_resume = STANDBY_RESUME_MENU;
	if (desk_hub_platform_take_standby_resume(&deep_resume)) {
		if (deep_resume >= 0 && !script_launch_pending()) {
			script_request_launch((unsigned)deep_resume);
		}
	} else if (script_store_available()) {
		struct hub_config cfg;
		hub_config_get(&cfg);
		if (cfg.auto_home && !script_launch_pending()) {
			run_named_system_app("HOME", &last_active_screen);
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
		if (launch == SCRIPT_LAUNCH_STANDBY) {
			int resume = last_active_screen;
			desk_hub_platform_set_standby_resume(resume);
			(void)script_run_standby();
			app_runtime_note_activity();
			last_active_screen = STANDBY_RESUME_MENU;
			if (!script_launch_pending() && resume >= 0) {
				script_request_launch((unsigned)resume);
			}
			redraw = true;
			continue;
		}
		if (launch == SCRIPT_LAUNCH_HOME) {
			run_named_system_app("HOME", &last_active_screen);
			redraw = true;
			continue;
		}
		if (launch == SCRIPT_LAUNCH_COMPANIONS) {
			run_named_system_app("COMPANIONS", &last_active_screen);
			redraw = true;
			continue;
		}
		if (launch >= 0) {
			script_run(launch);
			record_interrupted_screen(launch, &last_active_screen);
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
				unsigned slot = menu.slots[menu.selected];
				script_run(slot);
				record_interrupted_screen((int)slot, &last_active_screen);
			} else {
				const struct desk_hub_app *app =
					desk_hub_app_at(menu.selected - menu.scripts);
				int running = system_app_resume_id(app);
				app_runtime_run(app);
				record_interrupted_screen(running, &last_active_screen);
			}
			break;
		default:
			continue;
		}
		redraw = true;
	}
}
