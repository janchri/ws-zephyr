/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "companion_ai.h"

#include "avatar_store.h"
#include "http_client.h"
#include "hub_config.h"
#include "network.h"
#include "script_memory.h"

#include <ctype.h>
#include <errno.h>
#include <lauxlib.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <zephyr/fs/fs.h>
#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/clock.h>
#include <zephyr/sys/util.h>

LOG_MODULE_REGISTER(desk_hub_ai);

#define AI_TIMEOUT_MS 12000
#define LIFE_PATH     "/data/pet_life.cfg"
#define LIFE_TMP      "/data/pet_life.tmp"
#define MEM_DIR       "/data/memories"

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

struct ai_beat {
	bool ok;
	struct companion_ai_beat data;
	char error[96];
};

enum ai_state {
	AI_IDLE,
	AI_RUNNING,
	AI_DONE,
};

static K_MUTEX_DEFINE(ai_lock);
static K_MUTEX_DEFINE(exec_lock);
static K_THREAD_STACK_DEFINE(ai_stack, 10240);
static struct k_thread ai_thread;

static enum ai_state state;
static char pending_name[AVATAR_NAME_MAX];
static char pending_ctx[256];
static struct ai_beat result_beat;
static struct ai_beat worker_beat SCRIPT_RAM;

static char req_buf[4608] SCRIPT_RAM;
static char resp_buf[12288] SCRIPT_RAM;
static char content_buf[1024] SCRIPT_RAM;
static char mem_buf[COMPANION_MEMORY_MAX + 1] SCRIPT_RAM;
static char esc_mem[COMPANION_MEMORY_MAX + 512] SCRIPT_RAM;
static char history[3][40];
static unsigned history_idx;
static struct pet_life life;
static bool life_loaded;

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

static void life_snapshot_text(char *out, size_t cap, int *bond_out, int *energy_out,
			       int *curiosity_out)
{
	int utc_h = 12;
	(void)current_day_key(&utc_h);
	k_mutex_lock(&ai_lock, K_FOREVER);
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
	k_mutex_unlock(&ai_lock);
}

void companion_ai_record_event(const char *kind)
{
	if (!kind || !kind[0]) {
		return;
	}
	k_mutex_lock(&ai_lock, K_FOREVER);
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
	k_mutex_unlock(&ai_lock);
}

static const char *actions_for(const char *name)
{
	if (!name) {
		return "";
	}
	if (!strcmp(name, "bandit")) {
		return "slink|helmet|caught|wash|peek|snooze";
	}
	if (!strcmp(name, "brays")) {
		return "trot|bray|stubborn|buck|joust|stare|snooze";
	}
	if (!strcmp(name, "clank")) {
		return "boot|zoom|radio|juggle|overload|rave|peek|charge";
	}
	if (!strcmp(name, "ember")) {
		return "front|walk|duck|tall|fly|fire|sulk|purr|dance|sleep";
	}
	if (!strcmp(name, "fig")) {
		return "chase|twirl|perch|hang";
	}
	if (!strcmp(name, "hex")) {
		return "strut|levitate|storm|hatdrop|firework|orb|bow|snooze";
	}
	if (!strcmp(name, "kazoo")) {
		return "strut|opera|sneak|headbang|glare|shriek|boogie|fluff|snooze";
	}
	if (!strcmp(name, "mochi")) {
		return "prowl|stretch|zoomies|tail|knead|loaf";
	}
	if (!strcmp(name, "sprout")) {
		return "innocent|zoomies|pollen|bloom|rain|wave|snooze";
	}
	return "";
}

static void normalize_action(char *dst, size_t cap, const char *name, const char *raw)
{
	dst[0] = '\0';
	const char *allowed = actions_for(name);
	if (!raw || !raw[0] || !allowed[0]) {
		return;
	}
	size_t rlen = strlen(raw);
	const char *p = allowed;
	while (*p) {
		const char *bar = strchr(p, '|');
		size_t tok_len = bar ? (size_t)(bar - p) : strlen(p);
		if (tok_len == rlen && strncmp(p, raw, tok_len) == 0) {
			snprintf(dst, cap, "%s", raw);
			return;
		}
		if (!bar) {
			break;
		}
		p = bar + 1;
	}
}

static const char *persona_for(const char *name)
{
	if (!name) {
		return "a playful pixel desk pet; favors roam/hop, emotes spark/heart";
	}
	if (!strcmp(name, "bandit")) {
		return "Bandit, a cheeky snack-hoarding raccoon; favors sneak/dash/pace near "
		       "props, emotes spark/question/alert";
	}
	if (!strcmp(name, "brays")) {
		return "Brays, a deadpan sarcastic donkey who secretly cares; favors "
		       "chill/pace/roam, emotes question/sweat/heart";
	}
	if (!strcmp(name, "clank")) {
		return "Clank, a literal retro robot treating human habits like firmware; favors "
		       "pace/dash/roam scanning props, emotes spark/question/alert";
	}
	if (!strcmp(name, "ember")) {
		return "Ember, a tiny proud fire dragon who hates rain and loves wins; favors "
		       "hop/dash/chill, emotes spark/heart/sweat";
	}
	if (!strcmp(name, "fig")) {
		return "Fig, a sleepy nocturnal bat who naps by day and swoops at night; favors "
		       "chill/sneak/hop, emotes zzz/music/spark";
	}
	if (!strcmp(name, "hex")) {
		return "Hex, a cheerful clumsy little witch whose desk spells misfire; favors "
		       "hop/pace/sneak near props, emotes spark/question/music";
	}
	if (!strcmp(name, "kazoo")) {
		return "Kazoo, a chaotic honking goose-bird bringing loud energy; favors "
		       "dash/hop/pace patrolling wildly, emotes music/alert/spark";
	}
	if (!strcmp(name, "mochi")) {
		return "Mochi, a cozy dramatic black cat who demands pets and naps; favors "
		       "sneak/hop/chill pouncing or loafing, emotes heart/zzz/question";
	}
	if (!strcmp(name, "sprout")) {
		return "Sprout, an optimistic potted plant loving sun, water, and focus; favors "
		       "chill/hop/roam near water/sun, emotes heart/spark/music";
	}
	return "a witty lively pixel desk pet; favors roam/hop, emotes spark/heart";
}

