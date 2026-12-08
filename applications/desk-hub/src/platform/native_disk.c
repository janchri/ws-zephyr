/* SPDX-License-Identifier: Apache-2.0 */
#include <errno.h>
#include <stdint.h>
#include <string.h>
#include <zephyr/fs/fs.h>
#include <zephyr/sys/printk.h>

int desk_hub_host_website_open(const char *path);
int desk_hub_host_website_read(void *buf, unsigned int size);
void desk_hub_host_website_close(void);
int desk_hub_host_templates_open(const char *path);
int desk_hub_host_templates_next(char *name, unsigned int capacity);
int desk_hub_host_template_open(const char *name);
void desk_hub_host_templates_close(void);

static uint64_t fnv1a_step(uint64_t h, const void *data, size_t n)
{
	const uint8_t *p = data;
	for (size_t i = 0; i < n; ++i) {
		h ^= p[i];
		h *= 1099511628211ULL;
	}
	return h;
}

static uint64_t hash_open_file(uint64_t seed)
{
	uint64_t h = seed;
	char buf[512];
	int n;
	while ((n = desk_hub_host_website_read(buf, sizeof(buf))) > 0) {
		h = fnv1a_step(h, buf, (size_t)n);
	}
	desk_hub_host_website_close();
	return h;
}

static uint64_t hash_lua_dir(const char *host_dir, const char *tag)
{
	if (desk_hub_host_templates_open(host_dir)) {
		return 0;
	}
	/* XOR per-file hashes so stamp is independent of host readdir order. */
	uint64_t acc = 0;
	char name[64];
	while (desk_hub_host_templates_next(name, sizeof(name)) > 0) {
		if (desk_hub_host_template_open(name)) {
			continue;
		}
		uint64_t fh = 14695981039346656037ULL;
		fh = fnv1a_step(fh, tag, strlen(tag));
		fh = fnv1a_step(fh, name, strlen(name) + 1);
		acc ^= hash_open_file(fh);
	}
	desk_hub_host_templates_close();
	return acc;
}

static void compute_assets_stamp(char *out, size_t cap)
{
	uint64_t h = 14695981039346656037ULL;
	if (!desk_hub_host_website_open(DESK_HUB_WEBSITE_PATH)) {
		h = hash_open_file(h);
	}
	h ^= hash_lua_dir(DESK_HUB_APPS_PATH, "P:");
	h ^= hash_lua_dir(DESK_HUB_LIB_PATH, "L:");
	h ^= hash_lua_dir(DESK_HUB_AVATARS_PATH, "A:");
	snprintk(out, cap, "sim:%016llx", (unsigned long long)h);
}

static int copy_open_file(const char *path)
{
	struct fs_file_t file;
	fs_file_t_init(&file);
	int ret = fs_open(&file, path, FS_O_CREATE | FS_O_WRITE | FS_O_TRUNC);
	if (!ret) {
		char buf[512];
		int n;
		while ((n = desk_hub_host_website_read(buf, sizeof(buf))) > 0) {
			if (fs_write(&file, buf, n) != n) {
				ret = -EIO;
				break;
			}
		}
		if (!ret && n < 0) {
			ret = -EIO;
		}
		if (!ret) {
			ret = fs_sync(&file);
		}
		int close_ret = fs_close(&file);
		if (!ret) {
			ret = close_ret;
		}
	}
	desk_hub_host_website_close();
	return ret;
}

static int seed_lua_dir(const char *host_dir, const char *fs_dir)
{
	int ret = fs_mkdir(fs_dir);
	if (ret && ret != -EEXIST) {
		return ret;
	}
	if (desk_hub_host_templates_open(host_dir)) {
		return -ENOENT;
	}
	char name[64], path[96];
	ret = 0;
	while (desk_hub_host_templates_next(name, sizeof(name)) > 0) {
		snprintk(path, sizeof(path), "%s/%s", fs_dir, name);
		if (desk_hub_host_template_open(name)) {
			ret = -EIO;
			break;
		}
		ret = copy_open_file(path);
		if (ret) {
			break;
		}
	}
	desk_hub_host_templates_close();
	return ret;
}

