/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Include Espressif HAL headers before Zephyr headers to avoid BIT() macro clashes. */
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_attr.h>
#include <esp_private/esp_clk.h>
#include <esp_sleep.h>
#include <esp_timer.h>
#include <esp_wifi.h>
#include <soc/rtc.h>

#include "platform.h"
#include "battery.h"
#include "clock.h"

#include <errno.h>
#include <time.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/mipi_dbi.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/clock.h>
#include <zephyr/sys/poweroff.h>

LOG_MODULE_REGISTER(desk_hub_platform);

#define ST730X_CMD_HPM     0x38
#define ST730X_CMD_LPM     0x39
#define STANDBY_RTC_MAGIC  0x44485342U /* "DHSB" */
#define DISPLAY_NODE       DT_CHOSEN(zephyr_display)
#define MIPI_DBI_NODE      DT_PARENT(DISPLAY_NODE)
#define ST7306_RST_GPIO    41 /* gpio1 pin 9 on Waveshare ESP32-S3-RLCD-4.2 */
#define ST7306_CS_GPIO     40 /* gpio1 pin 8 on Waveshare ESP32-S3-RLCD-4.2 */
#define AUDIO_PA_CTRL_GPIO 46 /* gpio1 pin 14: audio amplifier enable (active-high) */
#define ES8311_I2C_ADDR    0x18
#define ES7210_I2C_ADDR    0x40
#define SHTC3_I2C_ADDR     0x70

static const struct gpio_dt_spec wake_buttons[] = {
	GPIO_DT_SPEC_GET(DT_ALIAS(sw0), gpios),
	GPIO_DT_SPEC_GET(DT_ALIAS(sw1), gpios),
};

/* Non-wakeup RTC GPIOs to isolate during Deep Sleep (SPI2, I2C0, I2S0, ADC, SDHC). */
static const gpio_num_t standby_isolate_rtc_pins[] = {
	GPIO_NUM_4,  GPIO_NUM_5,  GPIO_NUM_8,  GPIO_NUM_9,  GPIO_NUM_10, GPIO_NUM_11,
	GPIO_NUM_12, GPIO_NUM_13, GPIO_NUM_14, GPIO_NUM_15, GPIO_NUM_16, GPIO_NUM_21,
};

#if defined(CONFIG_POWEROFF)
/* Release deep-sleep GPIO/RTCIO holds before ST7306/SPI2/ADC drivers initialize. */
static int release_standby_holds(void)
{
	gpio_deep_sleep_hold_dis();
	gpio_hold_dis((gpio_num_t)ST7306_RST_GPIO);
	gpio_hold_dis((gpio_num_t)ST7306_CS_GPIO);
	gpio_hold_dis((gpio_num_t)AUDIO_PA_CTRL_GPIO);
	for (size_t i = 0; i < ARRAY_SIZE(standby_isolate_rtc_pins); ++i) {
		rtc_gpio_hold_dis(standby_isolate_rtc_pins[i]);
		rtc_gpio_deinit(standby_isolate_rtc_pins[i]);
	}
	return 0;
}
SYS_INIT(release_standby_holds, POST_KERNEL, 50);
#endif

static bool display_in_lpm;
static int standby_resume_target = -1;
static int pending_resume_target = -1;
static bool has_pending_resume;

struct standby_rtc_state {
	uint32_t magic;
	int32_t resume_target;
	int64_t epoch_sec;
	uint64_t rtc_ticks;
};

static RTC_NOINIT_ATTR struct standby_rtc_state rtc_standby;

static void send_display_cmd(uint8_t cmd)
{
#if DT_NODE_HAS_STATUS_OKAY(MIPI_DBI_NODE) && DT_NODE_HAS_STATUS_OKAY(DISPLAY_NODE)
	const struct device *mipi = DEVICE_DT_GET(MIPI_DBI_NODE);
	if (!device_is_ready(mipi)) {
		return;
	}
	const struct mipi_dbi_config cfg =
		MIPI_DBI_CONFIG_DT(DISPLAY_NODE, SPI_WORD_SET(8) | SPI_OP_MODE_CONTROLLER, 0);
	int err = mipi_dbi_command_write(mipi, &cfg, cmd, NULL, 0);
	if (err == 0) {
		(void)mipi_dbi_release(mipi, &cfg);
	}
#else
	ARG_UNUSED(cmd);
#endif
}

