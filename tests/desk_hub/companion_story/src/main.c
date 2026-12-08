/*
 * SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include "companion_story.h"

#include <string.h>
#include <zephyr/ztest.h>

ZTEST(companion_story, test_classify_cue)
{
	zassert_equal(companion_story_classify_cue("app=matchday;tag=m:1;cue=sad;Down 0:2"),
		      CUE_SAD);
	zassert_equal(companion_story_classify_cue("app=transit;tag=t:S8:1;cue=panic;S8 1m"),
		      CUE_PANIC);
	zassert_equal(companion_story_classify_cue("app=transit;tag=t:53:2;cue=hurry;53 4m"),
		      CUE_HURRY);
	zassert_equal(companion_story_classify_cue("app=matchday;tag=m:0;cue=worried;Tied 1:1"),
		      CUE_WORRIED);
	zassert_equal(companion_story_classify_cue("app=matchday;tag=m:1;cue=cheer;GOAL!"),
		      CUE_CHEER);
	zassert_equal(companion_story_classify_cue("app=pomodoro;tag=p:f;cue=quiet;focus 20m"),
		      CUE_QUIET);
	zassert_equal(companion_story_classify_cue("app=clock;tag=c:n;cue=night;23:30"), CUE_NIGHT);
	zassert_equal(companion_story_classify_cue("app=weather;tag=w:rain;cue=rain;4C RAIN"),
		      CUE_RAIN);
	zassert_equal(companion_story_classify_cue("app=clock;tag=c:d;cue=open;12:00"), CUE_OPEN);

	/* Fallback keyword heuristics when cue= is absent. */
	zassert_equal(companion_story_classify_cue("app=matchday;fav trailing behind 0:1"),
		      CUE_SAD);
	zassert_equal(companion_story_classify_cue("app=transit;RUN!! S8 1m"), CUE_PANIC);
	zassert_equal(companion_story_classify_cue("app=transit;+8m delay on Bus 53"), CUE_WORRIED);
	zassert_equal(companion_story_classify_cue("app=pomodoro;focus 15m"), CUE_QUIET);
	zassert_equal(companion_story_classify_cue(NULL), CUE_OPEN);
}

ZTEST(companion_story, test_extract_tag)
{
	char tag[48];

	companion_story_extract_tag("app=matchday;tag=m:Gladbach:-1;cue=sad;Down 0:1", tag,
				    sizeof(tag));
	zassert_str_equal(tag, "m:Gladbach:-1");

	companion_story_extract_tag("app=clock;cue=open", tag, sizeof(tag));
	zassert_str_equal(tag, "");

	companion_story_extract_tag(NULL, tag, sizeof(tag));
	zassert_str_equal(tag, "");
}

ZTEST(companion_story, test_find_json_val_ignores_reasoning)
{
	/* Simulate Groq reasoning model whose "reasoning" mentions fake "content" keys. */
	const char *resp = "{\"choices\":[{\"message\":{"
			   "\"reasoning\":\"Drafting \\\"content\\\": "
			   "\\\"{\\\\\\\"mood\\\\\\\":\\\\\\\"cheer\\\\\\\"}\\\" wait no.\","
			   "\"content\":\"{\\\"mood\\\":\\\"sad\\\",\\\"act\\\":\\\"hatdrop\\\","
			   "\\\"choreo\\\":\\\"droop_sigh\\\",\\\"target\\\":\\\"center\\\","
			   "\\\"caption\\\":\\\"Spell fizzled...\\\",\\\"next_mood\\\":\\\"sad\\\","
			   "\\\"next_act\\\":\\\"orb\\\",\\\"next_choreo\\\":\\\"droop_sigh\\\","
			   "\\\"next_target\\\":\\\"left\\\",\\\"next_caption\\\":\\\"Need "
			   "comeback charm\\\"}\""
			   "}}]}";
	char scratch[512];
	struct companion_ai_beat beat;
	char err[64] = {0};

	bool ok = companion_story_parse_response(
		resp, "app=matchday;tag=m:Gladbach:-1;cue=sad;Gladbach 0:1 BVB", "hatdrop|orb",
		"strut|levitate|storm|hatdrop|firework|orb|bow|snooze", scratch, sizeof(scratch),
		&beat, err, sizeof(err));
	zassert_true(ok, "parse failed: %s", err);
	zassert_str_equal(beat.mood, "sad");
	zassert_str_equal(beat.act, "hatdrop");
	zassert_str_equal(beat.choreo, "droop_sigh");
	zassert_str_equal(beat.caption, "Spell fizzled...");
	zassert_equal(beat.focus_x, 50);
	zassert_str_equal(beat.next_act, "orb");
	zassert_str_equal(beat.next_caption, "Need comeback charm");
	zassert_equal(beat.next_x, 28);
	zassert_str_equal(beat.ctx_tag, "m:Gladbach:-1");
}