static int seed_missing_dir(const char *host_dir, const char *fs_dir)
{
	int ret = fs_mkdir(fs_dir);
	if (ret && ret != -EEXIST) {
		return ret;
	}
	if (desk_hub_host_templates_open(host_dir)) {
		return 0;
	}
	char name[64], path[96];
	struct fs_dirent existing;
	ret = 0;
	while (desk_hub_host_templates_next(name, sizeof(name)) > 0) {
		snprintk(path, sizeof(path), "%s/%s", fs_dir, name);
		if (fs_stat(path, &existing) == 0) {
			continue;
		}
		if (desk_hub_host_template_open(name)) {
			ret = -EIO;
			break;
		}
		ret = copy_open_file(path);
		if (ret) {
			break;
		}
	}
	desk_hub_host_templates_close();
	return ret;
}

int desk_hub_native_reset_memory(const char *name)
{
	if (!name || !name[0]) {
		return -EINVAL;
	}
	int ret = fs_mkdir("/data/memories");
	if (ret && ret != -EEXIST) {
		return ret;
	}
	char host_path[256], fs_path[96];
	snprintk(host_path, sizeof(host_path), "%s/%.31s.md", DESK_HUB_MEMORIES_PATH, name);
	snprintk(fs_path, sizeof(fs_path), "/data/memories/%.31s.md", name);
	if (desk_hub_host_website_open(host_path)) {
		return -ENOENT;
	}
	return copy_open_file(fs_path);
}

/*
 * Seed a fresh simulator disk, and refresh simulator-seeded assets when host files change.
 * Never overwrite externally prepared images (where /.assets-ready does not start with "sim:").
 */
int desk_hub_native_website_init(void)
{
	char stamp[32];
	compute_assets_stamp(stamp, sizeof(stamp));

	struct fs_dirent existing;
	if (fs_stat("/data/.assets-ready", &existing) == 0) {
		struct fs_file_t marker;
		fs_file_t_init(&marker);
		char stored[32] = {0};
		ssize_t n = 0;
		if (fs_open(&marker, "/data/.assets-ready", FS_O_READ) == 0) {
			n = fs_read(&marker, stored, sizeof(stored) - 1);
			fs_close(&marker);
		}
		if (n < 4 || memcmp(stored, "sim:", 4) != 0) {
			if (fs_stat("/data/avatars", &existing) == -ENOENT) {
				int r = seed_lua_dir(DESK_HUB_AVATARS_PATH, "/data/avatars");
				if (r) {
					return r;
				}
			}
			if (fs_stat("/data/apps", &existing) == -ENOENT) {
				(void)seed_lua_dir(DESK_HUB_APPS_PATH, "/data/apps");
			}
			if (fs_stat("/data/lib", &existing) == -ENOENT) {
				(void)seed_lua_dir(DESK_HUB_LIB_PATH, "/data/lib");
			}
			return seed_missing_dir(DESK_HUB_MEMORIES_PATH, "/data/memories");
		}
		if (strcmp(stored, stamp) == 0) {
			return seed_missing_dir(DESK_HUB_MEMORIES_PATH, "/data/memories");
		}
	}
	int ret;
	if (desk_hub_host_website_open(DESK_HUB_WEBSITE_PATH)) {
		return -ENOENT;
	}
	ret = copy_open_file("/data/index.html");
	if (ret) {
		return ret;
	}
	ret = seed_lua_dir(DESK_HUB_APPS_PATH, "/data/apps");
	if (ret) {
		return ret;
	}
	ret = seed_lua_dir(DESK_HUB_LIB_PATH, "/data/lib");
	if (ret) {
		return ret;
	}
	ret = seed_lua_dir(DESK_HUB_AVATARS_PATH, "/data/avatars");
	if (!ret) {
		ret = seed_missing_dir(DESK_HUB_MEMORIES_PATH, "/data/memories");
	}
	if (!ret) {
		struct fs_file_t marker;
		fs_file_t_init(&marker);
		ret = fs_open(&marker, "/data/.assets-ready",
			      FS_O_CREATE | FS_O_WRITE | FS_O_TRUNC);
		if (!ret) {
			size_t len = strlen(stamp);
			if (fs_write(&marker, stamp, len) != (ssize_t)len) {
				ret = -EIO;
			}
			int close_ret = fs_close(&marker);
			if (!ret) {
				ret = close_ret;
			}
		}
	}
	return ret;
}