static void enter_display_lpm(void)
{
	if (!display_in_lpm) {
		send_display_cmd(ST730X_CMD_LPM);
		display_in_lpm = true;
	}
}

static void exit_display_lpm(void)
{
	if (display_in_lpm) {
		send_display_cmd(ST730X_CMD_HPM);
		display_in_lpm = false;
	}
}

static void wait_wake_buttons_released(int timeout_ms)
{
	for (int waited = 0; waited < timeout_ms; waited += 20) {
		bool any_pressed = false;
		for (size_t i = 0; i < ARRAY_SIZE(wake_buttons); ++i) {
			if (gpio_is_ready_dt(&wake_buttons[i]) &&
			    gpio_pin_get_dt(&wake_buttons[i]) > 0) {
				any_pressed = true;
			}
		}
		if (!any_pressed) {
			break;
		}
		k_msleep(20);
	}
}

static void shutdown_unused_peripherals(void)
{
	/* Keep onboard speaker amplifier shut down in all modes. */
	const struct device *gpio1 = DEVICE_DT_GET(DT_NODELABEL(gpio1));
	if (device_is_ready(gpio1)) {
		(void)gpio_pin_configure(gpio1, AUDIO_PA_CTRL_GPIO - 32, GPIO_OUTPUT_LOW);
	}

#if DT_NODE_HAS_STATUS_OKAY(DT_NODELABEL(i2c0))
	const struct device *i2c = DEVICE_DT_GET(DT_NODELABEL(i2c0));
	if (!device_is_ready(i2c)) {
		return;
	}

	/* ES8311 mono audio codec (0x18): power down analog blocks, DAC, output, and clocks. */
	static const uint8_t es8311_pd[][2] = {
		{0x32, 0x00}, /* Mute DAC volume */
		{0x13, 0x00}, /* Disable output driver */
		{0x12, 0x02}, /* Power down DAC */
		{0x0E, 0x6A}, /* Power down PGA and ADC modulator */
		{0x0D, 0xFC}, /* Power down analog bias, VMID, and references */
		{0x01, 0x00}, /* Disable internal clocks */
		{0x00, 0x1F}, /* Chip standby / CSM power down */
	};
	bool es8311_ok = true;
	for (size_t i = 0; i < ARRAY_SIZE(es8311_pd); ++i) {
		if (i2c_write(i2c, es8311_pd[i], 2, ES8311_I2C_ADDR) != 0) {
			es8311_ok = false;
			break;
		}
	}

	/* ES7210 quad-mic ADC (0x40): power down mic bias, ADCs, analog, DLL, and clocks. */
	static const uint8_t es7210_pd[][2] = {
		{0x47, 0x08}, /* MIC1 low-power/off */
		{0x48, 0x08}, /* MIC2 low-power/off */
		{0x49, 0x08}, /* MIC3 low-power/off */
		{0x4A, 0x08}, /* MIC4 low-power/off */
		{0x4B, 0xFF}, /* Power down MIC1-4 & ADC1-4 */
		{0x4C, 0xFF}, /* Power down MIC bias */
		{0x06, 0x07}, /* Analog, digital, and DLL power down */
		{0x01, 0x00}, /* Disable internal clocks */
	};
	bool es7210_ok = true;
	for (size_t i = 0; i < ARRAY_SIZE(es7210_pd); ++i) {
		if (i2c_write(i2c, es7210_pd[i], 2, ES7210_I2C_ADDR) != 0) {
			es7210_ok = false;
			break;
		}
	}

	/* SHTC3 sensor (0x70): enter 0.3 uA sleep mode. */
	static const uint8_t shtc3_sleep[2] = {0xB0, 0x98};
	bool shtc3_ok = i2c_write(i2c, shtc3_sleep, sizeof(shtc3_sleep), SHTC3_I2C_ADDR) == 0;

	LOG_INF("Unused I2C peripherals powered down (ES8311=%s ES7210=%s SHTC3=%s)",
		es8311_ok ? "ok" : "n/a", es7210_ok ? "ok" : "n/a", shtc3_ok ? "ok" : "n/a");
#endif
}

int desk_hub_platform_storage_init(void)
{
	return 0;
}