static bool valid_memory_name(const char *name)
{
	if (!name || !name[0]) {
		return false;
	}
	size_t n = 0;
	for (; name[n]; ++n) {
		unsigned char c = (unsigned char)name[n];
		if (!(isalnum(c) || c == '_' || c == '-')) {
			return false;
		}
		if (n >= AVATAR_NAME_MAX - 1) {
			return false;
		}
	}
	return true;
}

static void format_default_memory(const char *name, char *out, size_t cap)
{
	const char *acts = actions_for(name);
	snprintf(out, cap,
		 "# %s\n"
		 "Role: %s.\n\n"
		 "## Behavior\n"
		 "- Signature acts: %s\n"
		 "- Keep captions <= 28 ASCII characters, fresh and in character.\n\n"
		 "## Habits & Rules\n"
		 "- Calm during Pomodoro focus and late at night (22:00-06:00).\n"
		 "- Energetic on breaks, wins, and urgent transit.\n\n"
		 "## Notes About My Human\n"
		 "- Add your name, inside jokes, or custom reminders here.\n",
		 name ? name : "Companion", persona_for(name), acts[0] ? acts : "idle");
}

int companion_ai_memory_read(const char *name, char *out, size_t capacity)
{
	if (!valid_memory_name(name) || !out || capacity < 32) {
		return -EINVAL;
	}
	char path[96];
	snprintf(path, sizeof(path), "%s/%s.md", MEM_DIR, name);

	k_mutex_lock(&ai_lock, K_FOREVER);
	struct fs_file_t f;
	fs_file_t_init(&f);
	if (fs_open(&f, path, FS_O_READ) == 0) {
		size_t cap = MIN(capacity - 1, (size_t)COMPANION_MEMORY_MAX);
		ssize_t n = fs_read(&f, out, cap);
		(void)fs_close(&f);
		k_mutex_unlock(&ai_lock);
		if (n > 0) {
			out[n] = '\0';
			return 0;
		}
	} else {
		k_mutex_unlock(&ai_lock);
	}
	format_default_memory(name, out, capacity);
	return 0;
}

