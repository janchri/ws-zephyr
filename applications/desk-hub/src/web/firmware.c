/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

/* The shared dynamic resource holder serializes firmware requests.
 * Firmware bytes are streamed, never cached whole. */
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <zephyr/app_version.h>
#include <zephyr/dfu/flash_img.h>
#include <zephyr/dfu/mcuboot.h>
#include <zephyr/drivers/flash.h>
#include <zephyr/kernel.h>
#include <zephyr/net/http/server.h>
#include <zephyr/net/http/service.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/logging/log.h>
LOG_MODULE_REGISTER(desk_hub_firmware);

#define HEADER_SIZE 32
#define IMAGE_MAGIC 0x96f3b83d
#define TLV_MAGIC   0x6907
#define TLV_SHA256  0x10
#define TLV_RSA2048 0x20
#define MAX_UPLOAD                                                                                 \
	(MIN(PARTITION_SIZE(slot0_partition), PARTITION_SIZE(slot1_partition)) -                   \
	 CONFIG_MCUBOOT_UPDATE_FOOTER_SIZE - 4096)

HTTP_SERVER_REGISTER_HEADER_CAPTURE(desk_hub_firmware_length, "Content-Length");
static struct http_client_ctx *firmware_owner;
static struct flash_img_context writer;
static size_t received, expected, prefix_length;
static uint8_t prefix[HEADER_SIZE];
static bool started, trusted, failed, reboot_after_response;
static int result = 200;
static const char *message = "";
static char reply[384];
static struct http_header headers[] = {{"Content-Type", "text/plain; charset=utf-8"},
				       {"Cache-Control", "no-store"}};

static void reboot_work(struct k_work *work)
{
	ARG_UNUSED(work);
	sys_reboot(SYS_REBOOT_COLD);
}
K_WORK_DELAYABLE_DEFINE(restart, reboot_work);

