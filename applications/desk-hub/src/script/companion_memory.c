/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "companion_memory.h"

#include "avatar_store.h"

#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <zephyr/fs/fs.h>
#include <zephyr/kernel.h>
#include <zephyr/sys/clock.h>
#include <zephyr/sys/util.h>

#define LIFE_PATH "/data/pet_life.cfg"
#define LIFE_TMP  "/data/pet_life.tmp"
#define MEM_DIR   "/data/memories"

#ifdef CONFIG_BOARD_NATIVE_SIM
int desk_hub_native_reset_memory(const char *name);
#endif

struct pet_life {
	int day_key;
	int pets;
	int cups;
	int focus;
	int goals;
	int rushes;
	int bond;
	int energy;
	int curiosity;
	int64_t last_interact_ms;
	char last_event[24];
};

static K_MUTEX_DEFINE(mem_lock);
static struct pet_life life;
static bool life_loaded;
static char history[3][40];
static unsigned history_idx;

static int clamp_int(int v, int lo, int hi)
{
	return v < lo ? lo : v > hi ? hi : v;
}

static int current_day_key(int *utc_hour)
{
	struct timespec ts;
	if (sys_clock_gettime(SYS_CLOCK_REALTIME, &ts) == 0 && ts.tv_sec > 86400) {
		if (utc_hour) {
			*utc_hour = (int)((ts.tv_sec / 3600) % 24);
		}
		return (int)(ts.tv_sec / 86400);
	}
	if (utc_hour) {
		*utc_hour = 12;
	}
	return 0;
}

static void life_set_defaults(int day_key)
{
	memset(&life, 0, sizeof(life));
	life.day_key = day_key;
	life.bond = 55;
	life.energy = 75;
	life.curiosity = 60;
	life.last_interact_ms = k_uptime_get();
	snprintf(life.last_event, sizeof(life.last_event), "woke_up");
}

static void life_save_locked(void)
{
	char buf[256];
	int len = snprintf(buf, sizeof(buf),
			   "day=%d\npets=%d\ncups=%d\nfocus=%d\ngoals=%d\nrushes=%d\n"
			   "bond=%d\nenergy=%d\ncuriosity=%d\nlast=%s\n",
			   life.day_key, life.pets, life.cups, life.focus, life.goals, life.rushes,
			   life.bond, life.energy, life.curiosity, life.last_event);
	if (len <= 0 || (size_t)len >= sizeof(buf)) {
		return;
	}
	struct fs_file_t f;
	fs_file_t_init(&f);
	if (fs_open(&f, LIFE_TMP, FS_O_CREATE | FS_O_WRITE | FS_O_TRUNC) != 0) {
		return;
	}
	ssize_t n = fs_write(&f, buf, (size_t)len);
	int rc = (n == len) ? fs_sync(&f) : -EIO;
	(void)fs_close(&f);
	if (rc == 0) {
		(void)fs_unlink(LIFE_PATH);
		(void)fs_rename(LIFE_TMP, LIFE_PATH);
	} else {
		(void)fs_unlink(LIFE_TMP);
	}
}

static void life_ensure_locked(void)
{
	int today = current_day_key(NULL);
	if (!life_loaded) {
		life_loaded = true;
		life_set_defaults(today);
		struct fs_file_t f;
		fs_file_t_init(&f);
		if (fs_open(&f, LIFE_PATH, FS_O_READ) == 0) {
			char buf[256];
			ssize_t n = fs_read(&f, buf, sizeof(buf) - 1);
			(void)fs_close(&f);
			if (n > 0) {
				buf[n] = '\0';
				char *p = buf;
				while (*p) {
					char *nl = strchr(p, '\n');
					if (nl) {
						*nl = '\0';
					}
					char *eq = strchr(p, '=');
					if (eq) {
						*eq = '\0';
						const char *v = eq + 1;
						if (!strcmp(p, "day")) {
							life.day_key = atoi(v);
						} else if (!strcmp(p, "pets")) {
							life.pets = atoi(v);
						} else if (!strcmp(p, "cups")) {
							life.cups = atoi(v);
						} else if (!strcmp(p, "focus")) {
							life.focus = atoi(v);
						} else if (!strcmp(p, "goals")) {
							life.goals = atoi(v);
						} else if (!strcmp(p, "rushes")) {
							life.rushes = atoi(v);
						} else if (!strcmp(p, "bond")) {
							life.bond = clamp_int(atoi(v), 15, 100);
						} else if (!strcmp(p, "energy")) {
							life.energy = clamp_int(atoi(v), 15, 100);
						} else if (!strcmp(p, "curiosity")) {
							life.curiosity =
								clamp_int(atoi(v), 15, 100);
						} else if (!strcmp(p, "last")) {
							snprintf(life.last_event,
								 sizeof(life.last_event), "%.23s",
								 v);
						}
					}
					if (!nl) {
						break;
					}
					p = nl + 1;
				}
			}
		}
	}
	if (today > 0 && life.day_key != today) {
		int carry_bond = clamp_int(life.bond - 5, 35, 95);
		life_set_defaults(today);
		life.bond = carry_bond;
		life_save_locked();
	}
}

