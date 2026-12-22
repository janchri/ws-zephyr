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
/**
 * @brief Read a NUL-free text/Lua file from LittleFS into a NUL-terminated buffer. Thread safe.
 * @param path Source path under /data.
 * @param out Destination buffer.
 * @param capacity Size of out in bytes (must exceed file size for NUL terminator).
 * @param max_size Maximum permitted file size in bytes.
 * @return Zero on success or negative errno (-ENOENT, -ENOSPC, -EINVAL, -EIO, -ENODEV).
 */
int script_store_read_file(const char *path, char *out, size_t capacity, size_t max_size);
/**
 * @brief Return true when name is 1..(max_len - 1) ASCII [A-Za-z0-9_-] characters.
 */
bool script_valid_id(const char *name, size_t max_len);
/**
 * @brief Decode application/x-www-form-urlencoded bytes into a NUL-terminated buffer.
 * @param dst Destination buffer.
 * @param cap Size of dst in bytes.
 * @param src Encoded source bytes.
 * @param len Byte count of src.
 * @param strict When true, reject malformed percent escapes, NUL bytes, or truncation with -EINVAL.
 * @return Zero on success or -EINVAL when strict validation fails.
 */
int script_url_decode(char *dst, size_t cap, const char *src, size_t len, bool strict);
#endif
