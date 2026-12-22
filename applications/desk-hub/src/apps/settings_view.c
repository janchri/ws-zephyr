/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "settings_view.h"
#include "app_ui.h"
#include "platform.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/app_version.h>

static lv_obj_t *root;
struct settings_row {
	lv_obj_t *box;
	lv_obj_t *title;
	lv_obj_t *value;
};

static struct settings_row wifi, mode, standby, auto_standby, version;
static lv_obj_t *status_label;
static lv_obj_t *info_label;
static lv_obj_t *battery_label;

static void set_label(lv_obj_t *label, const char *text)
{
	if (label != NULL && strcmp(lv_label_get_text(label), text) != 0) {
		lv_label_set_text(label, text);
	}
}

static void highlight(struct settings_row *row, bool active)
{
	lv_color_t text = active ? lv_color_white() : lv_color_black();
	lv_obj_set_style_bg_color(row->box, active ? lv_color_black() : lv_color_white(), 0);
	lv_obj_set_style_text_color(row->title, text, 0);
	lv_obj_set_style_text_color(row->value, text, 0);
}

void settings_view_render(const struct settings_state *state)
{
	bool enabled = state->wifi_enabled;
	bool show_mode = enabled && state->mode_supported;

	highlight(&wifi, state->selected == SETTINGS_WIFI);
	highlight(&mode, show_mode && state->selected == SETTINGS_MODE);
	highlight(&standby, state->selected == SETTINGS_STANDBY);
	highlight(&auto_standby, state->selected == SETTINGS_AUTO_STANDBY);
	highlight(&version, state->selected == SETTINGS_VERSION);
	lv_obj_set_hidden(mode.box, !show_mode);
	lv_obj_set_pos(standby.box, 14, show_mode ? 90 : 51);
	lv_obj_set_pos(auto_standby.box, 14, show_mode ? 129 : 90);
	lv_obj_set_pos(version.box, 14, show_mode ? 168 : 129);
	set_label(wifi.value, enabled ? "ON" : "OFF");
	set_label(mode.value, state->ap_enabled ? "AP" : "STA");
	char idle_buf[16];
	if (state->auto_standby_min > 0) {
		snprintf(idle_buf, sizeof(idle_buf), "%d MIN", state->auto_standby_min);
	} else {
		snprintf(idle_buf, sizeof(idle_buf), "OFF");
	}
	set_label(auto_standby.value, idle_buf);
	set_label(status_label, state->status_line);
	set_label(info_label, state->info_line);
	set_label(battery_label, state->battery_line);
}

static lv_obj_t *row_label(lv_obj_t *parent, const char *text, int x, int y)
{
	lv_obj_t *label = lv_label_create(parent);
	if (label) {
		lv_label_set_text(label, text);
		lv_obj_set_pos(label, x, y);
		lv_obj_set_style_text_font(label, &lv_font_montserrat_18, 0);
	}
	return label;
}

static int create_row(struct settings_row *row, const char *title, const char *value, int x, int y,
		      bool large)
{
	int box_w = app_ui_width() - x - 14;
	row->box = lv_obj_create(root);
	if (!row->box) {
		return -ENOMEM;
	}
	lv_obj_remove_style_all(row->box);
	lv_obj_set_pos(row->box, x, y);
	lv_obj_set_size(row->box, box_w, large ? 38 : 34);
	lv_obj_set_style_bg_opa(row->box, LV_OPA_COVER, 0);
	lv_obj_set_style_border_width(row->box, large ? 2 : 1, 0);
	lv_obj_set_style_border_color(row->box, lv_color_black(), 0);
	lv_obj_set_style_radius(row->box, large ? 7 : 6, 0);
	lv_obj_set_scrollable(row->box, false);
	row->title = row_label(row->box, title, large ? 10 : 9, large ? 8 : 6);
	row->value = row_label(row->box, value, box_w - 110, large ? 8 : 6);
	if (row->value) {
		lv_obj_set_width(row->value, 100);
		lv_obj_set_style_text_align(row->value, LV_TEXT_ALIGN_RIGHT, 0);
	}
	return row->title && row->value ? 0 : -ENOMEM;
}

int settings_view_create(void)
{
	root = lv_obj_create(app_ui_root());
	if (root == NULL) {
		return -ENOMEM;
	}
	lv_obj_remove_style_all(root);
	lv_obj_set_size(root, app_ui_width(), app_ui_height());
	lv_obj_set_style_bg_color(root, lv_color_white(), 0);
	lv_obj_set_style_bg_opa(root, LV_OPA_COVER, 0);
	lv_obj_set_scrollable(root, false);
	if (create_row(&wifi, desk_hub_platform_network_label(), "", 14, 8, true) ||
	    create_row(&mode, "WI-FI MODE", "", 28, 51, false) ||
	    create_row(&standby, "STANDBY", "ENTER", 14, 51, false) ||
	    create_row(&auto_standby, "AUTO STANDBY", "OFF", 14, 90, false) ||
	    create_row(&version, "VERSION", APP_VERSION_STRING, 14, 129, false)) {
		return -ENOMEM;
	}
	status_label = lv_label_create(root);
	info_label = lv_label_create(root);
	battery_label = lv_label_create(root);
	if (!status_label || !info_label || !battery_label) {
		return -ENOMEM;
	}
	lv_obj_set_pos(status_label, 14, 214);
	lv_obj_set_width(status_label, app_ui_width() - 28);
	lv_obj_set_style_text_font(status_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(status_label, lv_color_black(), 0);
	lv_label_set_text(status_label, "");
	lv_obj_set_pos(info_label, 14, 234);
	lv_obj_set_width(info_label, app_ui_width() - 28);
	lv_obj_set_style_text_font(info_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(info_label, lv_color_black(), 0);
	lv_label_set_text(info_label, "");
	lv_obj_set_pos(battery_label, 14, 254);
	lv_obj_set_width(battery_label, app_ui_width() - 28);
	lv_obj_set_style_text_font(battery_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(battery_label, lv_color_black(), 0);
	lv_label_set_text(battery_label, "");

	return 0;
}
