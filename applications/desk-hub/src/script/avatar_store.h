/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#ifndef DESK_HUB_AVATAR_STORE_H_
#define DESK_HUB_AVATAR_STORE_H_

#include <stdbool.h>
#include <stddef.h>

#define AVATAR_DIR           "/data/avatars"
#define AVATAR_NAME_MAX      32
#define AVATAR_LIST_MAX      32
#define COMPANION_MEMORY_MAX 2048
#define COMPANION_LIFE_MAX   512

/**
 * @brief Load persisted companion preferences from /data/hub.cfg (with one-time legacy NVS
 * migration). UI thread only.
 */
int avatar_store_init(void);

/**
 * @brief List available avatar IDs from /data/avatars/ in sorted order.
 * @param names Output array receiving NUL-terminated avatar IDs (without .lua).
 * @param max_count Capacity of the names array.
 * @return Number of discovered avatars.
 */
size_t avatar_store_list(char names[][AVATAR_NAME_MAX], size_t max_count);

/**
 * @brief Read an avatar's Lua source from /data/avatars/<name>.lua.
 * @param name Avatar ID containing only ASCII letters, digits, '_' or '-'.
 * @param source Output buffer receiving NUL-terminated Lua source.
 * @param capacity Output buffer size in bytes.
 * @return Zero on success or negative errno.
 */
int avatar_store_read(const char *name, char *source, size_t capacity);

/**
 * @brief Save or delete an avatar Lua file in /data/avatars/<name>.lua.
 * @param name Avatar ID containing only ASCII letters, digits, '_' or '-'.
 * @param source Lua source bytes without embedded NUL. May be NULL when length is zero.
 * @param length Byte count (<= SCRIPT_SOURCE_MAX). Zero deletes the avatar.
 * @return Zero on success or negative errno.
 */
int avatar_store_write(const char *name, const char *source, size_t length);

/**
 * @brief Copy the active avatar ID, falling back to the first installed avatar.
 * @param name Output buffer receiving the NUL-terminated avatar ID.
 * @param capacity Output buffer size in bytes.
 * @return Zero on success or -ENOENT when no avatars are installed.
 */
int avatar_store_get_active(char *name, size_t capacity);

/**
 * @brief Persist the active avatar ID in /data/hub.cfg.
 * @param name Valid avatar ID present in /data/avatars/.
 * @return Zero on success or negative errno.
 */
int avatar_store_set_active(const char *name);

/** @brief Return whether companions start in calm pacing mode. */
bool avatar_store_get_calm(void);

/** @brief Persist calm pacing preference in /data/hub.cfg. */
int avatar_store_set_calm(bool calm);

/** @brief Read /data/memories/<name>.md, falling back to a default personality prompt. */
int avatar_store_memory_read(const char *name, char *out, size_t capacity);

/** @brief Save /data/memories/<name>.md atomically (max COMPANION_MEMORY_MAX bytes). */
int avatar_store_memory_write(const char *name, const char *text, size_t length);

/** @brief Reset /data/memories/<name>.md to its seeded/default text and read it into @p out. */
int avatar_store_memory_reset(const char *name, char *out, size_t capacity);

/** @brief Read persisted companion life stats (/data/pet_life.cfg). */
int avatar_store_life_read(char *out, size_t capacity);

/** @brief Persist companion life stats (/data/pet_life.cfg) atomically. */
int avatar_store_life_write(const char *text, size_t length);

#endif
