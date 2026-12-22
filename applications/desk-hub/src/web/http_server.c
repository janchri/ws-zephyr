/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "web.h"
#include "script.h"
#include "store.h"
#include "script_memory.h"
#include "network.h"
#include <string.h>
#include <strings.h>
#include <zephyr/fs/fs.h>
#include <zephyr/net/http/server.h>
#include <zephyr/net/http/service.h>
#include <zephyr/sys/util.h>
#ifdef CONFIG_BOARD_NATIVE_SIM
#include <stdio.h>
#include <zephyr/device.h>
#include <zephyr/devicetree.h>
#include <zephyr/drivers/display.h>
#endif

BUILD_ASSERT(CONFIG_ZVFS_POLL_MAX >= CONFIG_HTTP_SERVER_MAX_CLIENTS + 2,
	     "HTTP polling needs one entry per client plus the listener and stop event");

/* Old bookmarks now lead to the integrated Settings tab. */
static int setup_page_handler(struct http_client_ctx *client, enum http_transaction_status status,
			      const struct http_request_ctx *request,
			      struct http_response_ctx *response, void *user_data)
{
	ARG_UNUSED(client);
	ARG_UNUSED(request);
	ARG_UNUSED(user_data);
	if (status == HTTP_SERVER_REQUEST_DATA_FINAL) {
		static const struct http_header headers[] = {{"Location", "/#settings"}};

		response->status = HTTP_302_FOUND;
		response->headers = headers;
		response->header_count = ARRAY_SIZE(headers);
		response->final_chunk = true;
	}
	return 0;
}
static struct http_resource_detail_dynamic setup_page_detail = {
	.common = {.type = HTTP_RESOURCE_TYPE_DYNAMIC,
		   .bitmask_of_supported_http_methods = BIT(HTTP_GET)},
	.cb = setup_page_handler,
};
static uint16_t service_port = DESK_HUB_WEB_PORT;
HTTP_SERVICE_DEFINE(desk_hub_setup_http, DESK_HUB_WEB_HOST, &service_port,
		    CONFIG_HTTP_SERVER_MAX_CLIENTS, 4, NULL, NULL, NULL);
HTTP_RESOURCE_DEFINE(desk_hub_setup_page, desk_hub_setup_http, "/wifi", &setup_page_detail);

/* The root and API resources share buffers. Release their owner on completion or abort. */
static struct http_client_ctx *web_owner;
static char request_body[SCRIPT_SOURCE_MAX + 1] SCRIPT_RAM;
static char reply[WEB_RESPONSE_MAX] SCRIPT_RAM;
static size_t request_length;
static bool overflow;
static bool trusted;
static bool network_connect_pending;
static bool standby_launch_pending;
static struct http_header response_headers[] = {{"Content-Type", "text/plain"},
						{"Cache-Control", "no-store"}};