static void reset_request(void)
{
	if (writer.flash_area) {
		flash_area_close(writer.flash_area);
	}
	memset(&writer, 0, sizeof(writer));
	received = expected = prefix_length = 0;
	started = trusted = failed = reboot_after_response = false;
	result = 200;
	message = "";
}
static void reject(int status, const char *reason)
{
	failed = true;
	result = status;
	message = reason;
}
static bool valid_prefix(void)
{
	uint16_t size = sys_get_le16(prefix + 8);
	uint32_t payload = sys_get_le32(prefix + 12);
	uint32_t flags = sys_get_le32(prefix + 16);
	/* No encryption, compression, RAM-load or non-bootable images in this build. */
	return sys_get_le32(prefix) == IMAGE_MAGIC && size >= HEADER_SIZE && payload > 0 &&
	       flags == 0 && size < expected && payload < expected - size;
}
static int validate_uploaded_image(void)
{
	const struct flash_area *area;
	int ret = flash_area_open(PARTITION_ID(slot1_partition), &area);
	if (ret) {
		return ret;
	}
	uint32_t header = sys_get_le16(prefix + 8);
	uint32_t protected_size = sys_get_le16(prefix + 10);
	uint32_t payload = sys_get_le32(prefix + 12);
	size_t offset = (size_t)header + payload;
	uint8_t info[4];
	bool hash = false, signature = false;
	if (protected_size) {
		if (protected_size < 4 || offset > received || protected_size > received - offset) {
			ret = -EINVAL;
			goto done;
		}
		ret = flash_area_read(area, offset, info, sizeof(info));
		if (ret) {
			goto done;
		}
		if (sys_get_le16(info) != 0x6908 || sys_get_le16(info + 2) != protected_size) {
			ret = -EINVAL;
			goto done;
		}
		offset += protected_size;
	}
	if (offset > received || received - offset < sizeof(info)) {
		ret = -EINVAL;
		goto done;
	}
	ret = flash_area_read(area, offset, info, sizeof(info));
	if (ret) {
		goto done;
	}
	size_t total = sys_get_le16(info + 2);
	if (sys_get_le16(info) != TLV_MAGIC || total < 4 || total != received - offset) {
		ret = -EINVAL;
		goto done;
	}
	size_t end = offset + total;
	offset += 4;
	while (offset < end) {
		if (end - offset < sizeof(info)) {
			ret = -EINVAL;
			goto done;
		}
		ret = flash_area_read(area, offset, info, sizeof(info));
		if (ret) {
			goto done;
		}
		size_t size = sys_get_le16(info + 2);
		offset += sizeof(info);
		if (size > end - offset) {
			ret = -EINVAL;
			goto done;
		}
		hash |= sys_get_le16(info) == TLV_SHA256 && size == 32;
		signature |= sys_get_le16(info) == TLV_RSA2048 && size == 256;
		offset += size;
	}
	ret = hash && signature ? 0 : -EINVAL;
done:
	flash_area_close(area);
	return ret;
}
static void accept_bytes(const uint8_t *data, size_t length)
{
	if (length > expected - received) {
		reject(413, "Firmware exceeds declared length");
		return;
	}
	received += length;
	if (prefix_length < HEADER_SIZE) {
		size_t take = MIN(length, HEADER_SIZE - prefix_length);
		memcpy(prefix + prefix_length, data, take);
		prefix_length += take;
		data += take;
		length -= take;
		if (prefix_length < HEADER_SIZE) {
			return;
		}
		if (!valid_prefix()) {
			reject(400, "Not a supported MCUboot signed image");
			return;
		}
		int ret = flash_img_init(&writer);
		if (!ret) {
			ret = flash_img_buffered_write(&writer, prefix, sizeof(prefix), false);
		}
		if (ret) {
			LOG_ERR("Firmware writer initialization: %d", ret);
			reject(500, "Could not initialize firmware storage");
			return;
		}
	}
	if (length) {
		int ret = flash_img_buffered_write(&writer, data, length, false);
		if (ret) {
			LOG_ERR("Firmware write: %d", ret);
			reject(500, "Firmware write failed; active firmware is unchanged");
		}
	}
}
static int firmware_handler(struct http_client_ctx *client, enum http_transaction_status status,
			    const struct http_request_ctx *request,
			    struct http_response_ctx *response, void *unused)
{
	ARG_UNUSED(unused);
	if (status == HTTP_SERVER_TRANSACTION_ABORTED ||
	    status == HTTP_SERVER_TRANSACTION_COMPLETE) {
		if (firmware_owner == client) {
			bool should_restart =
				status == HTTP_SERVER_TRANSACTION_COMPLETE && reboot_after_response;
			reset_request();
			firmware_owner = NULL;
			if (should_restart) {
				k_work_reschedule(&restart, K_MSEC(750));
			}
		}
		return 0;
	}
	if (firmware_owner && firmware_owner != client) {
		static const uint8_t busy[] = "Another firmware request is in progress";
		response->status = HTTP_503_SERVICE_UNAVAILABLE;
		response->body = busy;
		response->body_len = sizeof(busy) - 1;
		response->final_chunk = true;
		return 0;
	}
	firmware_owner = client;
	const char *path = (const char *)client->url_buffer;
	bool upload = client->method == HTTP_PUT && !strcmp(path, "/api/firmware");
	if (!started) {
		started = true;
		for (size_t i = 0; i < request->header_count; ++i) {
			const struct http_header *header = &request->headers[i];
			if (!strcasecmp(header->name, "X-Desk-Hub")) {
				trusted = !strcmp(header->value, "1");
			}
			if (!strcasecmp(header->name, "Content-Length")) {
				char *end;
				errno = 0;
				unsigned long value = strtoul(header->value, &end, 10);
				if (!errno && !*end) {
					expected = value;
				}
			}
		}
		if (client->method != HTTP_GET && !trusted) {
			reject(403, "Missing X-Desk-Hub header");
		}
		if (upload && !failed) {
			if (!boot_is_img_confirmed() ||
			    mcuboot_swap_type_multi(0) != BOOT_SWAP_TYPE_NONE) {
				reject(409, "Keep or revert the current firmware before uploading "
					    "another image");
			} else if (expected < HEADER_SIZE || expected > MAX_UPLOAD) {
				reject(413,
				       "Firmware length missing or larger than the firmware slot");
			}
		}
	}
	if (upload && !failed) {
		accept_bytes(request->data, request->data_len);
	}
	if (status != HTTP_SERVER_REQUEST_DATA_FINAL) {
		return 0;
	}
	headers[0].value = "text/plain; charset=utf-8";
	if (!failed && upload) {
		if (received != expected || prefix_length != HEADER_SIZE) {
			reject(400, "Incomplete firmware upload");
		} else {
			int ret = flash_img_buffered_write(&writer, NULL, 0, true);
			if (!ret) {
				ret = validate_uploaded_image();
			}
			if (!ret) {
				ret = boot_request_upgrade_multi(0, BOOT_UPGRADE_TEST);
			}
			if (ret) {
				LOG_ERR("Firmware staging: %d", ret);
				reject(400, "Invalid or incomplete signed image; active firmware "
					    "is unchanged");
			} else {
				result = 202;
				message = "Firmware staged. Restart to test it. Confirm it "
					  "explicitly after testing.";
			}
		}
	} else if (!failed && client->method == HTTP_GET && !strcmp(path, "/api/firmware")) {
		int swap = mcuboot_swap_type_multi(0);
		const char *next = swap == BOOT_SWAP_TYPE_TEST     ? "test"
				   : swap == BOOT_SWAP_TYPE_REVERT ? "revert"
				   : swap == BOOT_SWAP_TYPE_NONE   ? "normal"
								   : "unknown";
		snprintf(reply, sizeof(reply),
			 "{\"version\":\"%s\",\"confirmed\":%s,\"next_boot\":\"%s\",\"max_upload\":"
			 "%u}",
			 APP_VERSION_STRING, boot_is_img_confirmed() ? "true" : "false", next,
			 (unsigned)MAX_UPLOAD);
		headers[0].value = "application/json";
		goto respond;
	} else if (!failed && client->method == HTTP_POST &&
		   !strcmp(path, "/api/firmware/confirm")) {
		if (mcuboot_swap_type_multi(0) == BOOT_SWAP_TYPE_TEST) {
			reject(409, "Restart into the staged firmware before confirming it");
		} else if (boot_write_img_confirmed_multi(0)) {
			reject(500, "Firmware confirmation failed");
		} else {
			message = "Firmware confirmed. It will be kept after restart.";
		}
	} else if (!failed && client->method == HTTP_POST &&
		   !strcmp(path, "/api/firmware/reboot")) {
		reboot_after_response = true;
		result = 202;
		message = "Restarting. Reconnect to the website after boot.";
	} else if (!failed) {
		reject(405, "Method not allowed");
	}
	snprintf(reply, sizeof(reply), "%s", message);
respond:
	response->status = result;
	response->headers = headers;
	response->header_count = ARRAY_SIZE(headers);
	response->body = (const uint8_t *)reply;
	response->body_len = strlen(reply);
	response->final_chunk = true;
	return 0;
}
static struct http_resource_detail_dynamic firmware_detail = {
	.common = {.type = HTTP_RESOURCE_TYPE_DYNAMIC,
		   .bitmask_of_supported_http_methods =
			   BIT(HTTP_GET) | BIT(HTTP_PUT) | BIT(HTTP_POST)},
	.cb = firmware_handler};
HTTP_RESOURCE_DEFINE(desk_hub_firmware, desk_hub_setup_http, "/api/firmware", &firmware_detail);
HTTP_RESOURCE_DEFINE(desk_hub_firmware_confirm, desk_hub_setup_http, "/api/firmware/confirm",
		     &firmware_detail);
HTTP_RESOURCE_DEFINE(desk_hub_firmware_reboot, desk_hub_setup_http, "/api/firmware/reboot",
		     &firmware_detail);