int companion_ai_memory_write(const char *name, const char *text, size_t length)
{
	if (!valid_memory_name(name) || (!text && length > 0) || length > COMPANION_MEMORY_MAX) {
		return -EINVAL;
	}
	char path[96], tmp[104];
	snprintf(path, sizeof(path), "%s/%s.md", MEM_DIR, name);
	snprintf(tmp, sizeof(tmp), "%s/%s.tmp", MEM_DIR, name);

	k_mutex_lock(&ai_lock, K_FOREVER);
	int ret = fs_mkdir(MEM_DIR);
	if (ret && ret != -EEXIST) {
		k_mutex_unlock(&ai_lock);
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
	k_mutex_unlock(&ai_lock);
	return ret;
}

int companion_ai_memory_reset(const char *name, char *out, size_t capacity)
{
	if (!valid_memory_name(name) || !out || capacity < 32) {
		return -EINVAL;
	}
	char path[96];
	snprintf(path, sizeof(path), "%s/%s.md", MEM_DIR, name);
	k_mutex_lock(&ai_lock, K_FOREVER);
	(void)fs_unlink(path);
#ifdef CONFIG_BOARD_NATIVE_SIM
	(void)desk_hub_native_reset_memory(name);
#endif
	k_mutex_unlock(&ai_lock);
	return companion_ai_memory_read(name, out, capacity);
}

static size_t json_escape(char *dst, size_t cap, const char *src)
{
	size_t n = 0;
	for (; src && *src && n + 2 < cap; ++src) {
		unsigned char c = (unsigned char)*src;
		if (c == '"' || c == '\\') {
			dst[n++] = '\\';
			dst[n++] = (char)c;
		} else if (c >= 32 && c < 127) {
			dst[n++] = (char)c;
		} else if (c == '\n' || c == '\r' || c == '\t') {
			dst[n++] = ' ';
		}
	}
	dst[n] = '\0';
	return n;
}

static const char *ascii_for_codepoint(unsigned cp)
{
	switch (cp) {
	case 0x00A0:
		return " ";
	case 0x00E4:
		return "ae";
	case 0x00F6:
		return "oe";
	case 0x00FC:
		return "ue";
	case 0x00C4:
		return "Ae";
	case 0x00D6:
		return "Oe";
	case 0x00DC:
		return "Ue";
	case 0x00DF:
		return "ss";
	case 0x2018:
	case 0x2019:
		return "'";
	case 0x201C:
	case 0x201D:
		return "'";
	case 0x2013:
	case 0x2014:
		return "-";
	case 0x2026:
		return "...";
	case 0x203C:
		return "!!";
	case 0x2049:
		return "!?";
	case 0x2757:
	case 0x2755:
	case 0xFF01:
		return "!";
	default:
		return NULL;
	}
}

static void clean_ascii(char *dst, size_t cap, const char *src)
{
	size_t n = 0;
	for (; src && *src && n + 1 < cap; ++src) {
		unsigned char c = (unsigned char)*src;
		if (c >= 32 && c < 127 && c != '"' && c != '\\') {
			if (c == ' ' && (n == 0 || dst[n - 1] == ' ')) {
				continue;
			}
			dst[n++] = (char)c;
		} else if (c >= 0xC2 && c <= 0xDF && src[1]) {
			unsigned cp = ((c & 0x1Fu) << 6) | ((unsigned char)src[1] & 0x3Fu);
			const char *rep = ascii_for_codepoint(cp);
			for (size_t i = 0; rep && rep[i] && n + 1 < cap; ++i) {
				dst[n++] = rep[i];
			}
			++src;
		} else if (c >= 0xE0 && c <= 0xEF && src[1] && src[2]) {
			unsigned cp = ((c & 0x0Fu) << 12) | (((unsigned char)src[1] & 0x3Fu) << 6) |
				      ((unsigned char)src[2] & 0x3Fu);
			const char *rep = ascii_for_codepoint(cp);
			for (size_t i = 0; rep && rep[i] && n + 1 < cap; ++i) {
				dst[n++] = rep[i];
			}
			src += 2;
		}
	}
	bool truncated = (src && *src != '\0');
	if (truncated && n > 12) {
		size_t cut = n;
		while (cut > 8 && dst[cut - 1] != ' ') {
			--cut;
		}
		if (cut > 8) {
			n = cut;
		}
	}
	while (n > 0 && dst[n - 1] == ' ') {
		--n;
	}
	dst[n] = '\0';
}

static void normalize_choice(char *dst, size_t cap, const char *raw, const char *const *valid,
			     size_t count, const char *fallback)
{
	if (raw) {
		for (size_t i = 0; i < count; ++i) {
			if (!strcmp(raw, valid[i])) {
				snprintf(dst, cap, "%s", valid[i]);
				return;
			}
		}
	}
	snprintf(dst, cap, "%s", fallback);
}

static void normalize_mood(char *dst, size_t cap, const char *raw)
{
	static const char *const valid[] = {"idle",  "calm", "cheer", "hurry",
					    "alert", "rain", "sleep"};
	normalize_choice(dst, cap, raw, valid, ARRAY_SIZE(valid), "idle");
}

static void normalize_move(char *dst, size_t cap, const char *raw)
{
	static const char *const valid[] = {"roam", "dash", "hop", "sneak", "pace", "chill"};
	normalize_choice(dst, cap, raw, valid, ARRAY_SIZE(valid), "roam");
}

static void normalize_emote(char *dst, size_t cap, const char *raw)
{
	static const char *const valid[] = {"none",     "heart", "spark", "music",
					    "question", "alert", "zzz",   "sweat"};
	normalize_choice(dst, cap, raw, valid, ARRAY_SIZE(valid), "none");
}

/* Extract a JSON string field value (unescaping \", \\, \n) starting anywhere in json. */
static bool extract_json_string(const char *json, const char *key, char *out, size_t cap)
{
	char pat[32];
	snprintf(pat, sizeof(pat), "\"%s\"", key);
	const char *p = strstr(json, pat);
	if (!p) {
		return false;
	}
	p += strlen(pat);
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
		++p;
	}
	if (*p != ':') {
		return false;
	}
	++p;
	while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') {
		++p;
	}
	if (*p != '"') {
		return false;
	}
	++p;
	size_t n = 0;
	while (*p && *p != '"') {
		if (*p == '\\' && p[1]) {
			++p;
			if (*p == 'u' && isxdigit((unsigned char)p[1]) &&
			    isxdigit((unsigned char)p[2]) && isxdigit((unsigned char)p[3]) &&
			    isxdigit((unsigned char)p[4])) {
				char hex[5] = {p[1], p[2], p[3], p[4], '\0'};
				unsigned cp = (unsigned)strtoul(hex, NULL, 16);
				const char *rep = ascii_for_codepoint(cp);
				if (cp >= 32 && cp < 127 && n + 1 < cap) {
					out[n++] = (char)cp;
				} else {
					for (size_t i = 0; rep && rep[i] && n + 1 < cap; ++i) {
						out[n++] = rep[i];
					}
				}
				p += 4;
			} else {
				char ch = *p == 'n' || *p == 'r' || *p == 't' ? ' ' : *p;
				if (n + 1 < cap) {
					out[n++] = ch;
				}
			}
		} else {
			if (n + 1 < cap) {
				out[n++] = *p;
			}
		}
		++p;
	}
	out[n] = '\0';
	return n > 0;
}

static int extract_json_int(const char *json, const char *key, int fallback)
{
	char pat[32];
	snprintf(pat, sizeof(pat), "\"%s\"", key);
	const char *p = strstr(json, pat);
	if (!p) {
		return fallback;
	}
	p += strlen(pat);
	while (*p && *p != ':') {
		++p;
	}
	if (*p != ':') {
		return fallback;
	}
	++p;
	while (*p == ' ' || *p == '\t') {
		++p;
	}
	if (*p != '-' && !isdigit((unsigned char)*p)) {
		return fallback;
	}
	return atoi(p);
}

