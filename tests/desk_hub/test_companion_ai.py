# SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
# SPDX-License-Identifier: Apache-2.0
"""Exercise data/lib/ai.lua cue enforcement, parsing, keyframes, and life stats."""

import shutil
import subprocess
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LUA = shutil.which('lua5.4') or shutil.which('lua')


@unittest.skipUnless(LUA, 'Lua is required for companion AI tests')
class CompanionAiTests(unittest.TestCase):
    def test_story_cues_parsing_keyframes_and_life_stats(self):
        script = r'''
local root = arg[1]
local saved_life = nil
local last_post = nil
local poll_reply = nil

local function read(p) local f = assert(io.open(p)); local s = f:read("a"); f:close(); return s end
assert(load(read(root .. "/web/preview_shim.lua"), "shim"))()
SET_RIG(read(root .. "/lib/rig.lua"))

hub.clock = function()
  return {year = 2026, month = 12, day = 8, hour = 14, minute = 0, second = 0}
end
hub.config = function()
  return {ai_enabled = true, ai_provider = "groq", ai_model = "openai/gpt-oss-120b"}
end
hub.device = function() return {wifi_enabled = true, ap_mode = false} end
hub.rig.get_cue_acts = function(cue)
  if cue == "sad" then return "loaf|tail" end
  return "loaf|zoomies|knead|tail|prowl"
end
hub.memory = {
  read = function(name) return "# " .. name .. "\nBossy black cat." end,
  read_life = function() return saved_life end,
  write_life = function(s) saved_life = s; return true end,
}
hub.http.post_ai = function(body) last_post = body; return 42 end
hub.http.poll = function(id) assert(id == 42); local r = poll_reply; poll_reply = nil; return r end

local ai = assert(loadfile(root .. "/lib/ai.lua"))()

-- Cue classification
assert(ai.classify_cue("app=matchday;tag=m:1;cue=sad;Down 0:2") == "sad")
assert(ai.classify_cue("app=transit;tag=t:S8:1;cue=panic;S8 1m") == "panic")
assert(ai.classify_cue("app=transit;tag=t:53:2;cue=hurry;53 4m") == "hurry")
assert(ai.classify_cue("app=matchday;tag=m:0;cue=worried;Tied 1:1") == "worried")
assert(ai.classify_cue("app=matchday;tag=m:1;cue=cheer;GOAL!") == "cheer")
assert(ai.classify_cue("app=pomodoro;tag=p:f;cue=quiet;focus 20m") == "quiet")
assert(ai.classify_cue("app=clock;tag=c:n;cue=night;23:30") == "night")
assert(ai.classify_cue("app=weather;tag=w:rain;cue=rain;4C RAIN") == "rain")
assert(ai.classify_cue("app=matchday;fav trailing behind 0:1") == "sad")
assert(ai.classify_cue("app=transit;RUN!! S8 1m") == "panic")
assert(ai.classify_cue("app=transit;+8m delay on Bus 53") == "worried")
assert(ai.classify_cue("app=pomodoro;focus 15m") == "quiet")

-- Off-tone enforcement (sad cue rejects cheer/hop_cheer and clamps act to cue_acts)
local off_tone = '{"choices":[{"message":{"reasoning":"thinking","content":'
  .. '"{\\"mood\\":\\"cheer\\",\\"act\\":\\"zoomies\\",\\"choreo\\":\\"hop_cheer\\",'
  .. '\\"caption\\":\\"Party time!\\",\\"next_mood\\":\\"cheer\\",\\"next_act\\":\\"knead\\",'
  .. '\\"next_choreo\\":\\"loop_twirl\\",\\"next_caption\\":\\"Still sad...\\"}"}}]}'
local b = ai.parse_response(
  off_tone, "app=matchday;tag=m:1;cue=sad;Down 0:2", "loaf|tail", "loaf|zoomies|knead|tail"
)
assert(b and b.mood == "sad" and b.act == "loaf" and b.choreo == "droop_sigh")
assert(b.next_mood == "sad" and b.next_act == "loaf" and b.next_choreo == "droop_sigh")
assert(b.tag == "m:1")

-- Umlaut ASCII cleaning & keyframes
local with_kf = '{"choices":[{"message":{"content":'
  .. '"{\\"mood\\":\\"panic\\",\\"act\\":\\"zoomies\\",\\"choreo\\":\\"dash_panic\\",\\"x\\":70,'
  .. '\\"caption\\":\\"M\195\188nchen S8 l\195\164uft!\\",'
  .. '\\"kf\\":[{\\"t\\":0,\\"x\\":50,\\"lift\\":0},'
  .. '{\\"t\\":20,\\"x\\":70,\\"lift\\":6,\\"face\\":\\"shock\\"}]}"}}]}'
local bk = ai.parse_response(with_kf, "app=transit;cue=panic;S8 1m", "zoomies", "zoomies|loaf")
assert(bk and bk.caption == "Muenchen S8 laeuft!", "got: " .. tostring(bk and bk.caption))
assert(bk.kf and #bk.kf == 2 and bk.kf[2].lift == 6)

-- Plain text fallback
local plain = '{"choices":[{"message":{"content":"Need chin scratches..."}}]}'
local bp = ai.parse_response(plain, "app=matchday;cue=sad", "loaf", "loaf")
assert(bp and bp.mood == "sad" and bp.caption == "Need chin scratches...")

-- Life stats & async request/poll
ai.event("pet")
ai.event("sip")
assert(saved_life and saved_life:find("pets=1", 1, true) and saved_life:find("cups=1", 1, true))
assert(ai.life_snapshot():find("bond=65", 1, true))

assert(ai.request("app=weather;tag=w:rain;cue=rain;4C RAIN"))
assert(last_post and last_post:find('"reasoning_effort":"low"', 1, true))
assert(last_post:find("bond=65", 1, true))
poll_reply = {status = 200, body = plain}
local polled = ai.poll()
assert(polled and polled.mood == "rain" and polled.caption == "Need chin scratches...")
print("companion ai lua ok")
'''
        res = subprocess.run(
            [LUA, '-', str(ROOT / 'applications/desk-hub/data')],
            input=script,
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
        self.assertIn('companion ai lua ok', res.stdout)

    def test_rig_clips_choreos_and_acts(self):
        script = r'''
local root = arg[1]
local rig = assert(loadfile(root .. "/lib/rig.lua"))()
rig.reset(2)
rig.set_acts({idle = {"prowl", "loaf"}, sad = {"loaf", "tail"}})
assert(rig.get_cue_acts("sad") == "loaf|tail")
assert(rig.get_cue_acts("open"):find("prowl", 1, true))
local p = {}
assert(rig.play_choreo("hop_cheer", 60, "Goal!"))
rig.step(p, {look_x = 90})
assert(p.ai and p.choreo == "hop_cheer" and rig.caption() == "Goal!")
assert(rig.play_clip({
  caption = "Custom jump",
  kf = {
    {t = 0, x = 40, lift = 0, face = "normal"},
    {t = 20, x = 66, lift = 8, face = "shock"},
  },
}))
for _ = 1, 20 do rig.step(p) end
assert(p.lift > 5 and p.face == 2 and rig.caption() == "Custom jump")
print("rig ok")
'''
        res = subprocess.run(
            [LUA, '-', str(ROOT / 'applications/desk-hub/data')],
            input=script,
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
        self.assertIn('rig ok', res.stdout)

    def test_dashboard_http_never_dropped_during_ai_post(self):
        script = r'''
local root = arg[1]
local function read(p) local f = assert(io.open(p)); local s = f:read("a"); f:close(); return s end
assert(load(read(root .. "/web/preview_shim.lua"), "shim"))()
SET_RIG(read(root .. "/lib/rig.lua"))
for _, c in ipairs({"ai", "dashboard"}) do
  REG_CARD(c, read(root .. "/lib/" .. c .. ".lua"))
end
for _, c in ipairs({"transit", "bundesliga"}) do
  REG_CARD(c, read(root .. "/apps/" .. c .. ".lua"))
end
REG("mochi", read(root .. "/avatars/mochi.lua"))
SET_ACT("mochi")
SET_CLK(2026, 12, 8, 14, 0, 0, "14:00:00", "2026-12-08")
SET_CFG(25, 45, "DONNERSBERGERBR.", "de:09162:8", "Munich", "CET", 87, "transit,bundesliga", 0)
hub.config = function()
  return {
    city = "Munich", tz = "CET", stop_id = "de:09162:8", stop_name = "DONNERSBERGERBR.",
    team_id = 87, cards = "transit,bundesliga", auto_rotate = 0,
    ai_enabled = true, ai_provider = "groq", ai_model = "openai/gpt-oss-120b",
  }
end
-- Single-slot HTTP worker like firmware http_service.c (takes 4 ticks per request)
local inflight = nil
local seq = 0
local mvg_json = '[{"plannedDepartureTime":1796739000000,"realtime":true,'
  .. '"realtimeDepartureTime":1796739000000,"transportType":"SBAHN","label":"S8",'
  .. '"destination":"Flughafen","cancelled":false,"delayInMinutes":0}]'
local bl1_json = '[{"leagueSeason":2026,"group":{"groupOrderID":12},'
  .. '"matchDateTimeUTC":"2026-12-05T14:30:00Z","matchIsFinished":true,'
  .. '"team1":{"teamId":6,"shortName":"Leverkusen"},'
  .. '"team2":{"teamId":87,"shortName":"Gladbach"},'
  .. '"matchResults":[{"resultOrderID":2,"pointsTeam1":3,"pointsTeam2":1}],"goals":[]}]'
local ai_json = '{"choices":[{"message":{"content":'
  .. '"{\\"mood\\":\\"idle\\",\\"caption\\":\\"Hi!\\"}"}}]}'
hub.http.get = function(url)
  if inflight then return nil, "an HTTP request is already running" end
  seq = seq + 1
  local body = url:find("mvg.de", 1, true) and mvg_json or bl1_json
  inflight = {id = seq, left = 4, status = 200, body = body}
  return seq
end
local last_ai_body = ""
hub.http.post_ai = function(body)
  if inflight then return nil, "an HTTP request is already running" end
  last_ai_body = body
  seq = seq + 1
  inflight = {id = seq, left = 6, status = 200, body = ai_json}
  return seq
end
hub.http.poll = function(id)
  if not inflight or inflight.id ~= id then return nil end
  inflight.left = inflight.left - 1
  if inflight.left > 0 then return nil end
  local r = {status = inflight.status, body = inflight.body}
  inflight = nil
  return r
end

local app = hub.module.load("dashboard").app({cards = "transit,bundesliga"})
local transit_txt, match_cap, match_txt = "", "", ""
for i = 1, 50 do
  local w = app.render("tick")
  if i == 15 then
    for _, x in ipairs(w) do if x.text then transit_txt = transit_txt .. " " .. x.text end end
    app.render("right")
  elseif i == 16 then
    for _, x in ipairs(w) do if x.text then match_cap = match_cap .. " " .. x.text end end
  elseif i == 50 then
    for _, x in ipairs(w) do if x.text then match_txt = match_txt .. " " .. x.text end end
  end
end
assert(transit_txt:find("S8", 1, true), "transit missing S8: " .. transit_txt)
assert(match_txt:find("Leverkusen 3:1 Gladbach", 1, true), "matchday missing score: " .. match_txt)
assert(match_cap:find("Gladbach lost 1:3", 1, true), "matchday caption wrong: " .. match_cap)
assert(last_ai_body:find("tag=m:Gladbach:-1", 1, true), "bad ai tag: " .. last_ai_body)
assert(
  last_ai_body:find("fav=Gladbach LOST (Leverkusen 3:1 Gladbach FINAL)", 1, true),
  "bad ai ext: " .. last_ai_body
)
print("dashboard http arbitration ok")
'''
        res = subprocess.run(
            [LUA, '-', str(ROOT / 'applications/desk-hub/data')],
            input=script,
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
        self.assertIn('dashboard http arbitration ok', res.stdout)

    def test_dashboard_hosts_custom_cards_and_standalone_apps(self):
        script = r'''
local root = arg[1]
local function read(p) local f = assert(io.open(p)); local s = f:read("a"); f:close(); return s end
assert(load(read(root .. "/web/preview_shim.lua"), "shim"))()
SET_RIG(read(root .. "/lib/rig.lua"))
for _, m in ipairs({"ai", "dashboard"}) do
  REG_CARD(m, read(root .. "/lib/" .. m .. ".lua"))
end
for _, a in ipairs({"desk", "game_of_life", "calendar"}) do
  REG_CARD(a, read(root .. "/apps/" .. a .. ".lua"))
end
REG_CARD("my_custom", [[
local n = 0
return {
  id = "my_custom",
  state = function() return {tag = "c:" .. n, mood = "idle", caption = "Custom #" .. n} end,
  on_select = function() n = n + 1 end,
  draw = function(ctx) ctx.add_text("HELLO CUSTOM " .. n, 10, 10, 2) end,
}
]])
REG("mochi", read(root .. "/avatars/mochi.lua"))
SET_ACT("mochi")
SET_CLK(2026, 12, 8, 14, 0, 0, "14:00:00", "2026-12-08")
SET_CFG(25, 45, "STOP", "id", "Munich", "CET", 87, "my_custom,game_of_life,calendar,missing_app", 0)

local app = hub.module.load("dashboard").app()
local function text_of(w)
  local out = {}
  for _, x in ipairs(w) do if x.text then out[#out + 1] = x.text end end
  return table.concat(out, " ")
end

-- Page 1: custom card (missing_app was silently skipped)
local w1 = app.render("tick")
assert(text_of(w1):find("HELLO CUSTOM 0", 1, true), text_of(w1))
assert(text_of(w1):find("MY_CU", 1, true), "expected fallback pill: " .. text_of(w1))
w1 = app.render("select")
assert(text_of(w1):find("HELLO CUSTOM 1", 1, true), text_of(w1))

-- Page 2: standalone app (conway) runs full-screen and accepts select
local w2 = app.render("right")
assert(text_of(w2):find("GAME OF LIFE", 1, true), text_of(w2))
assert(w2[2] and w2[2].type == "grid")
w2 = app.render("select")
assert(type(w2) == "table" and #w2 >= 1)
w2 = app.render("tick")
assert(type(w2) == "table" and #w2 >= 1)

-- Page 3: standalone app (calendar)
local w3 = app.render("right")
assert(text_of(w3):find("December 2026", 1, true), text_of(w3))

-- Legacy alias clock -> desk works too
local legacy = hub.module.load("dashboard").app({cards = "clock,weather"})
local wl = legacy.render("tick")
assert(text_of(wl):find("DESK", 1, true), text_of(wl))
print("dynamic dashboard apps ok")
'''
        res = subprocess.run(
            [LUA, '-', str(ROOT / 'applications/desk-hub/data')],
            input=script,
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
        self.assertIn('dynamic dashboard apps ok', res.stdout)

    def test_ai_multi_beat_sequence_and_one_minute_cadence(self):
        script = r'''
local root = arg[1]
local function read(p) local f = assert(io.open(p)); local s = f:read("a"); f:close(); return s end
assert(load(read(root .. "/web/preview_shim.lua"), "shim"))()
SET_RIG(read(root .. "/lib/rig.lua"))
for _, m in ipairs({"ai", "dashboard"}) do
  REG_CARD(m, read(root .. "/lib/" .. m .. ".lua"))
end
REG_CARD("desk", read(root .. "/apps/desk.lua"))
REG("mochi", read(root .. "/avatars/mochi.lua"))
SET_ACT("mochi")
SET_CLK(2026, 12, 8, 14, 0, 0, "14:00:00", "2026-12-08")
SET_CFG(25, 45, "STOP", "id", "Munich", "CET", 87, "desk", 0)
hub.config = function()
  return {
    city = "Munich", tz = "CET", cards = "desk", auto_rotate = 0,
    ai_enabled = true, ai_provider = "groq", ai_model = "openai/gpt-oss-120b",
  }
end
local ai_calls, seq, inflight, next_status = 0, 0, nil, 200
local items = {}
for k = 1, 8 do
  items[k] = string.format(
    '{\\"mood\\":\\"idle\\",\\"act\\":\\"prowl\\",\\"choreo\\":\\"hover_swoop\\",'
    .. '\\"caption\\":\\"Beat %d\\"}', k)
end
local eight_beats = '{"choices":[{"message":{"content":"{\\"beats\\":['
  .. table.concat(items, ",") .. ']}"}}]}'
-- Beat-to-beat choreo variety enforcement: consecutive identical choreos must rotate.
local parsed = hub.module.load("ai").parse_response(
  eight_beats, "app=desk;cue=open", "prowl", "prowl")
assert(parsed and #parsed.beats == 8)
for k = 2, 8 do
  assert(parsed.beats[k].choreo ~= parsed.beats[k - 1].choreo, "duplicate choreo at beat " .. k)
end
hub.http.get = function()
  seq = seq + 1
  inflight = {id = seq, status = 200, body = "{}"}
  return seq
end
hub.http.post_ai = function(body)
  assert(body:find("10 varied beats", 1, true), "prompt missing 10-beat instruction")
  ai_calls = ai_calls + 1
  seq = seq + 1
  inflight = {id = seq, status = next_status, body = eight_beats}
  return seq
end
hub.http.poll = function(id)
  if inflight and inflight.id == id then
    local r = {status = inflight.status, body = inflight.body}
    inflight = nil
    return r
  end
end

local logs = {}
hub.log = function(m) logs[#logs + 1] = m end
local app = hub.module.load("dashboard").app({cards = "desk"})
local seen = {}
for i = 1, 610 do
  local w = app.render("tick")
  for _, x in ipairs(w) do
    if x.text and x.text:match("^Beat %d$") then seen[x.text] = true end
  end
end
assert(#logs >= 9 and logs[1]:find("ai queued 8 beats", 1, true), "expected beat queue log")
assert(ai_calls == 1, "expected 1 AI call in ~60s, got " .. ai_calls)
for k = 1, 8 do
  assert(seen["Beat " .. k], "missing Beat " .. k)
end
-- By tick 630 (> 60s after tick 20 call), the 2nd AI call fires; return 429 and check 120s backoff!
next_status = 429
for i = 1, 20 do app.render("tick") end
assert(ai_calls == 2, "expected 2nd AI call after 60s, got " .. ai_calls)
next_status = 200
for i = 1, 1180 do app.render("tick") end
assert(ai_calls == 2, "expected 429 backoff to hold 120s, got " .. ai_calls)
for i = 1, 30 do app.render("tick") end
assert(ai_calls == 3, "expected 3rd AI call after 120s backoff, got " .. ai_calls)
print("multi-beat 1-min ai ok")
'''
        res = subprocess.run(
            [LUA, '-', str(ROOT / 'applications/desk-hub/data')],
            input=script,
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
        self.assertIn('multi-beat 1-min ai ok', res.stdout)

    def test_rotation_scales_beat_count_and_sends_rich_transit_data(self):
        script = r'''
local root = arg[1]
local function read(p) local f = assert(io.open(p)); local s = f:read("a"); f:close(); return s end
assert(load(read(root .. "/web/preview_shim.lua"), "shim"))()
SET_RIG(read(root .. "/lib/rig.lua"))
for _, m in ipairs({"ai", "dashboard"}) do
  REG_CARD(m, read(root .. "/lib/" .. m .. ".lua"))
end
for _, a in ipairs({"desk", "transit"}) do
  REG_CARD(a, read(root .. "/apps/" .. a .. ".lua"))
end
REG("mochi", read(root .. "/avatars/mochi.lua"))
SET_ACT("mochi")
SET_CLK(2026, 12, 8, 14, 0, 0, "14:00:00", "2026-12-08")
-- Even if config has legacy auto_rotate=15, dashboard clamps minimum rotation to 30s (5 beats).
SET_CFG(25, 45, "MARIENPLATZ", "de:09162:2", "Munich", "CET", 87, "desk,transit", 15)
hub.config = function()
  return {
    city = "Munich", tz = "CET", stop_id = "de:09162:2", stop_name = "MARIENPLATZ",
    cards = "desk,transit", auto_rotate = 15,
    ai_enabled = true, ai_provider = "groq", ai_model = "openai/gpt-oss-120b",
  }
end
local mvg_json = '['
  .. '{"plannedDepartureTime":1796739000000,"realtime":true,"realtimeDepartureTime":1796739000000,'
  .. '"transportType":"SBAHN","label":"S8","destination":"Flughafen","delayInMinutes":0},'
  .. '{"plannedDepartureTime":1796739120000,"realtime":true,"realtimeDepartureTime":1796739120000,'
  .. '"transportType":"UBAHN","label":"U3","destination":"Moosach","delayInMinutes":2},'
  .. '{"plannedDepartureTime":1796739240000,"realtime":true,"realtimeDepartureTime":1796739240000,'
  .. '"transportType":"BUS","label":"52","destination":"Tierpark","delayInMinutes":0}]'
local wx_json = '{"current":{"temperature_2m":9.2,"weather_code":61,"is_day":1},'
  .. '"hourly":{"temperature_2m":[5,6,7,8,8,8,9,9,9,8,9,10,11,10,9,8,7,7,6],'
  .. '"weather_code":[61,61,61,61,61,61,61,61,61,61,61,61,3,3,3,3,3,3,3]}}'
local posts, seq, inflight = {}, 0, nil
local function make_beats(prefix, n)
  local items = {}
  for k = 1, n do
    items[k] = string.format(
      '{\\"mood\\":\\"idle\\",\\"act\\":\\"prowl\\",\\"choreo\\":\\"hover_swoop\\",'
      .. '\\"caption\\":\\"%s %d\\"}', prefix, k)
  end
  return '{"choices":[{"message":{"content":"{\\"beats\\":['
    .. table.concat(items, ",") .. ']}"}}]}'
end
hub.http.get = function(url)
  seq = seq + 1
  local body = url:find("mvg.de", 1, true) and mvg_json or wx_json
  inflight = {id = seq, body = body}
  return seq
end
hub.http.post_ai = function(body)
  posts[#posts + 1] = body
  seq = seq + 1
  local prefix = body:find("app=transit", 1, true) and "Tr" or "Dk"
  inflight = {id = seq, body = make_beats(prefix, 5)}
  return seq
end
hub.http.poll = function(id)
  if inflight and inflight.id == id then
    local r = {status = 200, body = inflight.body}
    inflight = nil
    return r
  end
end

local app = hub.module.load("dashboard").app()
for i = 1, 340 do app.render("tick") end
-- Call 1 on Desk (~tick 20), Call 2 right after 30s rotation to Transit (~tick 308).
assert(#posts == 2, "expected 2 calls across 34s, got " .. #posts)
assert(posts[1]:find("Write 5 varied beats", 1, true), "30s rotation should request 5 beats")
assert(posts[1]:find("app=desk", 1, true) and posts[1]:find("9C RAIN", 1, true), posts[1])
assert(posts[1]:find("NOON CLD 11C", 1, true), "desk forecast missing: " .. posts[1])
assert(posts[2]:find("Write 5 varied beats", 1, true), "transit should request 5 beats")
assert(posts[2]:find("app=transit", 1, true), posts[2])
assert(posts[2]:find("SBAHN S8->Flughafen", 1, true), "missing S-Bahn: " .. posts[2])
assert(posts[2]:find("UBAHN U3->Moosach", 1, true), "missing U-Bahn: " .. posts[2])
assert(posts[2]:find("BUS 52->Tierpark", 1, true), "missing Bus: " .. posts[2])
print("rotation beat scaling ok")
'''
        res = subprocess.run(
            [LUA, '-', str(ROOT / 'applications/desk-hub/data')],
            input=script,
            capture_output=True,
            text=True,
            check=False,
        )
        self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
        self.assertIn('rotation beat scaling ok', res.stdout)


if __name__ == '__main__':
    unittest.main()
