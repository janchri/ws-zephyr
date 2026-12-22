/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 * SPDX-License-Identifier: Apache-2.0
 */
#include "store.h"
#include "avatar_store.h"
#include "hub_config.h"
#include "script_memory.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/fs/littlefs.h>
#include <zephyr/storage/flash_map.h>
#include <zephyr/fs/fs.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/atomic.h>

LOG_MODULE_REGISTER(desk_hub_store);
#define APP_DIR          "/data/APPS"
#define MIGRATION_MARKER APP_DIR "/MIGRATE.OK"
#define LEGACY_MAX       4096
FS_LITTLEFS_DECLARE_DEFAULT_CONFIG(desk_fs);
static struct fs_mount_t mount = {
	.type = FS_LITTLEFS,
	.mnt_point = "/data",
	.fs_data = &desk_fs,
	.storage_dev = (void *)PARTITION_ID(desk_storage_partition),
	.flags = FS_MOUNT_FLAG_NO_FORMAT,
};
#ifdef CONFIG_BOARD_NATIVE_SIM
/* Only format a truly empty simulator partition, never an unknown filesystem. */
static int format_empty_simulator_storage(void)
{
	const struct flash_area *area;
	int ret = flash_area_open(PARTITION_ID(desk_storage_partition), &area);
	if (ret) {
		return ret;
	}
	uint8_t buf[1024];
	for (off_t off = 0; off < area->fa_size; off += sizeof(buf)) {
		ret = flash_area_read(area, off, buf, sizeof(buf));
		if (ret) {
			break;
		}
		for (size_t i = 0; i < sizeof(buf); ++i) {
			if (buf[i] != 0xff) {
				ret = -EINVAL;
				goto done;
			}
		}
	}
done:
	flash_area_close(area);
	return ret ? ret : fs_mkfs(FS_LITTLEFS, PARTITION_ID(desk_storage_partition), NULL, 0);
}
#endif
static atomic_t revision;
static K_MUTEX_DEFINE(store_lock);
static bool available;
#ifdef CONFIG_BOARD_NATIVE_SIM
int desk_hub_native_website_init(void);
#endif

static void path_for(char *path, size_t size, unsigned slot, const char *extension)
{
	snprintk(path, size, APP_DIR "/APP%u.%s", slot, extension);
}
static bool exists(const char *path)
{
	struct fs_dirent entry;
	return fs_stat(path, &entry) == 0 && entry.type == FS_DIR_ENTRY_FILE;
}
static struct fs_dirent match_entry;
static uint8_t match_buf[256];
static char atomic_tmp[128];

static bool file_matches_locked(const char *path, const char *data, size_t length)
{
	if (fs_stat(path, &match_entry) != 0 || match_entry.type != FS_DIR_ENTRY_FILE ||
	    match_entry.size != length) {
		return false;
	}
	if (length == 0) {
		return true;
	}
	struct fs_file_t f;
	fs_file_t_init(&f);
	if (fs_open(&f, path, FS_O_READ) != 0) {
		return false;
	}
	size_t offset = 0;
	bool same = true;
	while (offset < length) {
		size_t chunk = MIN(sizeof(match_buf), length - offset);
		ssize_t n = fs_read(&f, match_buf, chunk);
		if (n != (ssize_t)chunk || memcmp(match_buf, data + offset, chunk) != 0) {
			same = false;
			break;
		}
		offset += chunk;
	}
	(void)fs_close(&f);
	return same;
}
static int write_file_atomic_locked(const char *path, const char *data, size_t length)
{
	size_t path_len = strlen(path);
	if (path_len == 0 || path_len + 5 > sizeof(atomic_tmp)) {
		return -ENAMETOOLONG;
	}
	if (file_matches_locked(path, data, length)) {
		return 0;
	}
	snprintk(atomic_tmp, sizeof(atomic_tmp), "%s.tmp", path);
	struct fs_file_t f;
	fs_file_t_init(&f);
	int ret = fs_open(&f, atomic_tmp, FS_O_CREATE | FS_O_WRITE | FS_O_TRUNC);
	if (!ret) {
		ssize_t n = length ? fs_write(&f, data, length) : 0;
		ret = n < 0 ? (int)n : (size_t)n != length ? -EIO : fs_sync(&f);
		int close_ret = fs_close(&f);
		if (!ret) {
			ret = close_ret;
		}
	}
	if (!ret) {
		/* LittleFS lfs_rename atomically replaces an existing destination without unlink.
		 */
		ret = fs_rename(atomic_tmp, path);
	}
	if (ret) {
		(void)fs_unlink(atomic_tmp);
	}
	return ret;
}

