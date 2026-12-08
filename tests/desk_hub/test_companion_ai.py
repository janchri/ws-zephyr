# SPDX-FileCopyrightText: Copyright (c) 2026 Christoph Jans <jans.christoph@gmail.com>
# SPDX-License-Identifier: Apache-2.0
"""Exercise data/cards/ai.lua cue enforcement, parsing, keyframes, and life stats."""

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
SET_RIG(read(root .. "/cards/rig.lua"))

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

local ai = assert(loadfile(root .. "/cards/ai.lua"))()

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
local rig = assert(loadfile(root .. "/cards/rig.lua"))()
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


if __name__ == '__main__':
    unittest.main()