int desk_hub_platform_start_services(void)
{
	shutdown_unused_peripherals();
#if defined(CONFIG_POWEROFF)
	uint32_t causes = esp_sleep_get_wakeup_causes();
	if (causes & BIT(ESP_SLEEP_WAKEUP_EXT1)) {
		uint64_t mask = esp_sleep_get_ext1_wakeup_status();
		int pin = mask ? (__builtin_ffsll(mask) - 1) : -1;
		LOG_INF("Woke from deep sleep standby via GPIO%d", pin);
		if (rtc_standby.magic == STANDBY_RTC_MAGIC) {
			pending_resume_target = rtc_standby.resume_target;
			has_pending_resume = true;
			if (rtc_standby.epoch_sec >= 1577836800) {
				uint64_t dticks = rtc_time_get() - rtc_standby.rtc_ticks;
				uint64_t elapsed_us =
					rtc_time_slowclk_to_us(dticks, esp_clk_slowclk_cal_get());
				struct timespec restored = {
					.tv_sec = (time_t)(rtc_standby.epoch_sec +
							   (int64_t)(elapsed_us / 1000000ULL)),
					.tv_nsec = (long)((elapsed_us % 1000000ULL) * 1000ULL),
				};
				(void)sys_clock_settime(SYS_CLOCK_REALTIME, &restored);
			}
		}
	}
	rtc_standby.magic = 0;
#endif
	return 0;
}

const char *desk_hub_platform_setup_hint(void)
{
	return "Wi-Fi setup: Desk-Hub-Setup\nhttp://192.168.0.1";
}

const char *desk_hub_platform_network_label(void)
{
	return "WI-FI";
}

bool desk_hub_platform_has_wifi_modes(void)
{
	return true;
}

bool desk_hub_platform_has_wifi_settings(void)
{
	return true;
}

int desk_hub_platform_enter_standby(void)
{
#if !defined(CONFIG_POWEROFF)
	return -ENOTSUP;
#else
	/* Wait until both buttons are released so wakeup doesn't re-trigger immediately. */
	wait_wake_buttons_released(4000);
	k_msleep(120);

	LOG_INF("Entering deep sleep standby (press any button to wake)");
	k_msleep(60);

	struct timespec now;
	rtc_standby.resume_target = standby_resume_target;
	rtc_standby.epoch_sec =
		(sys_clock_gettime(SYS_CLOCK_REALTIME, &now) == 0) ? (int64_t)now.tv_sec : 0;
	rtc_standby.rtc_ticks = rtc_time_get();
	rtc_standby.magic = STANDBY_RTC_MAGIC;

	/* Switch ST7306 reflective LCD to Low Power Mode (~1 Hz self-refresh, image stays visible).
	 */
	enter_display_lpm();
	k_msleep(20);

	/* Stop Wi-Fi radio cleanly without modifying saved NVS wifi_enabled state. */
	(void)esp_wifi_stop();

	/* Ensure onboard audio amplifier (PA_CTRL = GPIO46) is driven and held LOW. */
	const struct device *gpio1 = DEVICE_DT_GET(DT_NODELABEL(gpio1));
	if (device_is_ready(gpio1)) {
		(void)gpio_pin_configure(gpio1, AUDIO_PA_CTRL_GPIO - 32, GPIO_OUTPUT_LOW);
		gpio_hold_en((gpio_num_t)AUDIO_PA_CTRL_GPIO);
	}

	/* Hold display RST and CS high across deep sleep so ST7306 retains its GRAM image. */
	gpio_hold_en((gpio_num_t)ST7306_RST_GPIO);
	gpio_hold_en((gpio_num_t)ST7306_CS_GPIO);
	gpio_deep_sleep_hold_en();

	/* Isolate non-wakeup RTC GPIOs to eliminate pad leakage while RTC_PERIPH stays on. */
	for (size_t i = 0; i < ARRAY_SIZE(standby_isolate_rtc_pins); ++i) {
		(void)rtc_gpio_isolate(standby_isolate_rtc_pins[i]);
	}

	/* Power down Flash/PSRAM VDD_SPI LDO during Deep Sleep. */
	(void)esp_sleep_pd_config(ESP_PD_DOMAIN_VDDSDIO, ESP_PD_OPTION_OFF);

	/* Configure both physical buttons (GPIO0 & GPIO18) as active-low EXT1 wakeup pins. */
	for (size_t i = 0; i < ARRAY_SIZE(wake_buttons); ++i) {
		if (!gpio_is_ready_dt(&wake_buttons[i])) {
			continue;
		}
		int ret = gpio_pin_configure_dt(
			&wake_buttons[i], wake_buttons[i].dt_flags | GPIO_INPUT | GPIO_INT_WAKEUP);
		if (ret != 0) {
			LOG_WRN("Failed to arm wake button %u: %d", (unsigned)i, ret);
		}
	}

	sys_poweroff();
	return 0;
#endif
}

