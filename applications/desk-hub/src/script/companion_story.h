/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_COMPANION_STORY_H_
#define DESK_HUB_COMPANION_STORY_H_

#include "companion_ai.h"

#include <stdbool.h>
#include <stddef.h>

/** @brief High-level app situational cue driving prompt constraints and post-parse guardrails. */
enum story_cue {
	CUE_OPEN = 0,
	CUE_SAD,
	CUE_WORRIED,
	CUE_PANIC,
	CUE_HURRY,
	CUE_CHEER,
	CUE_QUIET,
	CUE_NIGHT,
	CUE_RAIN,
};

/** @brief Classify a Desk Hub telemetry string ("app=...;cue=...;tag=...") into a story cue. */
enum story_cue companion_story_classify_cue(const char *ctx);

/** @brief Return canonical cue key ("open", "sad", "worried", "panic", ...). */
const char *companion_story_cue_name(enum story_cue cue);

/** @brief Extract the "tag=..." token from a telemetry string, or empty string if absent. */
void companion_story_extract_tag(const char *ctx, char *out, size_t cap);

/** @brief Return pipe-separated allowed moods for a given cue. */
const char *companion_story_allowed_moods(enum story_cue cue);

/** @brief Return pipe-separated allowed choreography motifs for a given cue. */
const char *companion_story_allowed_choreos(enum story_cue cue);

/** @brief Return the concise natural-language story direction rule for a given cue. */
const char *companion_story_rule(enum story_cue cue);

/** @brief Escape a UTF-8/ASCII string for safe embedding inside a JSON string literal. */
size_t companion_story_json_escape(char *dst, size_t cap, const char *src);

/** @brief Sanitize UTF-8 text (including German umlauts & smart punctuation) into clean ASCII. */
void companion_story_clean_ascii(char *dst, size_t cap, const char *src);

/** @brief String- and depth-aware JSON key lookup returning pointer right after ':'. */
const char *companion_story_find_json_val(const char *json, const char *key, int target_depth);

/** @brief Extract and unescape a JSON string field value by key. */
bool companion_story_extract_json_str(const char *json, const char *key, char *out, size_t cap);

/**
 * @brief Build an OpenAI-compatible chat-completions JSON payload for a 2-beat story request.
 * @return Number of bytes written, or negative on truncation/error.
 */
int companion_story_build_request(char *out, size_t cap, const char *model, enum story_cue cue,
				  const char *cue_acts, const char *esc_mem, const char *esc_ctx,
				  const char *esc_life, const char *esc_hist);

/**
 * @brief Enforce mood/act/choreography coherence for both beats against the active story cue.
 * @param cue Active situational cue.
 * @param cue_acts Pipe-separated acts allowed for this cue (may be empty).
 * @param beat Beat struct to normalize in place.
 */
void companion_story_enforce_beat(enum story_cue cue, const char *cue_acts,
				  struct companion_ai_beat *beat);

/**
 * @brief Parse an OpenAI-compatible HTTP response JSON into a coherent 2-beat story.
 * @param resp_json Full HTTP JSON body returned by the LLM provider.
 * @param ctx Original telemetry context (used for cue classification and ctx_tag extraction).
 * @param cue_acts Pipe-separated acts allowed for this cue (from active avatar / fallback).
 * @param all_acts Pipe-separated acts known by this avatar (from active avatar / fallback).
 * @param content_scratch Caller-provided scratch buffer for extracted message.content.
 * @param content_cap Capacity of @p content_scratch.
 * @param out Destination parsed beat.
 * @param err_out Optional buffer receiving human-readable failure reason.
 * @param err_cap Capacity of @p err_out.
 * @return True on valid parsed beat, false on format/empty error.
 */
bool companion_story_parse_response(const char *resp_json, const char *ctx, const char *cue_acts,
				    const char *all_acts, char *content_scratch, size_t content_cap,
				    struct companion_ai_beat *out, char *err_out, size_t err_cap);

#endif /* DESK_HUB_COMPANION_STORY_H_ */
