/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_STORE_H_
#define DESK_HUB_STORE_H_
#include <stddef.h>
#include <stdbool.h>
#define SCRIPT_SLOTS      8
#define SCRIPT_SOURCE_MAX 32768
#define SCRIPT_NAME_MAX   40

/** @brief Menu metadata for one persistent slot. The array index is the slot ID. */
struct script_slot_info {
	char name[SCRIPT_NAME_MAX];
	bool used;
};

/** @brief Initialize persistent app storage. UI thread only. */
int script_store_init(void);
/** @brief Copy a slot's source, including NUL, or return negative errno. Thread safe. */
int script_store_read(unsigned slot, char *source, size_t capacity);
/**
 * @brief Persist a slot before publishing its new source and revision. Thread safe.
 * @param slot Zero-based slot number.
 * @param source Source bytes without embedded NUL. May be NULL for deletion.
 * @param length Source byte count. Zero deletes the slot.
 * @return Zero on success or negative errno. A failed save preserves the in-memory slot.
 */
int script_store_write(unsigned slot, const char *source, size_t length);
/** @brief Copy display names and occupied flags, returning the store revision. Thread safe. */
unsigned script_store_list(struct script_slot_info slots[SCRIPT_SLOTS]);
/** @brief Return true if the slot currently contains source. Thread safe. */
bool script_store_contains(unsigned slot);
/** @brief Read the current revision without copying slot names. */
unsigned script_store_revision(void);
/** @brief Whether app storage was mounted successfully at startup. */
bool script_store_available(void);
/**
 * @brief Atomically write a file to LittleFS, skipping flash writes when content is unchanged.
 * @param path Destination path under /data.
 * @param data File payload bytes (may be NULL only when length is zero).
 * @param length Payload byte count.
 * @return Zero on success (including unchanged no-op) or negative errno.
 */
int script_store_write_file_atomic(const char *path, const char *data, size_t length);
#endif