int script_store_write_file_atomic(const char *path, const char *data, size_t length)
{
	if (!path || (!data && length > 0)) {
		return -EINVAL;
	}
	if (!available) {
		return -ENODEV;
	}
	k_mutex_lock(&store_lock, K_FOREVER);
	int ret = write_file_atomic_locked(path, data, length);
	k_mutex_unlock(&store_lock);
	return ret;
}

static int read_file_locked(const char *path, char *out, size_t capacity, size_t max_size)
{
	struct fs_dirent info;
	int ret = fs_stat(path, &info);
	if (ret) {
		return ret;
	}
	if (info.type != FS_DIR_ENTRY_FILE || info.size > max_size || info.size >= capacity) {
		return -ENOSPC;
	}
	struct fs_file_t f;
	fs_file_t_init(&f);
	ret = fs_open(&f, path, FS_O_READ);
	if (ret) {
		return ret;
	}
	ssize_t n = fs_read(&f, out, info.size);
	ret = n < 0 ? (int)n : (size_t)n != info.size ? -EIO : 0;
	if (!ret && memchr(out, 0, info.size)) {
		ret = -EINVAL;
	}
	if (!ret) {
		out[info.size] = '\0';
	}
	int close_ret = fs_close(&f);
	return ret ? ret : close_ret;
}

int script_store_read_file(const char *path, char *out, size_t capacity, size_t max_size)
{
	if (!path || !out || !capacity) {
		return -EINVAL;
	}
	if (!available) {
		return -ENODEV;
	}
	k_mutex_lock(&store_lock, K_FOREVER);
	int ret = read_file_locked(path, out, capacity, max_size);
	k_mutex_unlock(&store_lock);
	return ret;
}

bool script_valid_id(const char *name, size_t max_len)
{
	if (!name || !name[0] || max_len < 2) {
		return false;
	}
	size_t n = 0;
	for (; name[n]; ++n) {
		char c = name[n];
		if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') ||
		      c == '_' || c == '-')) {
			return false;
		}
		if (n + 1 >= max_len) {
			return false;
		}
	}
	return n >= 1;
}

static int hex_nibble(char c)
{
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'a' && c <= 'f') {
		return c - 'a' + 10;
	}
	if (c >= 'A' && c <= 'F') {
		return c - 'A' + 10;
	}
	return -1;
}

int script_url_decode(char *dst, size_t cap, const char *src, size_t len, bool strict)
{
	if (!dst || !cap || (!src && len > 0)) {
		return -EINVAL;
	}
	size_t out = 0;
	for (size_t i = 0; i < len; ++i) {
		unsigned char c = (unsigned char)src[i];
		if (c == '+') {
			c = ' ';
		} else if (c == '%') {
			if (i + 2 >= len) {
				if (strict) {
					return -EINVAL;
				}
				break;
			}
			int hi = hex_nibble(src[i + 1]);
			int lo = hex_nibble(src[i + 2]);
			if (hi < 0 || lo < 0) {
				if (strict) {
					return -EINVAL;
				}
				continue;
			}
			c = (unsigned char)((hi << 4) | lo);
			i += 2;
		}
		if (strict && !c) {
			return -EINVAL;
		}
		if (out + 1 >= cap) {
			if (strict) {
				return -EINVAL;
			}
			break;
		}
		dst[out++] = (char)c;
	}
	dst[out] = '\0';
	return 0;
}

static int recover_slot(unsigned slot)
{
	char file[32], tmp[32], backup[32];
	path_for(file, sizeof(file), slot, "LUA");
	path_for(tmp, sizeof(tmp), slot, "TMP");
	path_for(backup, sizeof(backup), slot, "BAK");
	if (exists(backup)) {
		int ret = exists(file) ? fs_unlink(backup) : fs_rename(backup, file);
		if (ret) {
			return ret;
		}
	}
	return exists(tmp) ? fs_unlink(tmp) : 0;
}