HTTP_SERVER_REGISTER_HEADER_CAPTURE(desk_hub_write_header, "X-Desk-Hub");
static int handler(struct http_client_ctx *client, enum http_transaction_status status,
		   const struct http_request_ctx *request, struct http_response_ctx *response,
		   void *unused)
{
	ARG_UNUSED(unused);
	if (status == HTTP_SERVER_TRANSACTION_ABORTED ||
	    status == HTTP_SERVER_TRANSACTION_COMPLETE) {
		if (web_owner == client) {
			if (network_connect_pending && status == HTTP_SERVER_TRANSACTION_COMPLETE) {
				desk_hub_network_connect_saved();
			}
			if (standby_launch_pending && status == HTTP_SERVER_TRANSACTION_COMPLETE) {
				script_request_launch(SCRIPT_LAUNCH_STANDBY);
			}
			network_connect_pending = false;
			standby_launch_pending = false;
			request_length = 0;
			overflow = false;
			trusted = false;
			web_owner = NULL;
		}
		return 0;
	}
	if (web_owner && web_owner != client) {
		static const uint8_t busy[] = "Another settings request is in progress";
		response->status = HTTP_503_SERVICE_UNAVAILABLE;
		response->body = busy;
		response->body_len = sizeof(busy) - 1;
		response->final_chunk = true;
		return 0;
	}
	web_owner = client;
	for (size_t i = 0; i < request->header_count; ++i) {
		if (!strcasecmp(request->headers[i].name, "X-Desk-Hub") &&
		    !strcmp(request->headers[i].value, "1")) {
			trusted = true;
		}
	}
	if (request->data_len > SCRIPT_SOURCE_MAX - request_length) {
		overflow = true;
	} else if (!overflow) {
		memcpy(request_body + request_length, request->data, request->data_len);
		request_length += request->data_len;
	}
	if (status != HTTP_SERVER_REQUEST_DATA_FINAL) {
		return 0;
	}
	request_body[request_length] = 0;
	const char *method = client->method == HTTP_GET      ? "GET"
			     : client->method == HTTP_PUT    ? "PUT"
			     : client->method == HTTP_DELETE ? "DELETE"
							     : "POST";
	const char *type;
	int code;
	if (client->method != HTTP_GET && !trusted) {
		code = 403;
		strcpy(reply, "Missing X-Desk-Hub header");
		type = "text/plain";
	} else if (overflow) {
		code = 413;
		strcpy(reply, "Request too large");
		type = "text/plain";
	} else {
		code = web_request(method, (const char *)client->url_buffer, request_body,
				   request_length, reply, sizeof(reply), &type);
	}
	if (code == 202 && !strcmp((const char *)client->url_buffer, "/api/wifi/connect")) {
		network_connect_pending = true;
	}
	if (code == 202 && !strcmp((const char *)client->url_buffer, "/api/run/standby")) {
		standby_launch_pending = true;
	}
	response_headers[0].value = type;
	response->headers = response_headers;
	response->header_count = ARRAY_SIZE(response_headers);
	response->status = code;
	response->body = (uint8_t *)reply;
	response->body_len = strlen(reply);
	response->final_chunk = true;
	return 0;
}
static struct http_resource_detail_static_fs root_detail = {
	.common = {.type = HTTP_RESOURCE_TYPE_STATIC_FS,
		   .bitmask_of_supported_http_methods = BIT(HTTP_GET),
		   .content_type = "text/html; charset=utf-8"},
	.fs_path = "/data"};
static struct http_resource_detail_dynamic api_detail = {
	.common = {.type = HTTP_RESOURCE_TYPE_DYNAMIC,
		   .bitmask_of_supported_http_methods =
			   BIT(HTTP_GET) | BIT(HTTP_PUT) | BIT(HTTP_DELETE) | BIT(HTTP_POST),
		   .content_type = "text/plain; charset=utf-8"},
	.cb = handler};
HTTP_RESOURCE_DEFINE(desk_hub_web, desk_hub_setup_http, "/", &root_detail);
HTTP_RESOURCE_DEFINE(desk_hub_index, desk_hub_setup_http, "/index.html", &root_detail);
HTTP_RESOURCE_DEFINE(desk_hub_api, desk_hub_setup_http, "/api/*", &api_detail);

/* Streaming OTA update for /data/index.html so UI updates never require wiping LittleFS. */
#define WEB_UPLOAD_MAX (256 * 1024)
#define WEB_UPLOAD_TMP "/data/index.html.tmp"
#define WEB_UPLOAD_DST "/data/index.html"
static struct http_client_ctx *web_upload_owner;
static struct fs_file_t web_upload_file;
static bool web_upload_open, web_upload_trusted, web_upload_failed;
static size_t web_upload_received, web_upload_prefix_len;
static char web_upload_prefix[16];
static int web_upload_code;
static const char *web_upload_msg = "";
static struct http_header web_upload_headers[] = {{"Content-Type", "text/plain; charset=utf-8"},
						  {"Cache-Control", "no-store"}};

static void web_upload_reset(bool unlink_tmp)
{
	if (web_upload_open) {
		(void)fs_close(&web_upload_file);
		web_upload_open = false;
	}
	if (unlink_tmp) {
		(void)fs_unlink(WEB_UPLOAD_TMP);
	}
	web_upload_owner = NULL;
	web_upload_trusted = false;
	web_upload_failed = false;
	web_upload_received = 0;
	web_upload_prefix_len = 0;
	web_upload_code = 200;
	web_upload_msg = "";
}

