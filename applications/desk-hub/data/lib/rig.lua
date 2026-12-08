-- Shared companion animation rig (used by both firmware and browser preview as hub.rig).
local abs, sin = math.abs, math.sin
local TWO_PI = 6.2831853

local FACE_MAP = {
  normal = 0, happy = 1, cheer = 1, shock = 2, alert = 2, panic = 2,
  smug = 3, cool = 3, sleep = 4, zzz = 4, dizzy = 5, crash = 5,
  love = 6, heart = 6, blink = 7,
  sad = 8, loss = 8, behind = 8, down = 8, cry = 8, gloom = 8, worried = 8,
}

local CHOREO_ALIAS = {
  hop_cheer = "hop_cheer", hop = "hop_cheer",
  pace_worry = "pace_worry", pace = "pace_worry",
  droop_sigh = "droop_sigh", droop = "droop_sigh", sad = "droop_sigh",
  dash_panic = "dash_panic", dash = "dash_panic", panic = "dash_panic",
  startle_jump = "startle_jump", startle = "startle_jump", jump = "startle_jump",
  hover_swoop = "hover_swoop", swoop = "hover_swoop", roam = "hover_swoop",
  peek_shy = "peek_shy", sneak = "peek_shy", peek = "peek_shy",
  bask_calm = "bask_calm", chill = "bask_calm", calm = "bask_calm",
  show_off = "show_off", proud = "show_off", stretch = "show_off",
  loop_twirl = "loop_twirl", twirl = "loop_twirl",
}

local MOOD_GROUP = {
  sleep = "sleep", charge = "sleep", snooze = "sleep", hang = "sleep",
  calm = "calm", loaf = "calm", perch = "calm", innocent = "calm", orb = "calm", boot = "calm", radio = "calm",
  sad = "sad", behind = "sad", loss = "sad", sulk = "sad",
  worried = "worried", delay = "worried", tense = "worried", stubborn = "worried", stare = "worried", glare = "worried",
  stretch = "proud", bow = "proud", fluff = "proud", tall = "proud",
  rain = "rain", wash = "rain", storm = "rain",
  fly = "float", levitate = "float", chase = "float", twirl = "float",
  sneak = "sneak", prowl = "sneak", slink = "sneak", peek = "sneak", dive = "sneak",
  headbang = "rock", rave = "rock", boogie = "rock", juggle = "rock", drum = "rock", opera = "rock", fire = "rock", pollen = "rock",
  knead = "cozy", purr = "cozy", wave = "cozy",
  cheer = "cheer", dance = "cheer", firework = "cheer", bloom = "cheer", helmet = "cheer",
  hurry = "hurry", zoom = "hurry", zoomies = "hurry", strut = "hurry", trot = "hurry", joust = "hurry",
  panic = "panic", rush = "panic", overload = "panic", shriek = "panic",
  alert = "alert", caught = "alert", bray = "alert", buck = "alert", hatdrop = "alert", tail = "alert",
}