static float extract_json_float(const char *json, const char *end, const char *key, float fallback)
{
	char pat[24];
	snprintf(pat, sizeof(pat), "\"%s\"", key);
	const char *p = strstr(json, pat);
	if (!p || (end && p >= end)) {
		return fallback;
	}
	p += strlen(pat);
	while (p < end && *p && *p != ':') {
		++p;
	}
	if ((end && p >= end) || *p != ':') {
		return fallback;
	}
	++p;
	while (p < end && (*p == ' ' || *p == '\t')) {
		++p;
	}
	if ((end && p >= end) || (*p != '-' && *p != '.' && !isdigit((unsigned char)*p))) {
		return fallback;
	}
	return strtof(p, NULL);
}

static bool extract_json_str_bounded(const char *json, const char *end, const char *key, char *out,
				     size_t cap)
{
	char pat[24];
	snprintf(pat, sizeof(pat), "\"%s\"", key);
	const char *p = strstr(json, pat);
	if (!p || (end && p >= end)) {
		return false;
	}
	p += strlen(pat);
	while (p < end && (*p == ' ' || *p == '\t' || *p == ':')) {
		++p;
	}
	if ((end && p >= end) || *p != '"') {
		return false;
	}
	++p;
	size_t n = 0;
	while (p < end && *p && *p != '"') {
		if (n + 1 < cap) {
			out[n++] = *p;
		}
		++p;
	}
	out[n] = '\0';
	return n > 0;
}

static void parse_ai_clip(const char *json, const char *caption, struct rig_clip *clip)
{
	memset(clip, 0, sizeof(*clip));
	if (caption) {
		snprintf(clip->caption, sizeof(clip->caption), "%.39s", caption);
	}
	const char *kf_key = strstr(json, "\"kf\"");
	if (kf_key) {
		const char *arr = strchr(kf_key, '[');
		const char *arr_end = arr ? strchr(arr, ']') : NULL;
		if (arr && arr_end) {
			const char *p = arr + 1;
			uint16_t prev_t = 0;
			while (p < arr_end && clip->kf_count < RIG_MAX_KEYFRAMES) {
				const char *obj = strchr(p, '{');
				if (!obj || obj >= arr_end) {
					break;
				}
				const char *obj_end = strchr(obj, '}');
				if (!obj_end || obj_end > arr_end) {
					break;
				}
				struct rig_keyframe *k = &clip->kf[clip->kf_count];
				int t = (int)extract_json_float(obj, obj_end, "t",
								(float)(clip->kf_count * 18));
				if (clip->kf_count == 0) {
					t = 0;
				} else if (t <= (int)prev_t) {
					t = (int)prev_t + 10;
				}
				if (t > 120) {
					t = 120;
				}
				prev_t = (uint16_t)t;
				k->t = prev_t;
				float x = extract_json_float(obj, obj_end, "x", 50.0f);
				k->x = x < 18.0f ? 18.0f : x > 80.0f ? 80.0f : x;
				float lift = extract_json_float(obj, obj_end, "lift", 0.0f);
				k->lift = lift < 0.0f ? 0.0f : lift > 14.0f ? 14.0f : lift;
				float sq = extract_json_float(obj, obj_end, "squash", 1.0f);
				k->squash = sq < 0.6f ? 0.6f : sq > 1.3f ? 1.3f : sq;
				float ln = extract_json_float(obj, obj_end, "lean", 0.0f);
				k->lean = ln < -1.0f ? -1.0f : ln > 1.0f ? 1.0f : ln;
				float hd = extract_json_float(obj, obj_end, "head", 0.0f);
				k->head = hd < -2.0f ? -2.0f : hd > 6.0f ? 6.0f : hd;
				float al = extract_json_float(obj, obj_end, "arm_l", 0.0f);
				k->arm_l = al < -1.0f ? -1.0f : al > 1.0f ? 1.0f : al;
				float ar = extract_json_float(obj, obj_end, "arm_r", 0.0f);
				k->arm_r = ar < -1.0f ? -1.0f : ar > 1.0f ? 1.0f : ar;
				float ex = extract_json_float(obj, obj_end, "extra", 0.0f);
				k->extra = ex < -1.0f ? -1.0f : ex > 1.0f ? 1.0f : ex;
				char fbuf[16] = {0};
				if (extract_json_str_bounded(obj, obj_end, "face", fbuf,
							     sizeof(fbuf))) {
					k->face = companion_rig_parse_face(fbuf);
				}
				clip->kf_count++;
				p = obj_end + 1;
			}
		}
	}

	char pmode[16] = {0};
	if (extract_json_string(json, "prop_mode", pmode, sizeof(pmode))) {
		clip->prop_mode = companion_rig_parse_prop_mode(pmode);
	}
	const char *pk = strstr(json, "\"prop\"");
	if (pk && clip->prop_mode != RIG_PROP_NONE) {
		const char *arr = strchr(pk, '[');
		const char *arr_end = arr ? strchr(arr, ']') : NULL;
		if (arr && arr_end) {
			const char *p = arr + 1;
			int r = 0;
			while (p < arr_end && r < 8) {
				const char *q = strchr(p, '"');
				if (!q || q >= arr_end) {
					break;
				}
				++q;
				uint8_t bits = 0;
				int col = 0;
				while (q < arr_end && *q && *q != '"') {
					if (col < 8 && (*q == '1' || *q == '#')) {
						bits |= (uint8_t)(0x80U >> col);
					}
					++col;
					++q;
				}
				clip->prop_rows[r++] = bits;
				p = q + 1;
			}
			if (r == 0) {
				clip->prop_mode = RIG_PROP_NONE;
			}
		} else {
			clip->prop_mode = RIG_PROP_NONE;
		}
	}
}