static int web_upload_handler(struct http_client_ctx *client, enum http_transaction_status status,
			      const struct http_request_ctx *request,
			      struct http_response_ctx *response, void *unused)
{
	ARG_UNUSED(unused);
	if (status == HTTP_SERVER_TRANSACTION_ABORTED ||
	    status == HTTP_SERVER_TRANSACTION_COMPLETE) {
		if (web_upload_owner == client) {
			web_upload_reset(status == HTTP_SERVER_TRANSACTION_ABORTED ||
					 web_upload_failed);
		}
		return 0;
	}
	if (web_upload_owner && web_upload_owner != client) {
		static const uint8_t busy[] = "Another web upload is in progress";
		response->status = HTTP_503_SERVICE_UNAVAILABLE;
		response->body = busy;
		response->body_len = sizeof(busy) - 1;
		response->final_chunk = true;
		return 0;
	}
	if (!web_upload_owner) {
		web_upload_owner = client;
		web_upload_code = 200;
		web_upload_msg = "Updated";
		for (size_t i = 0; i < request->header_count; ++i) {
			if (!strcasecmp(request->headers[i].name, "X-Desk-Hub") &&
			    !strcmp(request->headers[i].value, "1")) {
				web_upload_trusted = true;
			}
		}
		if (!web_upload_trusted) {
			web_upload_failed = true;
			web_upload_code = 403;
			web_upload_msg = "Missing X-Desk-Hub header";
		} else if (!script_store_available()) {
			web_upload_failed = true;
			web_upload_code = 503;
			web_upload_msg = "App storage unavailable";
		} else {
			fs_file_t_init(&web_upload_file);
			if (fs_open(&web_upload_file, WEB_UPLOAD_TMP,
				    FS_O_CREATE | FS_O_WRITE | FS_O_TRUNC) != 0) {
				web_upload_failed = true;
				web_upload_code = 500;
				web_upload_msg = "Could not open staging file";
			} else {
				web_upload_open = true;
			}
		}
	}
	if (!web_upload_failed && request->data_len > 0) {
		if (request->data_len > WEB_UPLOAD_MAX - web_upload_received) {
			web_upload_failed = true;
			web_upload_code = 413;
			web_upload_msg = "Web page exceeds 256 KiB limit";
		} else {
			if (web_upload_prefix_len < sizeof(web_upload_prefix) - 1) {
				size_t take = MIN(request->data_len, sizeof(web_upload_prefix) - 1 -
									     web_upload_prefix_len);
				memcpy(web_upload_prefix + web_upload_prefix_len, request->data,
				       take);
				web_upload_prefix_len += take;
				web_upload_prefix[web_upload_prefix_len] = '\0';
			}
			ssize_t n = fs_write(&web_upload_file, request->data, request->data_len);
			if (n != (ssize_t)request->data_len) {
				web_upload_failed = true;
				web_upload_code = 500;
				web_upload_msg = "Storage write failed";
			} else {
				web_upload_received += request->data_len;
			}
		}
	}
	if (status != HTTP_SERVER_REQUEST_DATA_FINAL) {
		return 0;
	}
	if (!web_upload_failed) {
		bool html_ok = web_upload_received >= 15 &&
			       (!strncasecmp(web_upload_prefix, "<!doctype html>", 15) ||
				!strncasecmp(web_upload_prefix, "<html", 5));
		int ret = html_ok ? fs_sync(&web_upload_file) : -EINVAL;
		int cret = fs_close(&web_upload_file);
		web_upload_open = false;
		if (!ret) {
			ret = cret;
		}
		if (!ret) {
			ret = fs_rename(WEB_UPLOAD_TMP, WEB_UPLOAD_DST);
		}
		if (ret) {
			(void)fs_unlink(WEB_UPLOAD_TMP);
			web_upload_failed = true;
			web_upload_code = html_ok ? 500 : 400;
			web_upload_msg = html_ok ? "Could not commit web UI update"
						 : "Payload must be an HTML document";
		}
	}
	response->status = web_upload_code;
	response->headers = web_upload_headers;
	response->header_count = ARRAY_SIZE(web_upload_headers);
	response->body = (const uint8_t *)web_upload_msg;
	response->body_len = strlen(web_upload_msg);
	response->final_chunk = true;
	return 0;
}
static struct http_resource_detail_dynamic web_upload_detail = {
	.common = {.type = HTTP_RESOURCE_TYPE_DYNAMIC,
		   .bitmask_of_supported_http_methods = BIT(HTTP_PUT)},
	.cb = web_upload_handler};