int desk_hub_platform_standby_sleep(uint32_t sleep_ms, bool *woke_by_button)
{
	if (woke_by_button) {
		*woke_by_button = false;
	}
	wait_wake_buttons_released(2000);
	enter_display_lpm();

	for (size_t i = 0; i < ARRAY_SIZE(wake_buttons); ++i) {
		if (!gpio_is_ready_dt(&wake_buttons[i])) {
			continue;
		}
		(void)gpio_pin_interrupt_configure_dt(&wake_buttons[i], GPIO_INT_DISABLE);
		if (wake_buttons[i].dt_flags & GPIO_PULL_UP) {
			(void)gpio_pullup_en((gpio_num_t)wake_buttons[i].pin);
			(void)gpio_pulldown_dis((gpio_num_t)wake_buttons[i].pin);
		}
		(void)gpio_wakeup_enable((gpio_num_t)wake_buttons[i].pin, GPIO_INTR_LOW_LEVEL);
	}
	(void)esp_sleep_enable_gpio_wakeup();
	if (sleep_ms > 0U) {
		(void)esp_sleep_enable_timer_wakeup((uint64_t)sleep_ms * 1000ULL);
	}

	struct timespec rt_before;
	bool have_rt = sys_clock_gettime(SYS_CLOCK_REALTIME, &rt_before) == 0;
	int64_t t0_us = esp_timer_get_time();

	esp_err_t err = esp_light_sleep_start();

	int64_t elapsed_us = esp_timer_get_time() - t0_us;
	uint32_t causes = esp_sleep_get_wakeup_causes();
	bool button_wake = (causes & BIT(ESP_SLEEP_WAKEUP_GPIO)) != 0U;
	for (size_t i = 0; i < ARRAY_SIZE(wake_buttons); ++i) {
		if (!gpio_is_ready_dt(&wake_buttons[i])) {
			continue;
		}
		if (gpio_pin_get_dt(&wake_buttons[i]) > 0) {
			button_wake = true;
		}
		(void)gpio_wakeup_disable((gpio_num_t)wake_buttons[i].pin);
	}
	(void)esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);

	if (!desk_hub_clock_sync_from_rtc() && err == ESP_OK && have_rt && elapsed_us > 0) {
		int64_t total_ns = (int64_t)rt_before.tv_nsec + (elapsed_us % 1000000LL) * 1000LL;
		rt_before.tv_sec += (time_t)(elapsed_us / 1000000LL + total_ns / 1000000000LL);
		rt_before.tv_nsec = (long)(total_ns % 1000000000LL);
		(void)sys_clock_settime(SYS_CLOCK_REALTIME, &rt_before);
	}
	/* k_uptime_get() pauses during Light Sleep; force a fresh fuel-gauge read on wake. */
	desk_hub_battery_invalidate();

	if (button_wake) {
		wait_wake_buttons_released(2000);
		k_msleep(30);
	}
	for (size_t i = 0; i < ARRAY_SIZE(wake_buttons); ++i) {
		if (gpio_is_ready_dt(&wake_buttons[i])) {
			(void)gpio_pin_interrupt_configure_dt(&wake_buttons[i], GPIO_INT_EDGE_BOTH);
		}
	}
	exit_display_lpm();
	if (woke_by_button) {
		*woke_by_button = button_wake;
	}
	return 0;
}

void desk_hub_platform_standby_exit(void)
{
	(void)esp_sleep_disable_wakeup_source(ESP_SLEEP_WAKEUP_ALL);
	for (size_t i = 0; i < ARRAY_SIZE(wake_buttons); ++i) {
		if (gpio_is_ready_dt(&wake_buttons[i])) {
			(void)gpio_wakeup_disable((gpio_num_t)wake_buttons[i].pin);
			(void)gpio_pin_interrupt_configure_dt(&wake_buttons[i], GPIO_INT_EDGE_BOTH);
		}
	}
	exit_display_lpm();
}

void desk_hub_platform_set_standby_resume(int target)
{
	standby_resume_target = target;
}

bool desk_hub_platform_take_standby_resume(int *target)
{
	if (!has_pending_resume) {
		return false;
	}
	has_pending_resume = false;
	if (target) {
		*target = pending_resume_target;
	}
	return true;
}