static bool ai_network_ready(const struct hub_config *cfg)
{
	if (!hub_config_ai_ready(cfg)) {
		return false;
	}
	if (!desk_hub_network_wifi_is_enabled() || desk_hub_network_ap_is_enabled()) {
		return false;
	}
	return true;
}

static struct hub_config exec_cfg SCRIPT_RAM;
static struct ai_beat test_beat SCRIPT_RAM;
static char esc_ctx_buf[320] SCRIPT_RAM;
static char esc_hist_buf[160] SCRIPT_RAM;
static char hist_raw_buf[140] SCRIPT_RAM;
static char life_raw_buf[160] SCRIPT_RAM;
static char esc_life_buf[200] SCRIPT_RAM;

static void execute_request_locked(const char *name, const char *ctx, struct ai_beat *out)
{
	memset(out, 0, sizeof(*out));
	hub_config_get(&exec_cfg);
	if (!ai_network_ready(&exec_cfg)) {
		snprintf(out->error, sizeof(out->error), "AI disabled or Wi-Fi unavailable");
		return;
	}

	k_mutex_lock(&ai_lock, K_FOREVER);
	snprintf(hist_raw_buf, sizeof(hist_raw_buf), "%s | %s | %s", history[0], history[1],
		 history[2]);
	k_mutex_unlock(&ai_lock);
	life_snapshot_text(life_raw_buf, sizeof(life_raw_buf), NULL, NULL, NULL);
	if (companion_ai_memory_read(name ? name : "mochi", mem_buf, sizeof(mem_buf)) != 0) {
		format_default_memory(name, mem_buf, sizeof(mem_buf));
	}
	json_escape(esc_mem, sizeof(esc_mem), mem_buf);
	json_escape(esc_ctx_buf, sizeof(esc_ctx_buf), ctx);
	json_escape(esc_hist_buf, sizeof(esc_hist_buf), hist_raw_buf);
	json_escape(esc_life_buf, sizeof(esc_life_buf), life_raw_buf);

	const char *model = exec_cfg.ai_model[0]
				    ? exec_cfg.ai_model
				    : (!strcmp(exec_cfg.ai_provider, "groq") ? "openai/gpt-oss-120b"
									     : "gpt-4.1-nano");
	const char *extra = strstr(model, "gpt-oss") ? "\"reasoning_effort\":\"low\"," : "";
	const char *acts = actions_for(name);
	int req_len = snprintf(
		req_buf, sizeof(req_buf),
		"{\"model\":\"%s\",%s\"temperature\":1.0,\"max_tokens\":1000,\"messages\":["
		"{\"role\":\"system\",\"content\":\"You direct a living pixel desk pet on stage "
		"x=18..76 (right props near x=90). Follow this companion memory.md strictly: "
		"%s "
		"Reply ONLY compact JSON: "
		"{\\\"mood\\\":\\\"idle|calm|cheer|hurry|alert|rain|sleep\\\","
		"\\\"act\\\":\\\"%s\\\",\\\"move\\\":\\\"roam|dash|hop|sneak|pace|chill\\\","
		"\\\"x\\\":18-76,\\\"caption\\\":\\\"<=26 chars (3-5 words)\\\","
		"\\\"next_mood\\\":\\\"...\\\",\\\"next_act\\\":\\\"...\\\",\\\"next_move\\\":\\\"."
		"..\\\","
		"\\\"next_x\\\":18-76,\\\"next_caption\\\":\\\"<=26 chars (3-5 words)\\\","
		"\\\"kf\\\":[{\\\"t\\\":0,\\\"x\\\":40,\\\"lift\\\":0,\\\"squash\\\":1.0,"
		"\\\"lean\\\":0,\\\"head\\\":0,\\\"arm_l\\\":0,\\\"arm_r\\\":0,\\\"extra\\\":0,"
		"\\\"face\\\":\\\"normal|happy|shock|smug|sleep|dizzy|love\\\"}]}. "
		"Short punchy ASCII only (strictly <=26 chars, no emojis). Pick a funny signature "
		"act from the list so the buddy performs its custom visual gag, plus 4 expressive "
		"keyframes (t=0..75, lift 0..12, head -2..5, arms -1..1) reacting to Desk + Life "
		"drives. Never repeat recent lines.\"},"
		"{\"role\":\"user\",\"content\":\"Desk: %s. Life: %s. Avoid: %s\"}]}",
		model, extra, esc_mem, acts[0] ? acts : "idle", esc_ctx_buf, esc_life_buf,
		esc_hist_buf);
	if (req_len <= 0 || (size_t)req_len >= sizeof(req_buf)) {
		snprintf(out->error, sizeof(out->error), "Prompt too large");
		return;
	}

	size_t resp_len = 0;
	int status = 0;
	int rc = desk_hub_http_client_post_json(exec_cfg.ai_url, exec_cfg.ai_key, req_buf,
						AI_TIMEOUT_MS, resp_buf, sizeof(resp_buf),
						&resp_len, &status);
	if (rc != 0) {
		snprintf(out->error, sizeof(out->error), "Network error (%d)", rc);
		return;
	}
	if (status < 200 || status >= 300) {
		char err_msg[64] = {0};
		if (extract_json_string(resp_buf, "message", err_msg, sizeof(err_msg))) {
			char clean[64];
			clean_ascii(clean, sizeof(clean), err_msg);
			snprintf(out->error, sizeof(out->error), "HTTP %d: %.50s", status, clean);
		} else {
			snprintf(out->error, sizeof(out->error), "HTTP %d from AI provider",
				 status);
		}
		return;
	}

	const char *search_root = strstr(resp_buf, "\"choices\"");
	if (!search_root) {
		search_root = resp_buf;
	}
	if (!extract_json_string(search_root, "content", content_buf, sizeof(content_buf))) {
		snprintf(out->error, sizeof(out->error), "Unexpected AI response format");
		return;
	}
	const char *json = strchr(content_buf, '{');
	if (!json) {
		/* Model replied with plain text instead of JSON — still usable as a caption! */
		normalize_mood(out->data.mood, sizeof(out->data.mood), "idle");
		normalize_move(out->data.move, sizeof(out->data.move), "roam");
		normalize_emote(out->data.emote, sizeof(out->data.emote), "none");
		clean_ascii(out->data.caption, sizeof(out->data.caption), content_buf);
		out->ok = out->data.caption[0] != '\0';
		if (!out->ok) {
			snprintf(out->error, sizeof(out->error), "Empty AI reply");
		}
		return;
	}

	char raw_mood[20] = {0}, raw_act[20] = {0}, raw_move[20] = {0}, raw_emote[20] = {0};
	char raw_cap[64] = {0}, raw_nmood[20] = {0}, raw_nact[20] = {0}, raw_nmove[20] = {0};
	char raw_nemote[20] = {0}, raw_ncap[64] = {0};
	extract_json_string(json, "mood", raw_mood, sizeof(raw_mood));
	extract_json_string(json, "act", raw_act, sizeof(raw_act));
	extract_json_string(json, "move", raw_move, sizeof(raw_move));
	extract_json_string(json, "emote", raw_emote, sizeof(raw_emote));
	extract_json_string(json, "caption", raw_cap, sizeof(raw_cap));
	extract_json_string(json, "next_mood", raw_nmood, sizeof(raw_nmood));
	extract_json_string(json, "next_act", raw_nact, sizeof(raw_nact));
	extract_json_string(json, "next_move", raw_nmove, sizeof(raw_nmove));
	extract_json_string(json, "next_emote", raw_nemote, sizeof(raw_nemote));
	extract_json_string(json, "next_caption", raw_ncap, sizeof(raw_ncap));

	normalize_mood(out->data.mood, sizeof(out->data.mood), raw_mood);
	normalize_action(out->data.act, sizeof(out->data.act), name, raw_act);
	normalize_move(out->data.move, sizeof(out->data.move), raw_move);
	normalize_emote(out->data.emote, sizeof(out->data.emote), raw_emote);
	clean_ascii(out->data.caption, sizeof(out->data.caption), raw_cap);
	if (raw_nmood[0]) {
		normalize_mood(out->data.next_mood, sizeof(out->data.next_mood), raw_nmood);
	}
	if (raw_nact[0]) {
		normalize_action(out->data.next_act, sizeof(out->data.next_act), name, raw_nact);
	}
	if (raw_nmove[0]) {
		normalize_move(out->data.next_move, sizeof(out->data.next_move), raw_nmove);
	}
	if (raw_nemote[0]) {
		normalize_emote(out->data.next_emote, sizeof(out->data.next_emote), raw_nemote);
	}
	clean_ascii(out->data.next_caption, sizeof(out->data.next_caption), raw_ncap);
	int fx = extract_json_int(json, "x", 0);
	if (fx == 0) {
		fx = extract_json_int(json, "focus_x", 0);
	}
	out->data.focus_x = (fx >= 18 && fx <= 82) ? fx : 0;
	int nx = extract_json_int(json, "next_x", 0);
	out->data.next_x = (nx >= 18 && nx <= 82) ? nx : 0;

	if (!out->data.caption[0]) {
		if (out->data.next_caption[0]) {
			snprintf(out->data.caption, sizeof(out->data.caption), "%s",
				 out->data.next_caption);
			out->data.next_caption[0] = '\0';
		} else {
			snprintf(out->data.caption, sizeof(out->data.caption), "%s",
				 out->data.act[0] ? out->data.act : "Check this out!");
		}
	}
	parse_ai_clip(json, out->data.caption, &out->data.clip);

	k_mutex_lock(&ai_lock, K_FOREVER);
	snprintf(history[history_idx % 3], sizeof(history[0]), "%s", out->data.caption);
	history_idx++;
	life_ensure_locked();
	life.curiosity = clamp_int(life.curiosity - 8, 30, 95);
	k_mutex_unlock(&ai_lock);

	out->ok = true;
	LOG_INF("AI beat for %s: mood=%s act=%s kf=%u prop=%u caption=\"%s\"", name ? name : "?",
		out->data.mood, out->data.act[0] ? out->data.act : "-", out->data.clip.kf_count,
		out->data.clip.prop_mode, out->data.caption);
}