void companion_memory_life_snapshot(char *out, size_t cap, int *bond_out, int *energy_out,
				    int *curiosity_out)
{
	int utc_h = 12;
	(void)current_day_key(&utc_h);
	k_mutex_lock(&mem_lock, K_FOREVER);
	life_ensure_locked();
	int64_t now_ms = k_uptime_get();
	int idle_min = (int)((now_ms - life.last_interact_ms) / 60000);
	if (idle_min < 0) {
		idle_min = 0;
	}
	int eff_bond = clamp_int(life.bond - idle_min / 30, 20, 100);
	int eff_cur = clamp_int(life.curiosity + idle_min / 3, 25, 95);
	int eff_eng = life.energy;
	if (utc_h >= 21 || utc_h < 5) {
		eff_eng = clamp_int(eff_eng - 25, 15, 100);
	}
	snprintf(out, cap,
		 "bond=%d energy=%d curiosity=%d pets=%d cups=%d focus=%d idle=%dm last=%s",
		 eff_bond, eff_eng, eff_cur, life.pets, life.cups, life.focus, idle_min,
		 life.last_event);
	if (bond_out) {
		*bond_out = eff_bond;
	}
	if (energy_out) {
		*energy_out = eff_eng;
	}
	if (curiosity_out) {
		*curiosity_out = eff_cur;
	}
	k_mutex_unlock(&mem_lock);
}

void companion_memory_record_event(const char *kind)
{
	if (!kind || !kind[0]) {
		return;
	}
	k_mutex_lock(&mem_lock, K_FOREVER);
	life_ensure_locked();
	life.last_interact_ms = k_uptime_get();
	if (!strcmp(kind, "pet")) {
		life.pets++;
		life.bond = clamp_int(life.bond + 6, 15, 100);
		life.energy = clamp_int(life.energy + 3, 15, 100);
		life.curiosity = clamp_int(life.curiosity - 10, 20, 95);
		snprintf(life.last_event, sizeof(life.last_event), "petted");
	} else if (!strcmp(kind, "sip")) {
		life.cups++;
		life.bond = clamp_int(life.bond + 4, 15, 100);
		life.energy = clamp_int(life.energy + 8, 15, 100);
		snprintf(life.last_event, sizeof(life.last_event), "sipped_water");
	} else if (!strcmp(kind, "focus")) {
		life.focus++;
		life.bond = clamp_int(life.bond + 7, 15, 100);
		life.energy = clamp_int(life.energy - 5, 20, 100);
		life.curiosity = clamp_int(life.curiosity + 12, 20, 95);
		snprintf(life.last_event, sizeof(life.last_event), "finished_focus");
	} else if (!strcmp(kind, "break")) {
		life.energy = clamp_int(life.energy + 10, 15, 100);
		life.curiosity = clamp_int(life.curiosity + 8, 20, 95);
		snprintf(life.last_event, sizeof(life.last_event), "break_time");
	} else if (!strcmp(kind, "goal")) {
		life.goals++;
		life.bond = clamp_int(life.bond + 5, 15, 100);
		life.energy = clamp_int(life.energy + 10, 15, 100);
		snprintf(life.last_event, sizeof(life.last_event), "goal_scored");
	} else if (!strcmp(kind, "rush")) {
		life.rushes++;
		life.energy = clamp_int(life.energy + 5, 15, 100);
		snprintf(life.last_event, sizeof(life.last_event), "transit_rush");
	} else {
		snprintf(life.last_event, sizeof(life.last_event), "%.23s", kind);
	}
	life_save_locked();
	k_mutex_unlock(&mem_lock);
}

void companion_memory_history_text(char *out, size_t cap)
{
	k_mutex_lock(&mem_lock, K_FOREVER);
	snprintf(out, cap, "%s | %s | %s", history[0], history[1], history[2]);
	k_mutex_unlock(&mem_lock);
}