ZTEST(companion_story, test_enforce_overrides_off_tone_beats)
{
	/* LLM mistakenly sends celebratory cheer/firework/hop_cheer while team is trailing! */
	const char *resp =
		"{\"choices\":[{\"message\":{\"content\":"
		"\"{\\\"mood\\\":\\\"cheer\\\",\\\"act\\\":\\\"firework\\\","
		"\\\"choreo\\\":\\\"hop_cheer\\\",\\\"target\\\":\\\"center\\\","
		"\\\"caption\\\":\\\"Rough goal...\\\",\\\"next_mood\\\":\\\"cheer\\\","
		"\\\"next_act\\\":\\\"bow\\\",\\\"next_choreo\\\":\\\"show_off\\\","
		"\\\"next_target\\\":\\\"right\\\",\\\"next_caption\\\":\\\"Still hoping\\\"}\""
		"}}]}";
	char scratch[512];
	struct companion_ai_beat beat;
	char err[64] = {0};

	bool ok = companion_story_parse_response(
		resp, "app=matchday;tag=m:Gladbach:-1;cue=sad;Gladbach 0:2 BVB", "hatdrop|orb",
		"strut|levitate|storm|hatdrop|firework|orb|bow|snooze", scratch, sizeof(scratch),
		&beat, err, sizeof(err));
	zassert_true(ok, "parse failed: %s", err);
	/* Both Beat 1 and Beat 2 must be forced into cue=sad allowed values. */
	zassert_str_equal(beat.mood, "sad");
	zassert_str_equal(beat.act, "hatdrop");
	zassert_str_equal(beat.choreo, "droop_sigh");
	zassert_str_equal(beat.next_mood, "sad");
	zassert_str_equal(beat.next_act, "hatdrop");
	zassert_str_equal(beat.next_choreo, "droop_sigh");
}

ZTEST(companion_story, test_panic_and_german_umlaut_ascii)
{
	const char *resp =
		"{\"choices\":[{\"message\":{\"content\":"
		"\"{\\\"mood\\\":\\\"panic\\\",\\\"act\\\":\\\"shriek\\\","
		"\\\"choreo\\\":\\\"dash_panic\\\",\\\"target\\\":\\\"right\\\","
		"\\\"caption\\\":\\\"S8 M\\u00fcnchen \\u2014 lauf!!\\\","
		"\\\"next_mood\\\":\\\"hurry\\\",\\\"next_act\\\":\\\"strut\\\","
		"\\\"next_choreo\\\":\\\"startle_jump\\\",\\\"next_target\\\":\\\"prop\\\","
		"\\\"next_caption\\\":\\\"Schl\\u00fcssel packen!\\\"}\""
		"}}]}";
	char scratch[512];
	struct companion_ai_beat beat;
	char err[64] = {0};

	bool ok = companion_story_parse_response(
		resp, "app=transit;tag=t:S8:1;cue=panic;S8 Flughafen 1m", "shriek|strut",
		"strut|opera|sneak|headbang|glare|shriek|boogie|fluff|snooze", scratch,
		sizeof(scratch), &beat, err, sizeof(err));
	zassert_true(ok, "parse failed: %s", err);
	zassert_str_equal(beat.mood, "panic");
	zassert_str_equal(beat.act, "shriek");
	zassert_str_equal(beat.choreo, "dash_panic");
	zassert_str_equal(beat.caption, "S8 Muenchen - lauf!!");
	zassert_equal(beat.focus_x, 68);
	zassert_str_equal(beat.next_mood, "hurry");
	zassert_str_equal(beat.next_act, "strut");
	zassert_str_equal(beat.next_choreo, "startle_jump");
	zassert_str_equal(beat.next_caption, "Schluessel packen!");
	zassert_equal(beat.next_x, 68);
}

ZTEST(companion_story, test_plain_text_fallback_and_request_builder)
{
	const char *plain_resp =
		"{\"choices\":[{\"message\":{\"content\":\"Quiet focus time!\"}}]}";
	char scratch[256];
	struct companion_ai_beat beat;
	char err[64] = {0};

	bool ok = companion_story_parse_response(
		plain_resp, "app=pomodoro;tag=p:f;cue=quiet;focus 20m", "loaf|stretch",
		"prowl|stretch|zoomies|tail|knead|loaf", scratch, sizeof(scratch), &beat, err,
		sizeof(err));
	zassert_true(ok, "plain fallback failed: %s", err);
	zassert_str_equal(beat.caption, "Quiet focus time!");
	zassert_str_equal(beat.mood, "calm");
	zassert_str_equal(beat.choreo, "bask_calm");
	zassert_str_equal(beat.act, "loaf");

	char req[2048];
	int n = companion_story_build_request(req, sizeof(req), "llama-3.3-70b-versatile", CUE_SAD,
					      "loaf|tail", "Mochi cat", "app=matchday;cue=sad",
					      "bond=3", "none");
	zassert_true(n > 0 && n < (int)sizeof(req));
	zassert_not_null(strstr(req, "llama-3.3-70b-versatile"));
	zassert_not_null(strstr(req, "loaf|tail"));
	zassert_not_null(strstr(req, "droop_sigh|pace_worry"));
}

ZTEST_SUITE(companion_story, NULL, NULL, NULL, NULL, NULL);