static void execute_request(const char *name, const char *ctx, struct ai_beat *out)
{
	k_mutex_lock(&exec_lock, K_FOREVER);
	execute_request_locked(name, ctx, out);
	k_mutex_unlock(&exec_lock);
}

static void ai_worker(void *a, void *b, void *c)
{
	ARG_UNUSED(a);
	ARG_UNUSED(b);
	ARG_UNUSED(c);

	char name[AVATAR_NAME_MAX];
	char ctx[256];
	k_mutex_lock(&ai_lock, K_FOREVER);
	snprintf(name, sizeof(name), "%s", pending_name);
	snprintf(ctx, sizeof(ctx), "%s", pending_ctx);
	k_mutex_unlock(&ai_lock);

	execute_request(name, ctx, &worker_beat);

	k_mutex_lock(&ai_lock, K_FOREVER);
	result_beat = worker_beat;
	state = AI_DONE;
	k_mutex_unlock(&ai_lock);
}

bool companion_ai_is_enabled(void)
{
	struct hub_config cfg;
	hub_config_get(&cfg);
	return ai_network_ready(&cfg);
}

bool companion_ai_start(const char *name, const char *context)
{
	if (!companion_ai_is_enabled()) {
		return false;
	}
	k_mutex_lock(&ai_lock, K_FOREVER);
	if (state == AI_RUNNING) {
		k_mutex_unlock(&ai_lock);
		return false;
	}
	snprintf(pending_name, sizeof(pending_name), "%s", name ? name : "mochi");
	snprintf(pending_ctx, sizeof(pending_ctx), "%s", context ? context : "card=solo");
	state = AI_RUNNING;
	k_mutex_unlock(&ai_lock);

	k_thread_create(&ai_thread, ai_stack, K_THREAD_STACK_SIZEOF(ai_stack), ai_worker, NULL,
			NULL, NULL, CONFIG_MAIN_THREAD_PRIORITY, 0, K_NO_WAIT);
	k_thread_name_set(&ai_thread, "desk_hub_ai");
	return true;
}

