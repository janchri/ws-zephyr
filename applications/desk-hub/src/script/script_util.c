/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#define _POSIX_C_SOURCE 200809L

#include "script_util.h"

#include <lauxlib.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <zephyr/sys/clock.h>

static bool is_leap_year(int y)
{
	return (y % 4 == 0) && ((y % 100 != 0) || (y % 400 == 0));
}

static int month_days(int y, int m)
{
	static const int days[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};

	if (m < 1 || m > 12) {
		return 30;
	}
	return (m == 2 && is_leap_year(y)) ? 29 : days[m - 1];
}

/* Proleptic Gregorian days since 1970-01-01 (Thursday). */
static int64_t days_from_civil(int y, int m, int d)
{
	if (m <= 2) {
		y -= 1;
		m += 12;
	}
	return (int64_t)365 * y + y / 4 - y / 100 + y / 400 + (153 * m - 457) / 5 + d - 719469;
}

static bool parse_iso_utc(const char *s, int *y, int *m, int *d, int *h, int *mi, int *sec)
{
	if (!s) {
		return false;
	}
	int yy = 0, mm = 0, dd = 0, hh = 0, mn = 0, ss = 0;
	int n = sscanf(s, "%4d-%2d-%2dT%2d:%2d:%2d", &yy, &mm, &dd, &hh, &mn, &ss);
	if (n < 5 || mm < 1 || mm > 12 || dd < 1 || dd > 31 || hh < 0 || hh > 23 || mn < 0 ||
	    mn > 59) {
		return false;
	}
	*y = yy;
	*m = mm;
	*d = dd;
	*h = hh;
	*mi = mn;
	if (sec) {
		*sec = (n >= 6 && ss >= 0 && ss <= 59) ? ss : 0;
	}
	return true;
}

static bool utc_now_parts(int *y, int *m, int *d, int *h, int *mi, int *sec)
{
	struct timespec now;
	struct tm utc;

	if (sys_clock_gettime(SYS_CLOCK_REALTIME, &now) != 0 || !gmtime_r(&now.tv_sec, &utc)) {
		return false;
	}
	*y = utc.tm_year + 1900;
	*m = utc.tm_mon + 1;
	*d = utc.tm_mday;
	*h = utc.tm_hour;
	*mi = utc.tm_min;
	*sec = utc.tm_sec;
	return true;
}

static int lua_time_days(lua_State *L)
{
	int y = (int)luaL_checkinteger(L, 1);
	int m = (int)luaL_checkinteger(L, 2);
	int d = (int)luaL_checkinteger(L, 3);
	lua_pushinteger(L, (lua_Integer)days_from_civil(y, m, d));
	return 1;
}

static int lua_time_parse_iso(lua_State *L)
{
	if (lua_isnoneornil(L, 1)) {
		lua_pushnil(L);
		return 1;
	}
	const char *s = luaL_checkstring(L, 1);
	int y, m, d, h, mi;
	if (!parse_iso_utc(s, &y, &m, &d, &h, &mi, NULL)) {
		lua_pushnil(L);
		return 1;
	}
	int64_t mins = days_from_civil(y, m, d) * 1440 + h * 60 + mi;
	lua_pushinteger(L, (lua_Integer)mins);
	return 1;
}

static int lua_time_now_min(lua_State *L)
{
	int y, m, d, h, mi, sec;
	if (!utc_now_parts(&y, &m, &d, &h, &mi, &sec)) {
		return luaL_error(L, "clock unavailable");
	}
	lua_pushinteger(L, (lua_Integer)(days_from_civil(y, m, d) * 1440 + h * 60 + mi));
	return 1;
}

static int lua_time_now_sec(lua_State *L)
{
	int y, m, d, h, mi, sec;
	if (!utc_now_parts(&y, &m, &d, &h, &mi, &sec)) {
		return luaL_error(L, "clock unavailable");
	}
	int64_t secs = (days_from_civil(y, m, d) * 1440 + h * 60 + mi) * 60 + sec;
	lua_pushinteger(L, (lua_Integer)secs);
	return 1;
}