void companion_memory_record_caption(const char *caption)
{
	k_mutex_lock(&mem_lock, K_FOREVER);
	snprintf(history[history_idx % 3], sizeof(history[0]), "%s", caption ? caption : "");
	history_idx++;
	life_ensure_locked();
	life.curiosity = clamp_int(life.curiosity - 8, 30, 95);
	k_mutex_unlock(&mem_lock);
}

static bool valid_memory_name(const char *name)
{
	if (!name || !name[0]) {
		return false;
	}
	for (size_t n = 0; name[n]; ++n) {
		unsigned char c = (unsigned char)name[n];
		if (!(isalnum(c) || c == '_' || c == '-') || n >= AVATAR_NAME_MAX - 1) {
			return false;
		}
	}
	return true;
}

void companion_memory_format_default(const char *name, const char *acts, char *out, size_t cap)
{
	snprintf(out, cap,
		 "# %s\n"
		 "Role: A witty, expressive 1-bit pixel desk companion.\n\n"
		 "## Behavior\n"
		 "- Signature acts: %s\n"
		 "- Keep captions <= 28 ASCII characters, fresh and in character.\n\n"
		 "## Habits & Rules\n"
		 "- Calm during Pomodoro focus and late at night (22:00-06:00).\n"
		 "- Energetic on breaks, wins, and urgent transit.\n"
		 "- Empathetic and low-key when favorite teams trail or lose.\n\n"
		 "## Notes About My Human\n"
		 "- Add your name, inside jokes, or custom reminders here.\n",
		 name ? name : "Companion", (acts && acts[0]) ? acts : "idle");
}

int companion_memory_read(const char *name, const char *fallback_acts, char *out, size_t capacity)
{
	if (!valid_memory_name(name) || !out || capacity < 32) {
		return -EINVAL;
	}
	char path[96];
	snprintf(path, sizeof(path), "%s/%s.md", MEM_DIR, name);

	k_mutex_lock(&mem_lock, K_FOREVER);
	struct fs_file_t f;
	fs_file_t_init(&f);
	if (fs_open(&f, path, FS_O_READ) == 0) {
		size_t cap = MIN(capacity - 1, (size_t)COMPANION_MEMORY_MAX);
		ssize_t n = fs_read(&f, out, cap);
		(void)fs_close(&f);
		k_mutex_unlock(&mem_lock);
		if (n > 0) {
			out[n] = '\0';
			return 0;
		}
	} else {
		k_mutex_unlock(&mem_lock);
	}
	companion_memory_format_default(name, fallback_acts, out, capacity);
	return 0;
}

int companion_memory_write(const char *name, const char *text, size_t length)
{
	if (!valid_memory_name(name) || (!text && length > 0) || length > COMPANION_MEMORY_MAX) {
		return -EINVAL;
	}
	char path[96], tmp[104];
	snprintf(path, sizeof(path), "%s/%s.md", MEM_DIR, name);
	snprintf(tmp, sizeof(tmp), "%s/%s.tmp", MEM_DIR, name);

	k_mutex_lock(&mem_lock, K_FOREVER);
	int ret = fs_mkdir(MEM_DIR);
	if (ret && ret != -EEXIST) {
		k_mutex_unlock(&mem_lock);
		return ret;
	}
	struct fs_file_t f;
	fs_file_t_init(&f);
	ret = fs_open(&f, tmp, FS_O_CREATE | FS_O_WRITE | FS_O_TRUNC);
	if (ret == 0) {
		ssize_t n = length ? fs_write(&f, text, length) : 0;
		ret = (n == (ssize_t)length) ? fs_sync(&f) : -EIO;
		int cret = fs_close(&f);
		if (ret == 0) {
			ret = cret;
		}
	}
	if (ret == 0) {
		(void)fs_unlink(path);
		ret = fs_rename(tmp, path);
	}
	if (ret != 0) {
		(void)fs_unlink(tmp);
	}
	k_mutex_unlock(&mem_lock);
	return ret;
}

int companion_memory_reset(const char *name, const char *fallback_acts, char *out, size_t capacity)
{
	if (!valid_memory_name(name) || !out || capacity < 32) {
		return -EINVAL;
	}
	char path[96];
	snprintf(path, sizeof(path), "%s/%s.md", MEM_DIR, name);
	k_mutex_lock(&mem_lock, K_FOREVER);
	(void)fs_unlink(path);
#ifdef CONFIG_BOARD_NATIVE_SIM
	(void)desk_hub_native_reset_memory(name);
#endif
	k_mutex_unlock(&mem_lock);
	return companion_memory_read(name, fallback_acts, out, capacity);
}
