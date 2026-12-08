/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_COMPANION_AI_H_
#define DESK_HUB_COMPANION_AI_H_

#include "companion_rig.h"

#include <stdbool.h>
#include <stddef.h>

struct lua_State;

/** @brief Parsed 2-beat companion AI choreography + optional skeletal keyframe clip. */
struct companion_ai_beat {
	char mood[12];
	char act[16];
	char choreo[16];
	char target[12];
	char move[12];
	char emote[12];
	int focus_x;
	char caption[40];
	char next_mood[12];
	char next_act[16];
	char next_choreo[16];
	char next_target[12];
	char next_move[12];
	char next_emote[12];
	int next_x;
	char next_caption[40];
	char ctx_tag[48];
	struct rig_clip clip;
};

/** @brief Register the hub.ai Lua subtable (enabled, request, poll, event) on the table at stack
 * top. */
void companion_ai_register_lua(struct lua_State *L);

#define COMPANION_MEMORY_MAX 2048

/** @brief Record a user or desk life event (pet, sip, focus, break, goal, rush) into daily
 * companion memory. */
void companion_ai_record_event(const char *kind);

/**
 * @brief Read a companion's Markdown memory/persona file (or built-in default if missing).
 * @param name Companion ID (letters, digits, '_' or '-').
 * @param out Destination buffer for NUL-terminated Markdown text.
 * @param capacity Size of @p out in bytes.
 * @return 0 on success, negative errno on invalid name or I/O error.
 */
int companion_ai_memory_read(const char *name, char *out, size_t capacity);

/**
 * @brief Save a companion's Markdown memory/persona file atomically to flash.
 * @param name Companion ID (letters, digits, '_' or '-').
 * @param text UTF-8/ASCII Markdown content.
 * @param length Byte length of @p text (must be <= COMPANION_MEMORY_MAX).
 * @return 0 on success, negative errno on invalid arguments or I/O error.
 */
int companion_ai_memory_write(const char *name, const char *text, size_t length);

/**
 * @brief Reset a companion's memory.md back to its default profile and return the default in @p
 * out.
 * @param name Companion ID.
 * @param out Destination buffer for the restored default Markdown.
 * @param capacity Size of @p out in bytes.
 * @return 0 on success, negative errno on error.
 */
int companion_ai_memory_reset(const char *name, char *out, size_t capacity);

/** @brief Return true when an AI provider is enabled and network is available. */
bool companion_ai_is_enabled(void);

/** @brief Start an asynchronous AI director request if idle. */
bool companion_ai_start(const char *name, const char *context);

/** @brief Take a completed 2-beat AI choreography if ready; returns true when @p out is filled. */
bool companion_ai_take_beat(struct companion_ai_beat *out);

/**
 * @brief Run a single live test call against the configured AI provider and return JSON status.
 * @param out Destination buffer for NUL-terminated JSON response.
 * @param capacity Size of @p out in bytes.
 * @return HTTP status code (200 on success, 400/502/503 on error).
 */
int companion_ai_test_json(char *out, size_t capacity);

#endif /* DESK_HUB_COMPANION_AI_H_ */