static int lua_time_local(lua_State *L)
{
	const char *tz = luaL_optstring(L, 1, "CET");
	int y, m, d, h, mi, sec = 0;
	if (lua_isnoneornil(L, 2)) {
		if (!utc_now_parts(&y, &m, &d, &h, &mi, &sec)) {
			return luaL_error(L, "clock unavailable");
		}
	} else {
		const char *iso = luaL_checkstring(L, 2);
		if (!parse_iso_utc(iso, &y, &m, &d, &h, &mi, &sec)) {
			lua_pushnil(L);
			return 1;
		}
	}

	int64_t utc_min = days_from_civil(y, m, d) * 1440 + h * 60 + mi;
	int off = 0;
	char label[12] = "UTC";
	/* EU DST: last Sunday of March 01:00 UTC to last Sunday of October 01:00 UTC. */
	bool is_eu =
		!strcmp(tz, "CET") || !strcmp(tz, "GMT") || !strcmp(tz, "UK") || !strcmp(tz, "EET");
	/* US DST: 2nd Sunday of March 02:00 std to 1st Sunday of November 02:00 dst. */
	bool is_us = !strcmp(tz, "EST") || !strcmp(tz, "CST") || !strcmp(tz, "MST") ||
		     !strcmp(tz, "PST");
	if (is_eu) {
		int dow_mar = (int)(((days_from_civil(y, 3, 31) + 4) % 7 + 7) % 7);
		int dow_oct = (int)(((days_from_civil(y, 10, 31) + 4) % 7 + 7) % 7);
		int64_t start_min = (days_from_civil(y, 3, 31 - dow_mar) * 24 + 1) * 60;
		int64_t end_min = (days_from_civil(y, 10, 31 - dow_oct) * 24 + 1) * 60;
		bool dst = utc_min >= start_min && utc_min < end_min;
		int std_off = !strcmp(tz, "CET") ? 1 : !strcmp(tz, "EET") ? 2 : 0;
		const char *std_lbl = !strcmp(tz, "CET")   ? "CET"
				      : !strcmp(tz, "EET") ? "EET"
							   : "GMT";
		const char *dst_lbl = !strcmp(tz, "CET")   ? "CEST"
				      : !strcmp(tz, "EET") ? "EEST"
							   : "BST";
		off = std_off + (dst ? 1 : 0);
		snprintf(label, sizeof(label), "%s", dst ? dst_lbl : std_lbl);
	} else if (is_us) {
		int std_off = !strcmp(tz, "EST")   ? -5
			      : !strcmp(tz, "CST") ? -6
			      : !strcmp(tz, "MST") ? -7
						   : -8;
		const char *dst_lbl = !strcmp(tz, "EST")   ? "EDT"
				      : !strcmp(tz, "CST") ? "CDT"
				      : !strcmp(tz, "MST") ? "MDT"
							   : "PDT";
		int dow_mar1 = (int)(((days_from_civil(y, 3, 1) + 4) % 7 + 7) % 7);
		int second_sun_mar = 1 + (7 - dow_mar1) % 7 + 7;
		int dow_nov1 = (int)(((days_from_civil(y, 11, 1) + 4) % 7 + 7) % 7);
		int first_sun_nov = 1 + (7 - dow_nov1) % 7;
		int64_t start_min =
			(days_from_civil(y, 3, second_sun_mar) * 24 + (2 - std_off)) * 60;
		int64_t end_min = (days_from_civil(y, 11, first_sun_nov) * 24 + (1 - std_off)) * 60;
		bool dst = utc_min >= start_min && utc_min < end_min;
		off = std_off + (dst ? 1 : 0);
		snprintf(label, sizeof(label), "%s", dst ? dst_lbl : tz);
	} else if (strcmp(tz, "UTC") != 0) {
		char *end = NULL;
		long v = strtol(tz, &end, 10);
		if (end && end != tz && v >= -12 && v <= 14) {
			off = (int)v;
		}
		if (off == 0) {
			snprintf(label, sizeof(label), "UTC");
		} else {
			snprintf(label, sizeof(label), "UTC%+d", off);
		}
	}

	h += off;
	if (h >= 24) {
		h -= 24;
		d += 1;
		if (d > month_days(y, m)) {
			d = 1;
			m += 1;
			if (m > 12) {
				m = 1;
				y += 1;
			}
		}
	} else if (h < 0) {
		h += 24;
		d -= 1;
		if (d < 1) {
			m -= 1;
			if (m < 1) {
				m = 12;
				y -= 1;
			}
			d = month_days(y, m);
		}
	}

	char hhmm[16], date_s[40], short_s[48];
	snprintf(hhmm, sizeof(hhmm), "%02u:%02u", (unsigned)h % 24u, (unsigned)mi % 60u);
	snprintf(date_s, sizeof(date_s), "%04d-%02u-%02u %s", y, (unsigned)m % 100u,
		 (unsigned)d % 100u, label);
	snprintf(short_s, sizeof(short_s), "%02u-%02u %02u:%02u %s", (unsigned)m % 100u,
		 (unsigned)d % 100u, (unsigned)h % 24u, (unsigned)mi % 60u, label);

	lua_newtable(L);
	lua_pushinteger(L, y);
	lua_setfield(L, -2, "year");
	lua_pushinteger(L, m);
	lua_setfield(L, -2, "month");
	lua_pushinteger(L, d);
	lua_setfield(L, -2, "day");
	lua_pushinteger(L, h);
	lua_setfield(L, -2, "hour");
	lua_pushinteger(L, mi);
	lua_setfield(L, -2, "minute");
	lua_pushinteger(L, sec);
	lua_setfield(L, -2, "second");
	lua_pushinteger(L, (lua_Integer)utc_min);
	lua_setfield(L, -2, "utc_min");
	lua_pushstring(L, label);
	lua_setfield(L, -2, "label");
	lua_pushstring(L, hhmm);
	lua_setfield(L, -2, "hhmm");
	lua_pushstring(L, date_s);
	lua_setfield(L, -2, "date");
	lua_pushstring(L, short_s);
	lua_setfield(L, -2, "short");
	return 1;
}

