/* SPDX-License-Identifier: Apache-2.0 */
#define _POSIX_C_SOURCE 200809L
#include <dirent.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int website_fd = -1;
static DIR *template_dir;

int desk_hub_host_templates_open(const char *path)
{
	template_dir = opendir(path);
	return template_dir ? 0 : -1;
}

int desk_hub_host_templates_next(char *name, unsigned int capacity)
{
	struct dirent *entry;
	while ((entry = readdir(template_dir))) {
		size_t n = strlen(entry->d_name);
		bool ok = (n > 4 && !strcmp(entry->d_name + n - 4, ".lua")) ||
			  (n > 3 && !strcmp(entry->d_name + n - 3, ".md"));
		if (ok && n < capacity) {
			memcpy(name, entry->d_name, n + 1);
			return 1;
		}
	}
	return 0;
}

int desk_hub_host_template_open(const char *name)
{
	website_fd = openat(dirfd(template_dir), name, O_RDONLY);
	return website_fd < 0 ? -1 : 0;
}

void desk_hub_host_templates_close(void)
{
	if (template_dir) {
		closedir(template_dir);
	}
	template_dir = NULL;
}

int desk_hub_host_website_open(const char *path)
{
	website_fd = open(path, O_RDONLY);
	return website_fd < 0 ? -1 : 0;
}

int desk_hub_host_website_read(void *buf, unsigned int size)
{
	ssize_t n = read(website_fd, buf, size);
	return n < 0 ? -1 : (int)n;
}

void desk_hub_host_website_close(void)
{
	if (website_fd >= 0) {
		close(website_fd);
		website_fd = -1;
	}
}
