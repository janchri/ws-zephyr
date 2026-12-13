/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "settings_view.h"
#include "app_ui.h"
#include "platform.h"

#include <errno.h>
#include <string.h>
#include <zephyr/app_version.h>

static lv_obj_t *root;
struct settings_row {
	lv_obj_t *box;
	lv_obj_t *title;
	lv_obj_t *value;
};

static struct settings_row wifi, mode, version;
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
	highlight(&version, state->selected == SETTINGS_VERSION);
	lv_obj_set_hidden(mode.box, !show_mode);
	lv_obj_set_pos(version.box, 14, show_mode ? 142 : 85);
	set_label(wifi.value, enabled ? "ON" : "OFF");
	set_label(mode.value, state->ap_enabled ? "AP" : "STA");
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
	int width = app_ui_width();
	row->box = lv_obj_create(root);
	if (!row->box) {
		return -ENOMEM;
	}
	lv_obj_remove_style_all(row->box);
	lv_obj_set_pos(row->box, x, y);
	lv_obj_set_size(row->box, width - x - 14, large ? 54 : 46);
	lv_obj_set_style_bg_opa(row->box, LV_OPA_COVER, 0);
	lv_obj_set_style_border_width(row->box, large ? 2 : 1, 0);
	lv_obj_set_style_border_color(row->box, lv_color_black(), 0);
	lv_obj_set_style_radius(row->box, large ? 7 : 6, 0);
	lv_obj_set_scrollable(row->box, false);
	row->title = row_label(row->box, title, large ? 10 : 9, large ? 5 : 8);
	row->value = row_label(row->box, value, width - (large ? 92 : 96), large ? 13 : 11);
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
	if (create_row(&wifi, desk_hub_platform_network_label(), "", 14, 24, true) ||
	    create_row(&mode, "WI-FI MODE", "", 28, 85, false) ||
	    create_row(&version, "VERSION", APP_VERSION_STRING, 14, 85, false)) {
		return -ENOMEM;
	}
	status_label = lv_label_create(root);
	info_label = lv_label_create(root);
	battery_label = lv_label_create(root);
	if (!status_label || !info_label || !battery_label) {
		return -ENOMEM;
	}
	lv_obj_set_pos(status_label, 14, 204);
	lv_obj_set_width(status_label, app_ui_width() - 28);
	lv_obj_set_style_text_font(status_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(status_label, lv_color_black(), 0);
	lv_label_set_text(status_label, "");
	lv_obj_set_pos(info_label, 14, 226);
	lv_obj_set_width(info_label, app_ui_width() - 28);
	lv_obj_set_style_text_font(info_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(info_label, lv_color_black(), 0);
	lv_label_set_text(info_label, "");
	lv_obj_set_pos(battery_label, 14, 248);
	lv_obj_set_width(battery_label, app_ui_width() - 28);
	lv_obj_set_style_text_font(battery_label, &lv_font_montserrat_14, 0);
	lv_obj_set_style_text_color(battery_label, lv_color_black(), 0);
	lv_label_set_text(battery_label, "");

	return 0;
}