static int lua_text_ascii(lua_State *L)
{
	if (lua_isnoneornil(L, 1)) {
		lua_pushliteral(L, "");
		return 1;
	}
	size_t len = 0;
	const char *s = luaL_tolstring(L, 1, &len);
	luaL_Buffer b;
	luaL_buffinit(L, &b);
	for (size_t i = 0; i < len; ++i) {
		unsigned char c = (unsigned char)s[i];
		if (c == 0xC3 && i + 1 < len) {
			unsigned char n = (unsigned char)s[i + 1];
			const char *rep = NULL;
			if (n == 0xA4) {
				rep = "ae";
			} else if (n == 0xB6) {
				rep = "oe";
			} else if (n == 0xBC) {
				rep = "ue";
			} else if (n == 0x84) {
				rep = "Ae";
			} else if (n == 0x96) {
				rep = "Oe";
			} else if (n == 0x9C) {
				rep = "Ue";
			} else if (n == 0x9F) {
				rep = "ss";
			}
			if (rep) {
				luaL_addstring(&b, rep);
				++i;
				continue;
			}
		}
		luaL_addchar(&b, (char)c);
	}
	luaL_pushresult(&b);
	return 1;
}

void script_util_register(lua_State *L)
{
	lua_newtable(L);
	static const luaL_Reg time_funcs[] = {
		{"days", lua_time_days},        {"parse_iso", lua_time_parse_iso},
		{"now_min", lua_time_now_min},  {"now_sec", lua_time_now_sec},
		{"local_time", lua_time_local}, {NULL, NULL},
	};
	luaL_setfuncs(L, time_funcs, 0);
	lua_setfield(L, -2, "time");

	lua_newtable(L);
	static const luaL_Reg text_funcs[] = {
		{"ascii", lua_text_ascii},
		{NULL, NULL},
	};
	luaL_setfuncs(L, text_funcs, 0);
	lua_setfield(L, -2, "text");
}
