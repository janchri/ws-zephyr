/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "display_backend.h"

#include <errno.h>
#include <lvgl.h>
#include <lvgl_display.h>

#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/display.h>
#include <zephyr/logging/log.h>

LOG_MODULE_REGISTER(desk_hub_display);

#define DISPLAY_NODE DT_CHOSEN(zephyr_display)

#if DT_NODE_HAS_COMPAT(DISPLAY_NODE, sitronix_st7306)
BUILD_ASSERT(IS_ENABLED(CONFIG_LV_Z_FULL_REFRESH), "ST7306 rotation needs full-frame rendering");

static void flush_rotated_mono(lv_display_t *display, const lv_area_t *area, uint8_t *px_map)
{
	struct lvgl_disp_data *data = lv_display_get_user_data(display);
	const size_t width = lv_display_get_horizontal_resolution(display);
	const size_t height = lv_display_get_vertical_resolution(display);
	const size_t stride = lv_draw_buf_width_to_stride(width, LV_COLOR_FORMAT_I1);
	const uint8_t *src = px_map + 8; /* Skip the I1 palette. */
	uint8_t *dst = data->mono_conv_buf;
	const bool msb_first = data->cap.screen_info & SCREEN_INFO_MONO_MSB_FIRST;
	struct display_buffer_descriptor desc = {
		.buf_size = width * height / 8,
		.width = height,
		.pitch = height,
		.height = width,
	};

	ARG_UNUSED(area);
	/* Swap axes and convert bit order in one pass for the panel's landscape scan order. */
	for (size_t y = 0; y < width; ++y) {
		uint8_t mask = 0x80U >> (y % 8);

		for (size_t x = 0; x < height; x += 8) {
			const uint8_t *column = src + x * stride + y / 8;
			uint8_t pixels = 0;

			for (size_t bit = 0; bit < 8; ++bit) {
				if (column[bit * stride] & mask) {
					pixels |= 1U << (msb_first ? 7 - bit : bit);
				}
			}
			*dst++ = pixels;
		}
	}
	int ret = display_write(data->display_dev, 0, 0, &desc, data->mono_conv_buf);

	if (ret < 0) {
		LOG_ERR("Display write failed: %d", ret);
	}
	lv_display_flush_ready(display);
}
#endif

int desk_hub_display_backend_init(void)
{
	const struct device *display = DEVICE_DT_GET(DISPLAY_NODE);
	int ret;

	if (!device_is_ready(display)) {
		return -ENODEV;
	}
	ret = display_set_pixel_format(display, PIXEL_FORMAT_MONO01);
	if (ret < 0) {
		return ret;
	}
	lv_display_t *lv_display = lv_display_get_default();
	if (lv_display == NULL) {
		return -ENODEV;
	}
#if DT_NODE_HAS_COMPAT(DISPLAY_NODE, sitronix_st7306)
	lv_display_set_rotation(lv_display, LV_DISPLAY_ROTATION_90);
	lv_display_set_flush_cb(lv_display, flush_rotated_mono);
#endif
	return display_blanking_off(display);
}
