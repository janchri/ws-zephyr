/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "avatar_store.h"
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
#define LIFE_TMP  "/data/pet_life.tmp"

#ifdef CONFIG_BOARD_NATIVE_SIM
int desk_hub_native_reset_memory(const char *name);
#endif

LOG_MODULE_REGISTER(desk_hub_avatar_store);

static K_MUTEX_DEFINE(avatar_lock);
static char active_avatar[AVATAR_NAME_MAX];
static bool calm_mode;

static bool valid_id(const char *name)
{
	if (!name || !name[0]) {
		return false;
	}
	size_t n = strlen(name);
	if (n >= AVATAR_NAME_MAX) {
		return false;
	}
	for (size_t i = 0; i < n; ++i) {
		char c = name[i];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
		      c == '_' || c == '-')) {
			return false;
		}
	}
	return true;
}

static int compare_names(const void *a, const void *b)
{
	return strcmp((const char *)a, (const char *)b);
}

static bool avatar_exists(const char *name)
{
	if (!valid_id(name) || !script_store_available()) {
		return false;
	}
	char path[sizeof(AVATAR_DIR) + AVATAR_NAME_MAX + 6];
	snprintk(path, sizeof(path), AVATAR_DIR "/%s.lua", name);
	struct fs_dirent info;
	return fs_stat(path, &info) == 0 && info.type == FS_DIR_ENTRY_FILE &&
	       info.size <= SCRIPT_SOURCE_MAX;
}

static int load_setting(const char *key, size_t length, settings_read_cb read, void *arg,
			void *param)
{
	ARG_UNUSED(param);
	if (!strcmp(key, "active") && length > 0 && length < sizeof(active_avatar)) {
		char buf[AVATAR_NAME_MAX] = {0};
		int n = read(arg, buf, length);
		if (n == (int)length && valid_id(buf)) {
			memcpy(active_avatar, buf, length + 1);
		}
		return 0;
	}
	if (!strcmp(key, "calm") && length == 1) {
		uint8_t val = 0;
		if (read(arg, &val, 1) == 1) {
			calm_mode = val != 0;
		}
		return 0;
	}
	return 0;
}

