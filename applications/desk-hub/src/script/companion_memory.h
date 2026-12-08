/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_COMPANION_MEMORY_H_
#define DESK_HUB_COMPANION_MEMORY_H_

#include <stddef.h>

#define COMPANION_MEMORY_MAX 2048

/** @brief Record a user or desk life event (pet, sip, focus, break, goal, rush, loss). */
void companion_memory_record_event(const char *kind);

/** @brief Snapshot daily life stats (bond/energy/curiosity/counters) into text and optional ints.
 */
void companion_memory_life_snapshot(char *out, size_t cap, int *bond_out, int *energy_out,
				    int *curiosity_out);

/** @brief Copy recent caption history ("a | b | c") into @p out. */
void companion_memory_history_text(char *out, size_t cap);

/** @brief Push a generated caption to recent history and gently decay curiosity. */
void companion_memory_record_caption(const char *caption);

/** @brief Format a fallback default Markdown persona when no file exists on flash. */
void companion_memory_format_default(const char *name, const char *acts, char *out, size_t cap);

/** @brief Read /data/memories/<name>.md or populate default persona text. */
int companion_memory_read(const char *name, const char *fallback_acts, char *out, size_t capacity);

/** @brief Atomically write /data/memories/<name>.md (length <= COMPANION_MEMORY_MAX). */
int companion_memory_write(const char *name, const char *text, size_t length);

/** @brief Reset /data/memories/<name>.md back to its default and return it in @p out. */
int companion_memory_reset(const char *name, const char *fallback_acts, char *out, size_t capacity);

#endif /* DESK_HUB_COMPANION_MEMORY_H_ */
