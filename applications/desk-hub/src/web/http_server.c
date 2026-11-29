/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "web.h"
#include "website.h"
#include "store.h"
#include "network.h"
#include <string.h>
#include <strings.h>
#include <zephyr/net/http/server.h>
#include <zephyr/net/http/service.h>
#include <zephyr/sys/util.h>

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
static char request_body[SCRIPT_SOURCE_MAX + 1];
static char reply[WEB_RESPONSE_MAX];
static size_t request_length;
static bool overflow;
static bool trusted;
static bool network_connect_pending;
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
			network_connect_pending = false;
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
	if (client->method == HTTP_GET &&
	    (!strcmp((const char *)client->url_buffer, "/") ||
	     !strcmp((const char *)client->url_buffer, "/index.html"))) {
		response_headers[0].value = "text/html; charset=utf-8";
		response->headers = response_headers;
		response->header_count = ARRAY_SIZE(response_headers);
		response->status = HTTP_200_OK;
		response->body = (const uint8_t *)website;
		response->body_len = sizeof(website) - 1;
		response->final_chunk = true;
		return 0;
	}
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
	response_headers[0].value = type;
	response->headers = response_headers;
	response->header_count = ARRAY_SIZE(response_headers);
	response->status = code;
	response->body = (uint8_t *)reply;
	response->body_len = strlen(reply);
	response->final_chunk = true;
	return 0;
}
static struct http_resource_detail_dynamic root_detail = {
	.common = {.type = HTTP_RESOURCE_TYPE_DYNAMIC,
		   .bitmask_of_supported_http_methods = BIT(HTTP_GET),
		   .content_type = "text/html; charset=utf-8"},
	.cb = handler};
static struct http_resource_detail_dynamic api_detail = {
	.common = {.type = HTTP_RESOURCE_TYPE_DYNAMIC,
		   .bitmask_of_supported_http_methods =
			   BIT(HTTP_GET) | BIT(HTTP_PUT) | BIT(HTTP_DELETE) | BIT(HTTP_POST),
		   .content_type = "text/plain; charset=utf-8"},
	.cb = handler};
HTTP_RESOURCE_DEFINE(desk_hub_web, desk_hub_setup_http, "/", &root_detail);
HTTP_RESOURCE_DEFINE(desk_hub_index, desk_hub_setup_http, "/index.html", &root_detail);
HTTP_RESOURCE_DEFINE(desk_hub_api, desk_hub_setup_http, "/api/*", &api_detail);

int desk_hub_web_server_start(void)
{
	return http_server_start();
}

int desk_hub_web_server_stop(void)
{
	return http_server_stop();
}
