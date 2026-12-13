/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* Include Espressif HAL headers before Zephyr headers to avoid BIT() macro clashes. */
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <esp_wifi.h>

#include "platform.h"

#include <errno.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/i2c.h>
#include <zephyr/drivers/mipi_dbi.h>
#include <zephyr/drivers/spi.h>
#include <zephyr/init.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/poweroff.h>

LOG_MODULE_REGISTER(desk_hub_platform);

#define ST730X_CMD_LPM     0x39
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

static void enter_display_lpm(void)
{
#if DT_NODE_HAS_STATUS_OKAY(MIPI_DBI_NODE) && DT_NODE_HAS_STATUS_OKAY(DISPLAY_NODE)
	const struct device *mipi = DEVICE_DT_GET(MIPI_DBI_NODE);
	if (!device_is_ready(mipi)) {
		return;
	}
	const struct mipi_dbi_config cfg =
		MIPI_DBI_CONFIG_DT(DISPLAY_NODE, SPI_WORD_SET(8) | SPI_OP_MODE_CONTROLLER, 0);
	int err = mipi_dbi_command_write(mipi, &cfg, ST730X_CMD_LPM, NULL, 0);
	if (err == 0) {
		(void)mipi_dbi_release(mipi, &cfg);
	}
#endif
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
	}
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
	for (int waited = 0; waited < 4000; waited += 20) {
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
	k_msleep(120);

	LOG_INF("Entering deep sleep standby (press any button to wake)");
	k_msleep(60);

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
