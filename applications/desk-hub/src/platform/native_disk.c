/* SPDX-License-Identifier: Apache-2.0 */
#include <errno.h>
#include <zephyr/fs/fs.h>
#include <zephyr/sys/printk.h>

int desk_hub_host_website_open(const char *path);
int desk_hub_host_website_read(void *buf, unsigned int size);
void desk_hub_host_website_close(void);
int desk_hub_host_templates_open(const char *path);
int desk_hub_host_templates_next(char *name, unsigned int capacity);
int desk_hub_host_template_open(const char *name);
void desk_hub_host_templates_close(void);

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

/* Only seed a newly created simulator disk; never overwrite an existing site. */
int desk_hub_native_website_init(void)
{
	struct fs_dirent existing;
	if (fs_stat("/data/.assets-ready", &existing) == 0) {
		if (fs_stat("/data/avatars", &existing) == -ENOENT) {
			return seed_lua_dir(DESK_HUB_AVATARS_PATH, "/data/avatars");
		}
		return 0;
	}
	int ret;
	if (desk_hub_host_website_open(DESK_HUB_WEBSITE_PATH)) {
		return -ENOENT;
	}
	ret = copy_open_file("/data/index.html");
	if (ret) {
		return ret;
	}
	ret = seed_lua_dir(DESK_HUB_TEMPLATES_PATH, "/data/templates");
	if (ret) {
		return ret;
	}
	ret = seed_lua_dir(DESK_HUB_AVATARS_PATH, "/data/avatars");
	if (!ret) {
		struct fs_file_t marker;
		fs_file_t_init(&marker);
		ret = fs_open(&marker, "/data/.assets-ready", FS_O_CREATE | FS_O_WRITE);
		if (!ret) {
			ret = fs_close(&marker);
		}
	}
	return ret;
}