-- Flat clip arrays: {caption, t,xm(0=bx,1=tx,2=d1,3=abs),dx,dl(-1=0),sq,ln,hd,al,ar,ex,face, ...}
local CLIPS = {
  hop_cheer = {"Happy dance!",
    0,0,0,0,0.76,-0.20,-0.4,-0.4,0.4,0.3,1, 8,1,3,6.5,1.20,0.25,3.6,1.0,1.0,1.0,1,
    18,1,0,0,0.78,-0.15,0.6,-0.2,0.8,0.6,6, 28,1,-3,5.0,1.15,0.20,3.0,0.9,-0.3,1.0,1,
    42,1,0,0,1.0,0,0.4,0.2,0.2,0.4,1},
  pace_worry = {"Hmm, nervous...",
    0,0,0,0,0.92,0.25,-0.4,-0.3,0.2,-0.4,0, 14,1,7,0.8,0.95,0.35,0.4,0.4,-0.4,-0.6,8,
    28,1,-7,0.5,0.90,-0.35,-0.8,-0.4,0.4,-0.4,2, 42,1,0,0,0.88,0.10,-1.0,-0.5,-0.5,-0.7,8,
    54,1,0,0,0.92,0,-0.5,-0.3,-0.3,-0.5,0},
  droop_sigh = {"Sigh...",
    0,0,0,-1,0.88,0.15,-1.3,-0.8,-0.8,-0.7,8, 22,1,0,-1,0.78,0.22,-1.8,-0.95,-0.95,-0.9,8,
    44,1,0,-1,0.85,-0.10,-1.5,-0.85,-0.85,-0.7,8, 64,1,0,-1,0.88,0.10,-1.3,-0.8,-0.8,-0.7,8},
  dash_panic = {"HURRY!! GO!!",
    0,0,0,0,0.74,-0.35,-0.5,-0.5,0.5,0.6,2, 10,1,0,4.5,1.16,0.72,3.2,1.0,-0.8,1.0,2,
    20,1,-6,2.0,0.90,-0.55,2.5,-0.9,1.0,0.9,2, 32,1,0,5.0,1.18,0.65,4.0,1.0,1.0,1.0,2,
    44,1,0,1.0,0.95,0.15,1.8,0.5,0.5,0.7,2},
  startle_jump = {"Whoa!! Alert!!",
    0,0,0,0,0.70,-0.10,-0.4,0.1,0.1,0.4,2, 7,0,0,8.0,1.24,-0.25,4.8,1.0,1.0,1.0,2,
    17,1,3,3.0,0.88,0.30,3.2,0.9,0.3,-1.0,5, 26,1,0,0,0.78,-0.15,1.2,0.4,0.9,0.8,2,
    40,1,0,0,1.0,0,1.0,0.3,0.3,0.3,2},
  hover_swoop = {"Swooping!",
    0,0,0,1.5,0.96,-0.25,0.6,0.6,0.4,0.4,1, 16,2,0,6.5,1.08,0.45,2.0,0.95,-0.35,0.9,1,
    34,1,0,3.5,0.98,-0.40,1.2,-0.35,0.95,-0.7,3, 52,1,0,1.5,0.98,0,0.5,0.5,0.5,0.3,0},
  peek_shy = {"Sneaking...",
    0,0,0,0,0.78,0.40,-0.8,-0.4,0.2,-0.5,3, 18,1,0,0,0.74,0.52,-1.0,0.3,-0.3,0.3,3,
    30,1,0,2.2,1.10,-0.15,2.4,0.7,0.7,0.8,2, 46,1,0,0,0.88,0.10,0.2,-0.2,0.2,-0.2,0},
  bask_calm = {"Quiet watch...",
    0,1,0,0,0.96,-0.05,0.2,-0.2,-0.2,-0.1,0, 32,1,0,0.5,1.03,0.06,0.8,0.1,0.1,0.2,0,
    64,1,0,0,0.96,-0.05,0.2,-0.2,-0.2,-0.1,0},
  show_off = {"Ta-da!",
    0,0,0,0,0.76,-0.20,-1.0,-0.5,-0.5,-0.4,0, 14,1,0,2.0,1.22,0.15,4.4,0.9,0.9,1.0,3,
    30,1,0,0.5,1.08,0.40,2.0,-0.3,1.0,0.7,1, 46,1,0,0,1.0,0,0.4,0.1,0.1,0.2,0},
  loop_twirl = {"Loop-de-loop!",
    0,0,0,0,0.78,-0.40,-0.4,-0.6,-0.6,0.3,3, 11,1,6,7.5,1.15,0.65,2.5,0.9,-0.2,0.9,1,
    22,1,0,8.0,1.12,-0.65,3.2,-0.4,0.9,-0.9,5, 34,1,-4,2.5,0.90,0.25,1.4,0.8,0.8,0.8,1,
    46,1,0,1.0,1.0,0,0.6,0.4,0.4,0.3,1},
  none = {"Exploring desk...",
    0,0,0,0,0.96,0,0,-0.2,0.2,0.2,0, 22,1,0,1.5,1.04,0.22,1.2,0.4,-0.3,0.6,1,
    42,1,0,0,0.98,0,0.2,0.1,0.1,0.2,0},
  _sleep = {"Resting... zzz",
    0,3,52,0,0.85,0,-1.0,-0.7,-0.7,-0.3,4, 40,3,52,0,0.80,0.05,-1.2,-0.8,-0.8,-0.5,4,
    80,3,52,0,0.85,0,-1.0,-0.7,-0.7,-0.3,4},
  _rain = {"Keeping watch...",
    0,0,0,0,0.84,-0.18,-0.9,-0.5,-0.5,-0.5,0, 16,0,0,0,0.78,0.16,-1.1,-0.2,-0.2,-0.7,8,
    30,0,0,1.0,0.90,-0.12,0.2,0.3,-0.2,0.2,2, 44,0,0,0,0.84,0,-0.7,-0.4,-0.4,-0.4,0},
  _rock = {"Showtime!",
    0,0,0,0,0.90,-0.25,0.5,-0.3,0.3,0.2,0, 12,0,0,0,0.72,-0.55,-1.5,-0.8,-0.8,-0.8,3,
    20,0,2,4.5,1.22,0.65,4.2,1.0,1.0,1.0,1, 34,0,-2,2.5,0.84,-0.45,1.5,0.9,-0.4,0.9,1,
    48,0,0,0,1.0,0,0.5,0.2,0.2,0.3,1},
  _cozy = {"Happy purrs!",
    0,0,0,0,0.92,-0.10,0.3,-0.4,0.7,0.5,1, 14,0,0,0.8,1.04,0.12,1.0,0.8,-0.3,0.8,6,
    28,0,0,0,0.90,-0.10,0.4,-0.3,0.8,0.6,1, 44,0,0,0,0.96,0,0.2,0.2,0.2,0.4,1},
  _hurry = {"Zooming!",
    0,0,0,0,0.82,0.45,0.8,-0.6,0.7,0.8,3, 14,1,0,2.5,1.08,0.70,2.0,0.8,-0.6,1.0,2,
    30,2,0,2.5,1.04,-0.65,1.5,-0.6,0.8,0.8,3, 42,1,0,0,0.95,0,0.6,0.2,0.2,0.4,0},
}

