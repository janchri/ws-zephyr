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
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(desk_hub_display);

#define DISPLAY_NODE DT_CHOSEN(zephyr_display)

#if DT_NODE_HAS_COMPAT(DISPLAY_NODE, sitronix_st7306)
BUILD_ASSERT(IS_ENABLED(CONFIG_LV_Z_FULL_REFRESH) || IS_ENABLED(CONFIG_LV_Z_DIRECT_RENDERING),
	     "ST7306 rotation needs a full-frame VDB");

static bool dirty_valid;
static lv_area_t dirty_area;

static void flush_rotated_mono(lv_display_t *display, const lv_area_t *area, uint8_t *px_map)
{
	if (!dirty_valid) {
		dirty_area = *area;
		dirty_valid = true;
	} else {
		if (area->x1 < dirty_area.x1) {
			dirty_area.x1 = area->x1;
		}
		if (area->y1 < dirty_area.y1) {
			dirty_area.y1 = area->y1;
		}
		if (area->x2 > dirty_area.x2) {
			dirty_area.x2 = area->x2;
		}
		if (area->y2 > dirty_area.y2) {
			dirty_area.y2 = area->y2;
		}
	}

	if (!lv_display_flush_is_last(display)) {
		lv_display_flush_ready(display);
		return;
	}

	struct lvgl_disp_data *data = lv_display_get_user_data(display);
	const size_t width = lv_display_get_horizontal_resolution(display);
	const size_t height = lv_display_get_vertical_resolution(display);
	const size_t stride = lv_draw_buf_width_to_stride(width, LV_COLOR_FORMAT_I1);
	const uint8_t *src = px_map + 8; /* Skip the I1 palette. */
	uint8_t *dst = data->mono_conv_buf;
	const bool msb_first = data->cap.screen_info & SCREEN_INFO_MONO_MSB_FIRST;

	/* Clamp and align dirty bounds in rotated ST7306 coords:
	 * ST7306 X (= logical Y) requires 12-px alignment and 8-px block transpose -> 24 px.
	 * ST7306 Y (= logical X) requires 2-px alignment and 8-px block transpose -> 8 px.
	 */
	size_t rx1 = 0;
	size_t rx2 = height;
	size_t ry1 = 0;
	size_t ry2 = width;

	if ((width & 7U) == 0U && (height % 24U) == 0U && dirty_area.x1 <= dirty_area.x2 &&
	    dirty_area.y1 <= dirty_area.y2) {
		int32_t cy1 = CLAMP(dirty_area.y1, 0, (int32_t)height - 1);
		int32_t cy2 = CLAMP(dirty_area.y2, 0, (int32_t)height - 1);
		int32_t cx1 = CLAMP(dirty_area.x1, 0, (int32_t)width - 1);
		int32_t cx2 = CLAMP(dirty_area.x2, 0, (int32_t)width - 1);

		rx1 = ((size_t)cy1 / 24U) * 24U;
		rx2 = MIN(height, (((size_t)cy2 + 24U) / 24U) * 24U);
		ry1 = ((size_t)cx1 & ~7U);
		ry2 = MIN(width, (((size_t)cx2 + 8U) & ~7U));
	}
	dirty_valid = false;

	const size_t r_width = rx2 - rx1;
	const size_t r_height = ry2 - ry1;
	struct display_buffer_descriptor desc = {
		.buf_size = r_width * r_height / 8U,
		.width = r_width,
		.pitch = r_width,
		.height = r_height,
	};

	/* Swap axes and convert bit order in one pass via 8x8 bit-block transposes. */
	if ((r_width & 7U) == 0U && (r_height & 7U) == 0U) {
		const size_t dst_stride = r_width >> 3;
		const size_t y_blocks = r_height >> 3;
		const size_t yc0 = ry1 >> 3;
		const size_t xb0 = rx1 >> 3;

		for (size_t lyc = 0; lyc < y_blocks; ++lyc) {
			const size_t yc = yc0 + lyc;
			uint8_t *dst_base = dst + lyc * 8U * dst_stride;

			for (size_t lxb = 0; lxb < dst_stride; ++lxb) {
				const size_t xb = xb0 + lxb;
				const uint8_t *col = src + xb * 8U * stride + yc;
				uint32_t a;
				uint32_t b;

				if (msb_first) {
					a = ((uint32_t)col[0 * stride] << 24) |
					    ((uint32_t)col[1 * stride] << 16) |
					    ((uint32_t)col[2 * stride] << 8) |
					    (uint32_t)col[3 * stride];
					b = ((uint32_t)col[4 * stride] << 24) |
					    ((uint32_t)col[5 * stride] << 16) |
					    ((uint32_t)col[6 * stride] << 8) |
					    (uint32_t)col[7 * stride];
				} else {
					a = ((uint32_t)col[7 * stride] << 24) |
					    ((uint32_t)col[6 * stride] << 16) |
					    ((uint32_t)col[5 * stride] << 8) |
					    (uint32_t)col[4 * stride];
					b = ((uint32_t)col[3 * stride] << 24) |
					    ((uint32_t)col[2 * stride] << 16) |
					    ((uint32_t)col[1 * stride] << 8) |
					    (uint32_t)col[0 * stride];
				}

				uint32_t t = (a ^ (a >> 7)) & 0x00AA00AAU;

				a ^= t ^ (t << 7);
				t = (b ^ (b >> 7)) & 0x00AA00AAU;
				b ^= t ^ (t << 7);

				t = (a ^ (a >> 14)) & 0x0000CCCCU;
				a ^= t ^ (t << 14);
				t = (b ^ (b >> 14)) & 0x0000CCCCU;
				b ^= t ^ (t << 14);

				t = ((a << 4) ^ b) & 0xF0F0F0F0U;
				b ^= t;
				a ^= t >> 4;

				dst_base[0 * dst_stride + lxb] = (uint8_t)(a >> 24);
				dst_base[1 * dst_stride + lxb] = (uint8_t)(a >> 16);
				dst_base[2 * dst_stride + lxb] = (uint8_t)(a >> 8);
				dst_base[3 * dst_stride + lxb] = (uint8_t)a;
				dst_base[4 * dst_stride + lxb] = (uint8_t)(b >> 24);
				dst_base[5 * dst_stride + lxb] = (uint8_t)(b >> 16);
				dst_base[6 * dst_stride + lxb] = (uint8_t)(b >> 8);
				dst_base[7 * dst_stride + lxb] = (uint8_t)b;
			}
		}
	} else {
		for (size_t y = ry1; y < ry2; ++y) {
			uint8_t mask = 0x80U >> (y % 8);

			for (size_t x = rx1; x < rx2; x += 8) {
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
	}
	int ret = display_write(data->display_dev, rx1, ry1, &desc, data->mono_conv_buf);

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