bool companion_ai_take_beat(struct companion_ai_beat *out)
{
	if (!out) {
		return false;
	}
	k_mutex_lock(&ai_lock, K_FOREVER);
	if (state != AI_DONE) {
		k_mutex_unlock(&ai_lock);
		return false;
	}
	struct ai_beat beat = result_beat;
	state = AI_IDLE;
	k_mutex_unlock(&ai_lock);
	if (!beat.ok) {
		return false;
	}
	*out = beat.data;
	return true;
}

static int lua_ai_enabled(lua_State *L)
{
	lua_pushboolean(L, companion_ai_is_enabled());
	return 1;
}

static int lua_ai_request(lua_State *L)
{
	char active[AVATAR_NAME_MAX] = "mochi";
	const char *name = active;
	const char *ctx = "card=clock";
	if (lua_gettop(L) >= 2) {
		name = luaL_optstring(L, 1, "mochi");
		ctx = luaL_optstring(L, 2, "card=clock");
	} else if (lua_gettop(L) == 1) {
		(void)avatar_store_get_active(active, sizeof(active));
		ctx = luaL_optstring(L, 1, "card=clock");
	} else {
		(void)avatar_store_get_active(active, sizeof(active));
	}
	lua_pushboolean(L, companion_ai_start(name, ctx));
	return 1;
}

static int lua_ai_event(lua_State *L)
{
	const char *kind = luaL_optstring(L, 1, "");
	companion_ai_record_event(kind);
	return 0;
}