HTTP_RESOURCE_DEFINE(desk_hub_web_upload, desk_hub_setup_http, "/api/web", &web_upload_detail);

#ifdef CONFIG_BOARD_NATIVE_SIM
/* Simulator-only framebuffer snapshot (400x312 monochrome PBM P4, cropping the 48px toolbar). */
#define SCREEN_W     400
#define SCREEN_Y0    48
#define SCREEN_H     312
#define SCREEN_BYTES ((SCREEN_W / 8) * SCREEN_H)
static uint8_t screen_pbm[32 + SCREEN_BYTES];
static struct http_header screen_headers[] = {{"Content-Type", "image/x-portable-bitmap"},
					      {"Cache-Control", "no-store"}};

static uint8_t rev_invert_byte(uint8_t b)
{
	b = (uint8_t)(((b & 0xf0u) >> 4) | ((b & 0x0fu) << 4));
	b = (uint8_t)(((b & 0xccu) >> 2) | ((b & 0x33u) << 2));
	b = (uint8_t)(((b & 0xaau) >> 1) | ((b & 0x55u) << 1));
	return (uint8_t)~b;
}

static int screen_handler(struct http_client_ctx *client, enum http_transaction_status status,
			  const struct http_request_ctx *request,
			  struct http_response_ctx *response, void *unused)
{
	ARG_UNUSED(client);
	ARG_UNUSED(request);
	ARG_UNUSED(unused);
	if (status != HTTP_SERVER_REQUEST_DATA_FINAL) {
		return 0;
	}
	const struct device *disp = DEVICE_DT_GET(DT_CHOSEN(zephyr_display));
	int hdr_len = snprintf((char *)screen_pbm, 32, "P4\n%d %d\n", SCREEN_W, SCREEN_H);
	struct display_buffer_descriptor desc = {
		.buf_size = SCREEN_BYTES,
		.width = SCREEN_W,
		.height = SCREEN_H,
		.pitch = SCREEN_W,
	};
	uint8_t *pixels = screen_pbm + hdr_len;
	if (!device_is_ready(disp) || display_read(disp, 0, SCREEN_Y0, &desc, pixels) != 0) {
		static const uint8_t err[] = "Display read failed";
		response->status = HTTP_500_INTERNAL_SERVER_ERROR;
		response->body = err;
		response->body_len = sizeof(err) - 1;
		response->final_chunk = true;
		return 0;
	}
	for (size_t i = 0; i < SCREEN_BYTES; ++i) {
		pixels[i] = rev_invert_byte(pixels[i]);
	}
	response->status = HTTP_200_OK;
	response->headers = screen_headers;
	response->header_count = ARRAY_SIZE(screen_headers);
	response->body = screen_pbm;
	response->body_len = (size_t)hdr_len + SCREEN_BYTES;
	response->final_chunk = true;
	return 0;
}
static struct http_resource_detail_dynamic screen_detail = {
	.common = {.type = HTTP_RESOURCE_TYPE_DYNAMIC,
		   .bitmask_of_supported_http_methods = BIT(HTTP_GET)},
	.cb = screen_handler};
HTTP_RESOURCE_DEFINE(desk_hub_screen, desk_hub_setup_http, "/api/screen.pbm", &screen_detail);
#endif

int desk_hub_web_server_start(void)
{
	return http_server_start();
}

int desk_hub_web_server_stop(void)
{
	return http_server_stop();
}