static int write_slot(unsigned slot, const char *source, size_t length)
{
	char file[32];
	path_for(file, sizeof(file), slot, "LUA");
	int ret = recover_slot(slot);
	if (ret) {
		return ret;
	}
	if (!length) {
		return exists(file) ? fs_unlink(file) : 0;
	}
	return write_file_atomic_locked(file, source, length);
}
unsigned script_store_revision(void)
{
	return atomic_get(&revision);
}
bool script_store_available(void)
{
	return available;
}
int script_store_read(unsigned slot, char *source, size_t capacity)
{
	if (slot >= SCRIPT_SLOTS || !source || !capacity) {
		return -EINVAL;
	}
	char file[32];
	path_for(file, sizeof(file), slot, "LUA");
	return script_store_read_file(file, source, capacity, SCRIPT_SOURCE_MAX);
}
int script_store_write(unsigned slot, const char *source, size_t length)
{
	if (slot >= SCRIPT_SLOTS || length > SCRIPT_SOURCE_MAX ||
	    (length && (!source || memchr(source, 0, length)))) {
		return -EINVAL;
	}
	if (!available) {
		return -ENODEV;
	}
	k_mutex_lock(&store_lock, K_FOREVER);
	int ret = write_slot(slot, source, length);
	if (!ret) {
		atomic_inc(&revision);
	}
	k_mutex_unlock(&store_lock);
	return ret;
}
bool script_store_contains(unsigned slot)
{
	if (!available || slot >= SCRIPT_SLOTS) {
		return false;
	}
	char file[32];
	path_for(file, sizeof(file), slot, "LUA");
	k_mutex_lock(&store_lock, K_FOREVER);
	bool used = exists(file);
	k_mutex_unlock(&store_lock);
	return used;
}
unsigned script_store_list(struct script_slot_info slots[SCRIPT_SLOTS])
{
	k_mutex_lock(&store_lock, K_FOREVER);
	for (unsigned i = 0; i < SCRIPT_SLOTS; ++i) {
		char path[32], header[SCRIPT_NAME_MAX + 9] = {0};
		path_for(path, sizeof(path), i, "LUA");
		slots[i].used = available && exists(path);
		if (slots[i].used) {
			struct fs_file_t f;
			fs_file_t_init(&f);
			if (!fs_open(&f, path, FS_O_READ)) {
				ssize_t n = fs_read(&f, header, sizeof(header) - 1);
				if (n < 0) {
					header[0] = 0;
				}
				(void)fs_close(&f);
			}
		}
		const char *name = strncmp(header, "-- Name: ", 9) ? "Untitled" : header + 9;
		size_t n = MIN(strcspn(name, "\r\n"), SCRIPT_NAME_MAX - 1);
		for (size_t j = 0; j < n; ++j) {
			unsigned char c = name[j];
			slots[i].name[j] = c >= 32 && c < 127 && c != '"' && c != '\\' ? c : '?';
		}
		slots[i].name[n] = 0;
	}
	unsigned result = script_store_revision();
	k_mutex_unlock(&store_lock);
	return result;
}
static int import_legacy(const char *key, size_t length, settings_read_cb read, void *arg,
			 void *param)
{
	ARG_UNUSED(param);
	if (key[0] < '0' || key[0] >= '0' + SCRIPT_SLOTS || key[1] || length > LEGACY_MAX) {
		return -EINVAL;
	}
	unsigned slot = key[0] - '0';
	char file[32];
	path_for(file, sizeof(file), slot, "LUA");
	if (!length || exists(file)) {
		return 0;
	}
	char *buf = k_malloc(length);
	if (!buf) {
		return -ENOMEM;
	}
	int n = read(arg, buf, length);
	int ret = n < 0 ? n : (size_t)n != length ? -EIO : write_slot(slot, buf, length);
	k_free(buf);
	return ret;
}
int script_store_init(void)
{
	int ret = settings_subsys_init();
	if (ret) {
		return ret;
	}
	ret = fs_mount(&mount);
#ifdef CONFIG_BOARD_NATIVE_SIM
	if (ret && !format_empty_simulator_storage()) {
		ret = fs_mount(&mount);
	}
#endif
	if (ret) {
		LOG_WRN("Storage unavailable (%d); provision LittleFS and restart", ret);
		return 0;
	}
	struct fs_dirent directory;
	ret = fs_stat(APP_DIR, &directory);
	if (ret == -ENOENT) {
		ret = fs_mkdir(APP_DIR);
	} else if (!ret && directory.type != FS_DIR_ENTRY_DIR) {
		ret = -ENOTDIR;
	}
	if (ret) {
		goto unavailable;
	}
	for (unsigned i = 0; i < SCRIPT_SLOTS; ++i) {
		ret = recover_slot(i);
		if (ret) {
			goto unavailable;
		}
	}
	if (!exists(MIGRATION_MARKER)) {
		ret = settings_load_subtree_direct("desk_apps", import_legacy, NULL);
		if (ret) {
			goto unavailable;
		}
		struct fs_file_t f;
		fs_file_t_init(&f);
		ret = fs_open(&f, MIGRATION_MARKER, FS_O_CREATE | FS_O_WRITE);
		if (!ret) {
			ret = fs_sync(&f);
			int close_ret = fs_close(&f);
			if (!ret) {
				ret = close_ret;
			}
		}
		if (ret) {
			goto unavailable;
		}
	}
	available = true;
#ifdef CONFIG_BOARD_NATIVE_SIM
	ret = desk_hub_native_website_init();
	if (ret) {
		LOG_WRN("Simulator website initialization failed (%d)", ret);
	}
#endif
	(void)hub_config_init();
	(void)avatar_store_init();
	return 0;
unavailable:
	LOG_WRN("Storage setup failed (%d)", ret);
	(void)fs_unmount(&mount);
	return 0;
}