local REST_ACTS = {sleep = true, hang = true, snooze = true, perch = true, sulk = true, sad = true}
local URGENT_ACTS = {panic = true, alert = true, hurry = true}
local CUE_KEYS = {"open", "sad", "worried", "panic", "hurry", "cheer", "quiet", "night", "rain"}

local function clamp(v, lo, hi) return v < lo and lo or v > hi and hi or v end
local function parse_face(v) return type(v) == "number" and v or FACE_MAP[v or ""] or 0 end

local r = {}
local kbuf = {{},{},{},{},{},{}}

local function begin_blend(dur)
  if (r.frame or 0) <= 0 or dur <= 0 then r.blend_age, r.blend_dur = 0, 0; return end
  r.b_lift, r.b_squash, r.b_lean, r.b_head = r.lift, r.squash, r.lean, r.head
  r.b_arm_l, r.b_arm_r, r.b_extra = r.arm_l, r.arm_r, r.extra
  r.blend_age, r.blend_dur = 0, dur
end

local function load_clip_def(key, bx, tx, d1_ov, face_ov, cap_ov, choreo, blend_t)
  local def = CLIPS[key] or CLIPS.none
  local dl = r.default_lift
  tx = clamp(tx, 22, 74)
  local d1 = d1_ov or (tx < 48 and clamp(tx + 16, 24, 72) or clamp(tx - 16, 24, 72))
  local n = (#def - 1) // 11
  for i = 1, n do
    local o, k = 1 + (i - 1) * 11, kbuf[i]
    local xm, dx = def[o + 2], def[o + 3]
    local x = xm == 0 and (bx + dx) or xm == 1 and clamp(tx + dx, 20, 74) or xm == 2 and (d1 + dx) or dx
    k[1], k[2], k[3] = def[o + 1], x, def[o + 4] < 0 and 0 or (dl + def[o + 4])
    k[4], k[5], k[6], k[7], k[8], k[9] = def[o + 5], def[o + 6], def[o + 7], def[o + 8], def[o + 9], def[o + 10]
    k[10] = face_ov or def[o + 11]
  end
  begin_blend(blend_t)
  r.kf_n, r.active_choreo, r.clip_age = n, choreo, 0
  r.clip_dur = math.max(10, kbuf[n][1])
  r.caption = (cap_ov and cap_ov ~= "") and cap_ov or def[1]
end

local function load_preset(mood, cap_ov)
  local bx = clamp(r.x, 24, 70)
  local g = MOOD_GROUP[mood or ""]
  if g == "sleep" then load_clip_def("_sleep", bx, bx, nil, nil, cap_ov, "none", 8)
  elseif g == "calm" then load_clip_def("bask_calm", bx, bx, nil, nil, cap_ov, "bask_calm", 8)
  elseif g == "sad" then load_clip_def("droop_sigh", bx, bx, nil, nil, cap_ov, "droop_sigh", 8)
  elseif g == "worried" then load_clip_def("pace_worry", bx, bx, nil, nil, cap_ov, "pace_worry", 6)
  elseif g == "proud" then load_clip_def("show_off", bx, bx, nil, nil, cap_ov, "show_off", 6)
  elseif g == "rain" then load_clip_def("_rain", bx, bx, nil, nil, cap_ov, "none", 6)
  elseif g == "float" then
    local ch = mood == "twirl" and "loop_twirl" or "hover_swoop"
    load_clip_def(ch, bx, bx < 50 and 64 or 32, nil, nil, cap_ov, ch, 6)
  elseif g == "sneak" then
    load_clip_def("peek_shy", bx, bx < 50 and (bx + 12) or (bx - 12), nil, nil, cap_ov, "peek_shy", 6)
  elseif g == "rock" then load_clip_def("_rock", bx, bx, nil, nil, cap_ov, "none", 6)
  elseif g == "cozy" then load_clip_def("_cozy", bx, bx, nil, nil, cap_ov, "none", 6)
  elseif g == "cheer" then load_clip_def("hop_cheer", bx, bx, nil, nil, cap_ov, "hop_cheer", 6)
  elseif g == "hurry" then
    local d1 = bx < 48 and 68 or 26
    load_clip_def("_hurry", bx, d1, d1 > 48 and 28 or 66, nil, cap_ov, "none", 6)
  elseif g == "panic" then load_clip_def("dash_panic", bx, bx < 48 and 68 or 32, nil, nil, cap_ov, "dash_panic", 4)
  elseif g == "alert" then load_clip_def("startle_jump", bx, bx, nil, nil, cap_ov, "startle_jump", 4)
  else
    local p = r.preset_idx % 5
    r.preset_idx = r.preset_idx + 1
    if p == 0 then load_clip_def("hover_swoop", bx, bx < 50 and 64 or 32, nil, nil, cap_ov or "Exploring desk...", "hover_swoop", 6)
    elseif p == 1 then load_clip_def("hop_cheer", bx, bx, nil, nil, cap_ov or "Hop! Hop!", "hop_cheer", 6)
    elseif p == 2 then load_clip_def("peek_shy", bx, clamp(bx + 8, 24, 70), nil, nil, cap_ov or "Supervising you", "peek_shy", 6)
    elseif p == 3 then load_clip_def("show_off", bx, bx, nil, nil, cap_ov or "Stretch break!", "show_off", 6)
    else load_clip_def("none", bx, bx > 50 and 34 or 62, nil, nil, cap_ov or "Ready for anything", "none", 6) end
  end
end

local function reset(def_lift)
  local dl = clamp(tonumber(def_lift) or 0, 0, 12)
  r = {
    x = 50, vx = 0, lift = dl, vy = 0, prev_lift = dl, squash = 1, lean = 0, head = 0,
    arm_l = 0, arm_r = 0, extra = 0, stride = 0, facing = 1,
    flap_phase = 0, flap = 0, bank = 0, twirl = 0, default_lift = dl,
    b_lift = dl, b_squash = 1, b_lean = 0, b_head = 0, b_arm_l = 0, b_arm_r = 0, b_extra = 0,
    blend_age = 0, blend_dur = 0, face = 0, active_choreo = "none",
    frame = 0, clip_age = 0, clip_dur = 42, kf_n = 0, ai_active = false, calm = false,
    mood = "idle", cur_act = "idle", acts = {}, act_idx = 1, cue_acts = {},
    caption = "", pin_text = nil, preset_idx = 0,
  }
  load_preset("idle", nil)
end

local function set_mood(m, txt)
  m = m or "idle"
  r.ai_active = false
  if m == "calm" then
    r.calm, r.mood, r.cur_act = true, "calm", "calm"
    r.pin_text = (txt and txt ~= "") and txt or "Standby..."
  elseif m == "lively" or m == "idle" then
    r.calm, r.mood = false, "idle"
    if #r.acts > 0 then
      r.cur_act = r.acts[(r.act_idx - 1) % #r.acts + 1]
      r.act_idx = r.act_idx + 1
    else
      r.cur_act = "idle"
    end
    r.pin_text = (txt and txt ~= "") and txt or nil
  else
    r.calm, r.mood, r.cur_act = false, m, m
    r.pin_text = (txt and txt ~= "") and txt or nil
  end
  load_preset(r.cur_act, r.pin_text)
end

local function set_acts(tbl)
  if type(tbl) ~= "table" then return end
  r.acts, r.act_idx, r.cue_acts = {}, 1, {}
  local all, all_seen = {}, {}
  local function read_arr(src, fill_idle)
    local out, seen = {}, {}
    for _, s in ipairs(src) do
      if type(s) == "string" and s ~= "" then
        if fill_idle and #r.acts < 8 then r.acts[#r.acts + 1] = s end
        if not seen[s] then seen[s] = true; out[#out + 1] = s end
        if not all_seen[s] then all_seen[s] = true; all[#all + 1] = s end
      end
    end
    return table.concat(out, "|")
  end
  if #tbl > 0 then
    r.cue_acts.open = read_arr(tbl, true)
  else
    if type(tbl.idle) == "table" then read_arr(tbl.idle, true) end
    for _, k in ipairs(CUE_KEYS) do
      if type(tbl[k]) == "table" then
        r.cue_acts[k] = read_arr(tbl[k], k == "open" and #r.acts == 0)
      end
    end
    if not r.cue_acts.open or r.cue_acts.open == "" then
      r.cue_acts.open = table.concat(all, "|")
    end
  end
  if r.mood == "idle" and not r.calm and #r.acts > 0 then
    r.cur_act, r.act_idx = r.acts[1], 2
    load_preset(r.cur_act, r.pin_text)
  end
end

local function get_cue_acts(cue)
  local ca = r.cue_acts or {}
  local v = cue and ca[cue]
  return (v and v ~= "") and v or ca.open or ""
end

local function play_clip(clip)
  if type(clip) ~= "table" or type(clip.kf) ~= "table" or #clip.kf < 2 then return false end
  local n, prev_t = 0, 0
  for i = 1, math.min(6, #clip.kf) do
    local src = clip.kf[i]
    if type(src) == "table" then
      local t = math.floor(tonumber(src.t) or ((i - 1) * 18))
      if n == 0 then t = 0 elseif t <= prev_t then t = prev_t + 10 end
      prev_t = clamp(t, 0, 120)
      n = n + 1
      local k = kbuf[n]
      k[1], k[2] = prev_t, clamp(tonumber(src.x) or r.x, 18, 80)
      k[3], k[4] = clamp(tonumber(src.lift) or 0, 0, 14), clamp(tonumber(src.squash) or 1, 0.6, 1.3)
      k[5], k[6] = clamp(tonumber(src.lean) or 0, -1, 1), clamp(tonumber(src.head) or 0, -2, 6)
      k[7], k[8] = clamp(tonumber(src.arm_l) or 0, -1, 1), clamp(tonumber(src.arm_r) or 0, -1, 1)
      k[9], k[10] = clamp(tonumber(src.extra) or 0, -1, 1), parse_face(src.face)
    end
  end
  if n < 2 then return false end
  begin_blend(6)
  r.kf_n, r.active_choreo, r.clip_age = n, "none", 0
  r.clip_dur = math.max(12, kbuf[n][1])
  r.ai_active, r.calm = true, false
  if type(clip.caption) == "string" and clip.caption ~= "" then
    r.caption = clip.caption:sub(1, 39)
    r.pin_text = r.caption
  end
  return true
end

local function play_choreo(name, target_x, cap, face_ov)
  local ch = CHOREO_ALIAS[name or ""]
  if not ch then return false end
  local bt = (ch == "dash_panic" or ch == "startle_jump") and 4 or 6
  load_clip_def(ch, clamp(r.x, 18, 80), tonumber(target_x) or r.x, nil,
    face_ov ~= nil and parse_face(face_ov) or nil,
    type(cap) == "string" and cap:sub(1, 39) or nil, ch, bt)
  r.ai_active, r.calm = true, (ch == "bask_calm")
  if r.caption ~= "" then r.pin_text = r.caption end
  return true
end

local function step(P, opts)
  r.frame = r.frame + 1
  r.clip_age = r.clip_age + 1
  if r.clip_age > r.clip_dur then
    if r.ai_active then r.ai_active = false end
    if r.calm then
      r.cur_act = "calm"
    elseif r.mood == "idle" and #r.acts > 0 then
      r.cur_act = r.acts[(r.act_idx - 1) % #r.acts + 1]
      r.act_idx = r.act_idx + 1
    else
      r.cur_act = r.mood
    end
    load_preset(r.cur_act, r.pin_text)
  end

  if r.kf_n >= 1 then
    local a, b = kbuf[1], kbuf[r.kf_n]
    for i = 1, r.kf_n - 1 do
      if r.clip_age >= kbuf[i][1] and r.clip_age <= kbuf[i + 1][1] then
        a, b = kbuf[i], kbuf[i + 1]
        break
      end
    end
    local span = b[1] - a[1]
    local u = span > 0.5 and clamp((r.clip_age - a[1]) / span, 0, 1) or 1
    local e = u * u * (3 - 2 * u)

    local focus_x = opts and tonumber(opts.focus_x)
    local avoid_x = opts and tonumber(opts.avoid_x)
    local look_x = opts and tonumber(opts.look_x)
    local ambient = opts and opts.ambient == true

    local clip_x = a[2] + (b[2] - a[2]) * e
    local tx = clip_x
    if focus_x and not r.ai_active then
      tx = clamp(focus_x + (clip_x - kbuf[1][2]) * ((r.calm or ambient) and 0.28 or 0.78), 18, 76)
    elseif ambient and not r.ai_active then
      tx = clamp(kbuf[1][2] + (clip_x - kbuf[1][2]) * 0.75, 18, 76)
    end
    if avoid_x then
      local lo, hi = avoid_x - 24, avoid_x + 24
      if tx > lo and tx < hi then
        if hi <= 78 and (lo < 18 or (78 - hi) >= (lo - 18)) then tx = hi
        elseif lo >= 18 then tx = lo end
      end
    end
    local px = r.x
    r.x = r.x + (clamp(tx, 18, 80) - r.x) * (r.ai_active and 0.30 or 0.22)
    if avoid_x then
      local lo, hi = avoid_x - 22, avoid_x + 22
      if r.x > lo and r.x < hi then
        if tx >= avoid_x and hi <= 78 then r.x = hi elseif lo >= 18 then r.x = lo end
      end
    end
    r.vx = r.x - px
    r.stride = r.stride + abs(r.vx) * 0.65
    if abs(r.vx) > 0.16 then
      r.facing = r.facing + ((r.vx > 0 and 1 or -1) - r.facing) * 0.32
    elseif look_x and abs(look_x - r.x) > 3 then
      r.facing = r.facing + ((look_x > r.x and 1 or -1) - r.facing) * 0.28
    elseif avoid_x and abs(avoid_x - r.x) > 4 then
      r.facing = r.facing + ((avoid_x > r.x and 1 or -1) - r.facing) * 0.25
    elseif focus_x and abs(focus_x - r.x) > 5 then
      r.facing = r.facing + ((focus_x > r.x and 1 or -1) - r.facing) * 0.25
    end

    local dl = r.default_lift
    local ev_lift = a[3] + (b[3] - a[3]) * e
    if ambient and not r.ai_active and ev_lift > dl then ev_lift = dl + (ev_lift - dl) * 0.75 end
    local ev_sq, ev_lean = a[4] + (b[4] - a[4]) * e, a[5] + (b[5] - a[5]) * e
    local ev_head, ev_al = a[6] + (b[6] - a[6]) * e, a[7] + (b[7] - a[7]) * e
    local ev_ar, ev_ex = a[8] + (b[8] - a[8]) * e, a[9] + (b[9] - a[9]) * e
    if r.blend_age < r.blend_dur then
      r.blend_age = r.blend_age + 1
      local bw = r.blend_age / r.blend_dur
      local be = bw * bw * (3 - 2 * bw)
      ev_lift, ev_sq = r.b_lift + (ev_lift - r.b_lift) * be, r.b_squash + (ev_sq - r.b_squash) * be
      ev_lean, ev_head = r.b_lean + (ev_lean - r.b_lean) * be, r.b_head + (ev_head - r.b_head) * be
      ev_al, ev_ar = r.b_arm_l + (ev_al - r.b_arm_l) * be, r.b_arm_r + (ev_ar - r.b_arm_r) * be
      ev_ex = r.b_extra + (ev_ex - r.b_extra) * be
    end
    r.lift = clamp(ev_lift, 0, 14)
    r.vy = r.lift - r.prev_lift
    r.prev_lift = r.lift
    r.squash, r.lean, r.head = clamp(ev_sq, 0.6, 1.3), clamp(ev_lean, -1, 1), clamp(ev_head, -2, 6)
    r.arm_l, r.arm_r, r.extra = clamp(ev_al, -1, 1), clamp(ev_ar, -1, 1), clamp(ev_ex, -1, 1)
    r.face = u < 0.85 and a[10] or b[10]
    if r.face == 0 and (r.frame % 42) >= 40 then r.face = 7 end

    local resting = r.calm or r.face == 4 or r.face == 8 or REST_ACTS[r.cur_act]
    local urgent = r.face == 2 or URGENT_ACTS[r.cur_act]
    local spd = abs(r.vx)
    r.flap_phase = (r.flap_phase + (resting and 0.08 or urgent and 0.78 or spd > 0.75 and 0.18 or 0.44)) % TWO_PI
    local asym = r.flap_phase < 2.2 and (1 - (r.flap_phase / 2.2) * 2) or (-1 + ((r.flap_phase - 2.2) / (TWO_PI - 2.2)) * 2)
    r.flap = r.flap + ((resting and 0 or asym * (spd > 0.75 and 0.35 or 1)) - r.flap) * 0.45
    local twirling = (r.active_choreo == "loop_twirl" or r.cur_act == "twirl") and r.clip_age >= 6 and r.clip_age <= 38
    r.twirl = twirling and clamp((r.clip_age - 6) / 32, 0, 1) or 0
    local spin = twirling and sin(r.twirl * TWO_PI * 2) * 0.55 or 0
    r.bank = r.bank + (clamp(r.vx * 0.32 + r.lean * 0.35 + spin, -0.75, 0.75) - r.bank) * 0.40
  end

  P = P or {}
  P.x, P.vx, P.lift, P.vy, P.squash, P.lean, P.head = r.x, r.vx, r.lift, r.vy, r.squash, r.lean, r.head
  P.arm_l, P.arm_r, P.extra, P.stride, P.facing = r.arm_l, r.arm_r, r.extra, r.stride, r.facing
  P.flap, P.bank, P.twirl = r.flap, r.bank, r.twirl
  P.face, P.frame, P.age, P.dur = r.face, r.frame, r.clip_age, r.clip_dur > 0 and r.clip_dur or 48
  P.ai, P.mood, P.choreo = r.ai_active, r.cur_act ~= "" and r.cur_act or r.mood, r.active_choreo
  return P
end

reset(0)

return {
  reset = reset,
  set_mood = set_mood,
  set_acts = set_acts,
  get_cue_acts = get_cue_acts,
  play_clip = play_clip,
  play_choreo = play_choreo,
  step = step,
  clip_left = function() return math.max(0, (r.clip_dur or 0) - (r.clip_age or 0)) end,
  caption = function(fb) return r.pin_text or fb or r.caption end,
  draw_prop = function() end,
}