int avatar_store_init(void)
{
	k_mutex_lock(&avatar_lock, K_FOREVER);
	active_avatar[0] = 0;
	calm_mode = false;
	int ret = settings_load_subtree_direct("desk_avatar", load_setting, NULL);
	k_mutex_unlock(&avatar_lock);
	if (ret && ret != -ENOENT) {
		LOG_WRN("Failed to load avatar preferences (%d)", ret);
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
		if (!valid_id(id)) {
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
	if (!valid_id(name) || !source || !capacity) {
		return -EINVAL;
	}
	if (!script_store_available()) {
		return -ENODEV;
	}
	char path[sizeof(AVATAR_DIR) + AVATAR_NAME_MAX + 6];
	snprintk(path, sizeof(path), AVATAR_DIR "/%s.lua", name);
	struct fs_dirent info;
	int ret = fs_stat(path, &info);
	if (ret) {
		return ret;
	}
	if (info.type != FS_DIR_ENTRY_FILE || info.size > SCRIPT_SOURCE_MAX ||
	    info.size >= capacity) {
		return -ENOSPC;
	}
	struct fs_file_t file;
	fs_file_t_init(&file);
	ret = fs_open(&file, path, FS_O_READ);
	if (ret) {
		return ret;
	}
	ssize_t n = fs_read(&file, source, info.size);
	ret = n < 0 ? (int)n : (size_t)n != info.size ? -EIO : 0;
	if (!ret && memchr(source, 0, info.size)) {
		ret = -EINVAL;
	}
	if (!ret) {
		source[info.size] = 0;
	}
	int close_ret = fs_close(&file);
	return ret ? ret : close_ret;
}

int avatar_store_write(const char *name, const char *source, size_t length)
{
	if (!valid_id(name) || length > SCRIPT_SOURCE_MAX ||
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
	char tmp[sizeof(AVATAR_DIR) + AVATAR_NAME_MAX + 6];
	snprintk(path, sizeof(path), AVATAR_DIR "/%s.lua", name);
	snprintk(tmp, sizeof(tmp), AVATAR_DIR "/%s.tmp", name);

	k_mutex_lock(&avatar_lock, K_FOREVER);
	if (!length) {
		struct fs_dirent info;
		ret = fs_stat(path, &info) == 0 ? fs_unlink(path) : -ENOENT;
		if (!ret && !strcmp(active_avatar, name)) {
			active_avatar[0] = 0;
		}
		k_mutex_unlock(&avatar_lock);
		return ret;
	}
	struct fs_file_t file;
	fs_file_t_init(&file);
	ret = fs_open(&file, tmp, FS_O_CREATE | FS_O_WRITE | FS_O_TRUNC);
	if (!ret) {
		ssize_t n = fs_write(&file, source, length);
		ret = n < 0 ? (int)n : (size_t)n != length ? -EIO : fs_sync(&file);
		int close_ret = fs_close(&file);
		if (!ret) {
			ret = close_ret;
		}
	}
	if (!ret) {
		struct fs_dirent info;
		if (fs_stat(path, &info) == 0) {
			(void)fs_unlink(path);
		}
		ret = fs_rename(tmp, path);
	}
	if (ret) {
		(void)fs_unlink(tmp);
	}
	k_mutex_unlock(&avatar_lock);
	return ret;
}

int avatar_store_get_active(char *name, size_t capacity)
{
	if (!name || !capacity) {
		return -EINVAL;
	}
	k_mutex_lock(&avatar_lock, K_FOREVER);
	bool ok = active_avatar[0] && avatar_exists(active_avatar);
	if (ok) {
		snprintk(name, capacity, "%s", active_avatar);
	}
	k_mutex_unlock(&avatar_lock);
	if (ok) {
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
	k_mutex_lock(&avatar_lock, K_FOREVER);
	snprintk(active_avatar, sizeof(active_avatar), "%s", name);
	int ret = settings_save_one("desk_avatar/active", active_avatar, strlen(active_avatar));
	k_mutex_unlock(&avatar_lock);
	return ret;
}

bool avatar_store_get_calm(void)
{
	k_mutex_lock(&avatar_lock, K_FOREVER);
	bool val = calm_mode;
	k_mutex_unlock(&avatar_lock);
	return val;
}

int avatar_store_set_calm(bool calm)
{
	k_mutex_lock(&avatar_lock, K_FOREVER);
	calm_mode = calm;
	uint8_t val = calm ? 1 : 0;
	int ret = settings_save_one("desk_avatar/calm", &val, sizeof(val));
	k_mutex_unlock(&avatar_lock);
	return ret;
}

static int atomic_write_locked(const char *path, const char *tmp, const char *text, size_t length)
{
	struct fs_file_t f;
	fs_file_t_init(&f);
	int ret = fs_open(&f, tmp, FS_O_CREATE | FS_O_WRITE | FS_O_TRUNC);
	if (!ret) {
		ssize_t n = length ? fs_write(&f, text, length) : 0;
		ret = (n == (ssize_t)length) ? fs_sync(&f) : -EIO;
		int cret = fs_close(&f);
		if (!ret) {
			ret = cret;
		}
	}
	if (!ret) {
		(void)fs_unlink(path);
		ret = fs_rename(tmp, path);
	}
	if (ret) {
		(void)fs_unlink(tmp);
	}
	return ret;
}

int avatar_store_memory_read(const char *name, char *out, size_t capacity)
{
	if (!valid_id(name) || !out || capacity < 32) {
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
	if (!valid_id(name) || (!text && length > 0) || length > COMPANION_MEMORY_MAX) {
		return -EINVAL;
	}
	char path[96], tmp[104];
	snprintk(path, sizeof(path), MEM_DIR "/%s.md", name);
	snprintk(tmp, sizeof(tmp), MEM_DIR "/%s.tmp", name);
	k_mutex_lock(&avatar_lock, K_FOREVER);
	int ret = fs_mkdir(MEM_DIR);
	if (!ret || ret == -EEXIST) {
		ret = atomic_write_locked(path, tmp, text, length);
	}
	k_mutex_unlock(&avatar_lock);
	return ret;
}

int avatar_store_memory_reset(const char *name, char *out, size_t capacity)
{
	if (!valid_id(name) || !out || capacity < 32) {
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
	int ret = atomic_write_locked(LIFE_PATH, LIFE_TMP, text, length);
	k_mutex_unlock(&avatar_lock);
	return ret;
}