static int lua_ai_poll(lua_State *L)
{
	k_mutex_lock(&ai_lock, K_FOREVER);
	if (state != AI_DONE) {
		k_mutex_unlock(&ai_lock);
		lua_pushnil(L);
		return 1;
	}
	struct ai_beat beat = result_beat;
	state = AI_IDLE;
	k_mutex_unlock(&ai_lock);

	if (!beat.ok) {
		lua_pushboolean(L, false);
		return 1;
	}
	lua_newtable(L);
	lua_pushstring(L, beat.data.mood);
	lua_setfield(L, -2, "mood");
	if (beat.data.act[0]) {
		lua_pushstring(L, beat.data.act);
		lua_setfield(L, -2, "act");
	}
	lua_pushstring(L, beat.data.move);
	lua_setfield(L, -2, "move");
	lua_pushstring(L, beat.data.emote);
	lua_setfield(L, -2, "emote");
	lua_pushstring(L, beat.data.caption);
	lua_setfield(L, -2, "caption");
	if (beat.data.focus_x > 0) {
		lua_pushinteger(L, beat.data.focus_x);
		lua_setfield(L, -2, "focus_x");
	}
	if (beat.data.next_mood[0]) {
		lua_pushstring(L, beat.data.next_mood);
		lua_setfield(L, -2, "next_mood");
	}
	if (beat.data.next_act[0]) {
		lua_pushstring(L, beat.data.next_act);
		lua_setfield(L, -2, "next_act");
	}
	if (beat.data.next_move[0]) {
		lua_pushstring(L, beat.data.next_move);
		lua_setfield(L, -2, "next_move");
	}
	if (beat.data.next_emote[0]) {
		lua_pushstring(L, beat.data.next_emote);
		lua_setfield(L, -2, "next_emote");
	}
	if (beat.data.next_x > 0) {
		lua_pushinteger(L, beat.data.next_x);
		lua_setfield(L, -2, "next_x");
	}
	if (beat.data.next_caption[0]) {
		lua_pushstring(L, beat.data.next_caption);
		lua_setfield(L, -2, "next_caption");
	}
	if (beat.data.clip.kf_count >= 2) {
		lua_newtable(L);
		for (uint8_t i = 0; i < beat.data.clip.kf_count; ++i) {
			const struct rig_keyframe *k = &beat.data.clip.kf[i];
			lua_newtable(L);
			lua_pushinteger(L, k->t);
			lua_setfield(L, -2, "t");
			lua_pushnumber(L, (double)k->x);
			lua_setfield(L, -2, "x");
			lua_pushnumber(L, (double)k->lift);
			lua_setfield(L, -2, "lift");
			lua_pushnumber(L, (double)k->squash);
			lua_setfield(L, -2, "squash");
			lua_pushnumber(L, (double)k->lean);
			lua_setfield(L, -2, "lean");
			lua_pushnumber(L, (double)k->head);
			lua_setfield(L, -2, "head");
			lua_pushnumber(L, (double)k->arm_l);
			lua_setfield(L, -2, "arm_l");
			lua_pushnumber(L, (double)k->arm_r);
			lua_setfield(L, -2, "arm_r");
			lua_pushnumber(L, (double)k->extra);
			lua_setfield(L, -2, "extra");
			lua_pushinteger(L, k->face);
			lua_setfield(L, -2, "face");
			lua_rawseti(L, -2, i + 1);
		}
		lua_setfield(L, -2, "kf");
		if (beat.data.clip.prop_mode != RIG_PROP_NONE) {
			static const char *const pm[] = {"none", "float", "orbit",
							 "head", "fly",   "bounce"};
			lua_pushstring(L, pm[MIN((unsigned)beat.data.clip.prop_mode, 5U)]);
			lua_setfield(L, -2, "prop_mode");
			lua_newtable(L);
			for (int r = 0; r < 8; ++r) {
				char row[9];
				for (int c = 0; c < 8; ++c) {
					row[c] = (beat.data.clip.prop_rows[r] & (0x80U >> c)) ? '#'
											      : '.';
				}
				row[8] = '\0';
				lua_pushstring(L, row);
				lua_rawseti(L, -2, r + 1);
			}
			lua_setfield(L, -2, "prop");
		}
	}
	return 1;
}

void companion_ai_register_lua(lua_State *L)
{
	lua_newtable(L);
	const luaL_Reg funcs[] = {
		{"enabled", lua_ai_enabled},
		{"request", lua_ai_request},
		{"poll", lua_ai_poll},
		{"event", lua_ai_event},
		{NULL, NULL},
	};
	luaL_setfuncs(L, funcs, 0);
	lua_setfield(L, -2, "ai");
}

int companion_ai_test_json(char *out, size_t capacity)
{
	k_mutex_lock(&exec_lock, K_FOREVER);
	hub_config_get(&exec_cfg);
	if (!hub_config_ai_ready(&exec_cfg)) {
		k_mutex_unlock(&exec_lock);
		snprintf(out, capacity,
			 "{\"ok\":false,\"error\":\"Select a provider and save your API key "
			 "first.\"}");
		return 400;
	}
	if (!desk_hub_network_wifi_is_enabled() || desk_hub_network_ap_is_enabled()) {
		k_mutex_unlock(&exec_lock);
		snprintf(out, capacity,
			 "{\"ok\":false,\"error\":\"Wi-Fi is offline. Connect Wi-Fi first.\"}");
		return 503;
	}
	char name[AVATAR_NAME_MAX] = "mochi";
	(void)avatar_store_get_active(name, sizeof(name));

	execute_request_locked(name, "scene=test;prop_x=90;event=user clicked Test Companion AI",
			       &test_beat);
	if (!test_beat.ok) {
		char esc[128];
		json_escape(esc, sizeof(esc), test_beat.error);
		k_mutex_unlock(&exec_lock);
		snprintf(out, capacity, "{\"ok\":false,\"error\":\"%s\"}", esc);
		return 502;
	}
	char cap_esc[64], ncap_esc[64];
	int bond = 55, energy = 75, curiosity = 60;
	life_snapshot_text(life_raw_buf, sizeof(life_raw_buf), &bond, &energy, &curiosity);
	json_escape(cap_esc, sizeof(cap_esc), test_beat.data.caption);
	json_escape(ncap_esc, sizeof(ncap_esc), test_beat.data.next_caption);
	snprintf(out, capacity,
		 "{\"ok\":true,\"companion\":\"%s\",\"mood\":\"%s\",\"act\":\"%s\","
		 "\"move\":\"%s\",\"x\":%d,\"emote\":\"%s\",\"caption\":\"%s\","
		 "\"next_mood\":\"%s\",\"next_act\":\"%s\",\"next_move\":\"%s\","
		 "\"next_x\":%d,\"next_emote\":\"%s\",\"next_caption\":\"%s\","
		 "\"kf_count\":%u,\"prop_mode\":%u,\"bond\":%d,\"energy\":%d,\"curiosity\":%d}",
		 name, test_beat.data.mood, test_beat.data.act, test_beat.data.move,
		 test_beat.data.focus_x, test_beat.data.emote, cap_esc, test_beat.data.next_mood,
		 test_beat.data.next_act, test_beat.data.next_move, test_beat.data.next_x,
		 test_beat.data.next_emote, ncap_esc, (unsigned)test_beat.data.clip.kf_count,
		 (unsigned)test_beat.data.clip.prop_mode, bond, energy, curiosity);
	k_mutex_unlock(&exec_lock);
	return 200;
}
