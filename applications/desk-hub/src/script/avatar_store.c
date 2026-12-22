/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "avatar_store.h"
#include "hub_config.h"
#include "store.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <zephyr/fs/fs.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>

#define MEM_DIR   "/data/memories"
#define LIFE_PATH "/data/pet_life.cfg"

#ifdef CONFIG_BOARD_NATIVE_SIM
int desk_hub_native_reset_memory(const char *name);
#endif

LOG_MODULE_REGISTER(desk_hub_avatar_store);

static K_MUTEX_DEFINE(avatar_lock);

static int compare_names(const void *a, const void *b)
{
	return strcmp((const char *)a, (const char *)b);
}

static bool avatar_exists(const char *name)
{
	if (!script_valid_id(name, AVATAR_NAME_MAX) || !script_store_available()) {
		return false;
	}
	char path[sizeof(AVATAR_DIR) + AVATAR_NAME_MAX + 6];
	snprintk(path, sizeof(path), AVATAR_DIR "/%s.lua", name);
	struct fs_dirent info;
	return fs_stat(path, &info) == 0 && info.type == FS_DIR_ENTRY_FILE &&
	       info.size <= SCRIPT_SOURCE_MAX;
}

struct legacy_avatar_prefs {
	char active[AVATAR_NAME_MAX];
	bool has_active;
	bool calm;
	bool has_calm;
};

static int load_legacy_setting(const char *key, size_t length, settings_read_cb read, void *arg,
			       void *param)
{
	struct legacy_avatar_prefs *p = param;
	if (!strcmp(key, "active") && length > 0 && length < sizeof(p->active)) {
		char buf[AVATAR_NAME_MAX] = {0};
		int n = read(arg, buf, length);
		if (n == (int)length && script_valid_id(buf, AVATAR_NAME_MAX)) {
			memcpy(p->active, buf, length + 1);
			p->has_active = true;
		}
		return 0;
	}
	if (!strcmp(key, "calm") && length == 1) {
		uint8_t val = 0;
		if (read(arg, &val, 1) == 1) {
			p->calm = val != 0;
			p->has_calm = true;
		}
		return 0;
	}
	return 0;
}

int avatar_store_init(void)
{
	char cur[AVATAR_NAME_MAX] = {0};
	hub_config_get_avatar(cur, sizeof(cur));
	if (cur[0]) {
		return 0;
	}
	/* One-time fallback from legacy NVS desk_avatar settings into /data/hub.cfg. */
	struct legacy_avatar_prefs legacy = {0};
	int ret = settings_load_subtree_direct("desk_avatar", load_legacy_setting, &legacy);
	if (ret && ret != -ENOENT) {
		LOG_WRN("Failed to load legacy avatar preferences (%d)", ret);
	}
	if (legacy.has_active && avatar_exists(legacy.active)) {
		(void)hub_config_set_avatar(legacy.active);
	}
	if (legacy.has_calm) {
		(void)hub_config_set_calm(legacy.calm);
	}
	return 0;
}

size_t avatar_store_list(char names[][AVATAR_NAME_MAX], size_t max_count)
{
	if (!names || !max_count || !script_store_available()) {
		return 0;
	}
	struct fs_dir_t dir;
	struct fs_dirent entry;
	fs_dir_t_init(&dir);
	if (fs_opendir(&dir, AVATAR_DIR) != 0) {
		return 0;
	}
	size_t count = 0;
	while (count < max_count && fs_readdir(&dir, &entry) == 0 && entry.name[0]) {
		if (entry.type != FS_DIR_ENTRY_FILE || entry.size > SCRIPT_SOURCE_MAX) {
			continue;
		}
		size_t n = strlen(entry.name);
		if (n <= 4 || n - 4 >= AVATAR_NAME_MAX || strcasecmp(entry.name + n - 4, ".lua")) {
			continue;
		}
		char id[AVATAR_NAME_MAX];
		memcpy(id, entry.name, n - 4);
		id[n - 4] = 0;
		if (!script_valid_id(id, AVATAR_NAME_MAX)) {
			continue;
		}
		memcpy(names[count++], id, n - 3);
	}
	(void)fs_closedir(&dir);
	if (count > 1) {
		qsort(names, count, AVATAR_NAME_MAX, compare_names);
	}
	return count;
}

int avatar_store_read(const char *name, char *source, size_t capacity)
{
	if (!script_valid_id(name, AVATAR_NAME_MAX) || !source || !capacity) {
		return -EINVAL;
	}
	char path[sizeof(AVATAR_DIR) + AVATAR_NAME_MAX + 6];
	snprintk(path, sizeof(path), AVATAR_DIR "/%s.lua", name);
	return script_store_read_file(path, source, capacity, SCRIPT_SOURCE_MAX);
}

int avatar_store_write(const char *name, const char *source, size_t length)
{
	if (!script_valid_id(name, AVATAR_NAME_MAX) || length > SCRIPT_SOURCE_MAX ||
	    (length && (!source || memchr(source, 0, length)))) {
		return -EINVAL;
	}
	if (!script_store_available()) {
		return -ENODEV;
	}
	int ret = fs_mkdir(AVATAR_DIR);
	if (ret && ret != -EEXIST) {
		return ret;
	}
	char path[sizeof(AVATAR_DIR) + AVATAR_NAME_MAX + 6];
	snprintk(path, sizeof(path), AVATAR_DIR "/%s.lua", name);

	k_mutex_lock(&avatar_lock, K_FOREVER);
	if (!length) {
		struct fs_dirent info;
		ret = fs_stat(path, &info) == 0 ? fs_unlink(path) : -ENOENT;
		char cur[AVATAR_NAME_MAX] = {0};
		hub_config_get_avatar(cur, sizeof(cur));
		if (!ret && !strcmp(cur, name)) {
			(void)hub_config_set_avatar("");
		}
		k_mutex_unlock(&avatar_lock);
		return ret;
	}
	ret = script_store_write_file_atomic(path, source, length);
	k_mutex_unlock(&avatar_lock);
	return ret;
}

