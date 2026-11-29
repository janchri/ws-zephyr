/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "store.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/atomic.h>
#include <zephyr/settings/settings.h>

static char sources[SCRIPT_SLOTS][SCRIPT_SOURCE_MAX + 1];
static atomic_t revision;
static K_MUTEX_DEFINE(store_lock);

unsigned script_store_revision(void)
{
	return atomic_get(&revision);
}

static int save_slot(unsigned slot, const char *source, size_t length)
{
	char key[24];
	snprintf(key, sizeof(key), "desk_apps/%u", slot);
	return length ? settings_save_one(key, source, length) : settings_delete(key);
}

int script_store_read(unsigned slot, char *source, size_t capacity)
{
	if (slot >= SCRIPT_SLOTS || !source) {
		return -EINVAL;
	}
	k_mutex_lock(&store_lock, K_FOREVER);
	size_t length = strlen(sources[slot]);
	int ret = length == 0 ? -ENOENT : length >= capacity ? -ENOSPC : 0;
	if (!ret) {
		memcpy(source, sources[slot], length + 1);
	}
	k_mutex_unlock(&store_lock);
	return ret;
}

int script_store_write(unsigned slot, const char *source, size_t length)
{
	if (slot >= SCRIPT_SLOTS || length > SCRIPT_SOURCE_MAX ||
	    (length && (!source || memchr(source, 0, length)))) {
		return -EINVAL;
	}
	k_mutex_lock(&store_lock, K_FOREVER);
	int ret = save_slot(slot, source, length);
	if (!ret) {
		if (length) {
			memcpy(sources[slot], source, length);
		}
		sources[slot][length] = 0;
		atomic_inc(&revision);
	}
	k_mutex_unlock(&store_lock);
	return ret;
}

bool script_store_contains(unsigned slot)
{
	k_mutex_lock(&store_lock, K_FOREVER);
	bool used = slot < SCRIPT_SLOTS && sources[slot][0] != 0;
	k_mutex_unlock(&store_lock);
	return used;
}

unsigned script_store_list(struct script_slot_info slots[SCRIPT_SLOTS])
{
	k_mutex_lock(&store_lock, K_FOREVER);
	for (unsigned i = 0; i < SCRIPT_SLOTS; ++i) {
		slots[i].used = sources[i][0] != 0;
		const char *name = sources[i];
		if (strncmp(name, "-- Name: ", 9) == 0) {
			name += 9;
		} else {
			name = "Untitled";
		}
		size_t n = strcspn(name, "\r\n");
		n = MIN(n, SCRIPT_NAME_MAX - 1);
		/* Restrict menu/JSON names; Lua source remains untouched. */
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

static int load_setting(const char *key, size_t length, settings_read_cb read, void *arg)
{
	if (key[0] < '0' || key[0] >= '0' + SCRIPT_SLOTS || key[1] != 0 ||
	    length > SCRIPT_SOURCE_MAX) {
		return -EINVAL;
	}
	unsigned slot = key[0] - '0';
	int ret = read(arg, sources[slot], length);
	if (ret < 0) {
		return ret;
	}
	if ((size_t)ret != length) {
		return -EIO;
	}
	sources[slot][length] = 0;
	return 0;
}
SETTINGS_STATIC_HANDLER_DEFINE(desk_hub_scripts, "desk_apps", NULL, load_setting, NULL, NULL);

int script_store_init(void)
{
	int ret = settings_subsys_init();
	if (ret) {
		return ret;
	}
	return settings_load_subtree("desk_apps");
}