int avatar_store_get_active(char *name, size_t capacity)
{
	if (!name || !capacity) {
		return -EINVAL;
	}
	char cur[AVATAR_NAME_MAX] = {0};
	hub_config_get_avatar(cur, sizeof(cur));
	if (cur[0] && avatar_exists(cur)) {
		snprintk(name, capacity, "%s", cur);
		return 0;
	}
	char all[AVATAR_LIST_MAX][AVATAR_NAME_MAX];
	if (avatar_store_list(all, ARRAY_SIZE(all)) == 0) {
		return -ENOENT;
	}
	snprintk(name, capacity, "%s", all[0]);
	return 0;
}

int avatar_store_set_active(const char *name)
{
	if (!avatar_exists(name)) {
		return -ENOENT;
	}
	return hub_config_set_avatar(name);
}

bool avatar_store_get_calm(void)
{
	return hub_config_get_calm();
}

int avatar_store_set_calm(bool calm)
{
	return hub_config_set_calm(calm);
}

int avatar_store_memory_read(const char *name, char *out, size_t capacity)
{
	if (!script_valid_id(name, AVATAR_NAME_MAX) || !out || capacity < 32) {
		return -EINVAL;
	}
	char path[96];
	snprintk(path, sizeof(path), MEM_DIR "/%s.md", name);
	k_mutex_lock(&avatar_lock, K_FOREVER);
	struct fs_file_t f;
	fs_file_t_init(&f);
	if (fs_open(&f, path, FS_O_READ) == 0) {
		size_t cap = MIN(capacity - 1, (size_t)COMPANION_MEMORY_MAX);
		ssize_t n = fs_read(&f, out, cap);
		(void)fs_close(&f);
		k_mutex_unlock(&avatar_lock);
		if (n > 0) {
			out[n] = '\0';
			return 0;
		}
	} else {
		k_mutex_unlock(&avatar_lock);
	}
	snprintf(out, capacity,
		 "# %s\n"
		 "Role: A witty, expressive 1-bit pixel desk companion.\n\n"
		 "## Behavior\n"
		 "- Keep captions <= 28 ASCII characters, fresh and in character.\n\n"
		 "## Habits & Rules\n"
		 "- Calm during Pomodoro focus and late at night (22:00-06:00).\n"
		 "- Energetic on breaks, wins, and urgent transit.\n"
		 "- Empathetic and low-key when favorite teams trail or lose.\n\n"
		 "## Notes About My Human\n"
		 "- Add your name, inside jokes, or custom reminders here.\n",
		 name);
	return 0;
}

int avatar_store_memory_write(const char *name, const char *text, size_t length)
{
	if (!script_valid_id(name, AVATAR_NAME_MAX) || (!text && length > 0) ||
	    length > COMPANION_MEMORY_MAX) {
		return -EINVAL;
	}
	char path[96];
	snprintk(path, sizeof(path), MEM_DIR "/%s.md", name);
	k_mutex_lock(&avatar_lock, K_FOREVER);
	int ret = fs_mkdir(MEM_DIR);
	if (!ret || ret == -EEXIST) {
		ret = script_store_write_file_atomic(path, text, length);
	}
	k_mutex_unlock(&avatar_lock);
	return ret;
}

int avatar_store_memory_reset(const char *name, char *out, size_t capacity)
{
	if (!script_valid_id(name, AVATAR_NAME_MAX) || !out || capacity < 32) {
		return -EINVAL;
	}
	char path[96];
	snprintk(path, sizeof(path), MEM_DIR "/%s.md", name);
	k_mutex_lock(&avatar_lock, K_FOREVER);
	(void)fs_unlink(path);
#ifdef CONFIG_BOARD_NATIVE_SIM
	(void)desk_hub_native_reset_memory(name);
#endif
	k_mutex_unlock(&avatar_lock);
	return avatar_store_memory_read(name, out, capacity);
}

int avatar_store_life_read(char *out, size_t capacity)
{
	if (!out || capacity < 2 || !script_store_available()) {
		return -EINVAL;
	}
	k_mutex_lock(&avatar_lock, K_FOREVER);
	struct fs_file_t f;
	fs_file_t_init(&f);
	int ret = fs_open(&f, LIFE_PATH, FS_O_READ);
	if (!ret) {
		size_t cap = MIN(capacity - 1, (size_t)COMPANION_LIFE_MAX);
		ssize_t n = fs_read(&f, out, cap);
		(void)fs_close(&f);
		if (n >= 0) {
			out[n] = '\0';
		} else {
			ret = (int)n;
		}
	}
	k_mutex_unlock(&avatar_lock);
	return ret;
}

int avatar_store_life_write(const char *text, size_t length)
{
	if ((!text && length > 0) || length > COMPANION_LIFE_MAX || !script_store_available()) {
		return -EINVAL;
	}
	k_mutex_lock(&avatar_lock, K_FOREVER);
	int ret = script_store_write_file_atomic(LIFE_PATH, text, length);
	k_mutex_unlock(&avatar_lock);
	return ret;
}
