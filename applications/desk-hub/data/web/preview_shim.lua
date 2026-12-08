-- Browser preview shim for Desk Hub Lua cards & avatars (injected into index.html by prepare_web.py).
-- Mirrors firmware hub.draw, hub.rig, hub.time, hub.text, hub.module, hub.http, hub.config, hub.device.

local CLK = {year = 2026, month = 1, day = 1, hour = 0, minute = 0, second = 0, time = "00:00:00", date = "2026-01-01"}
local CFG = {
  city = "Munich", lat = "48.137", lon = "11.575", tz = "CET",
  stop_id = "de:09162:8", stop_name = "DONNERSBERGERBR.", team_id = "87",
  focus_min = 25, break_min = 5, hydrate_min = 45, auto_rotate = 20,
  cards = "clock,weather,transit,matchday,pomodoro,hydration",
}
local SRC, NAMES, ACT = {}, {}, nil
local CARDS = {}
local FEEDS = {}
local HTTP_Q, HTTP_SEQ = {}, 0

-- ---------- 1-bit pixel grid (hub.draw) ----------
local _G, _C, _R = {}, 100, 39
local function _rd(n) return math.floor(n + 0.5) end
local function _ink(k) return (k == 0 or k == "0") and "0" or "1" end
local function _sp(y, a, b, k)
  y = _rd(y)
  if y < 1 or y > _R then return end
  a, b = _rd(a), _rd(b or a)
  if a > b then a, b = b, a end
  a, b = math.max(1, a), math.min(_C, b)
  if a <= b then
    local r = _G[y]
    _G[y] = r:sub(1, a - 1) .. string.rep(_ink(k), b - a + 1) .. r:sub(b + 1)
  end
end
local function _ov(cx, cy, rx, ry, k)
  if rx <= 0 or ry <= 0 then _sp(cy, cx, cx, k); return end
  for y = math.ceil(cy - ry), math.floor(cy + ry) do
    local dy = (y - cy) / ry
    local dx = rx * math.sqrt(math.max(0, 1 - dy * dy))
    _sp(y, cx - dx, cx + dx, k)
  end
end
local _DR = {
  direct = false,
  begin = function(c, r)
    _C, _R = c or 100, r or 39
    local z = string.rep("0", _C)
    _G = {}
    for i = 1, _R do _G[i] = z end
  end,
  load = function(g)
    _R = #g; _C = #(g[1] or ""); _G = {}
    for i = 1, _R do _G[i] = g[i] end
  end,
  store = function(g) for i = 1, _R do g[i] = _G[i] end end,
  span = _sp,
  rect = function(a, b, c, d, k)
    a, b, c, d = _rd(a), _rd(b), _rd(c), _rd(d)
    if b > d then b, d = d, b end
    for y = b, d do _sp(y, a, c, k) end
  end,
  oval = _ov,
  line = function(x1, y1, x2, y2, r, k)
    local n = math.max(1, math.ceil(math.max(math.abs(x2 - x1), math.abs(y2 - y1))))
    r = r or 0
    for i = 0, n do
      local u = i / n
      local px, py = x1 + (x2 - x1) * u, y1 + (y2 - y1) * u
      if r > 0.05 then _ov(px, py, r, r, k) else _sp(py, px, px, k) end
    end
  end,
  tri = function(x1, y1, x2, y2, x3, y3, k)
    local e = {{x1, y1, x2, y2}, {x2, y2, x3, y3}, {x3, y3, x1, y1}}
    for y = math.floor(math.min(y1, y2, y3)), math.ceil(math.max(y1, y2, y3)) do
      local xs = {}
      for i = 1, 3 do
        local a, b, c, d = e[i][1], e[i][2], e[i][3], e[i][4]
        if (b <= y and d > y) or (d <= y and b > y) then
          xs[#xs + 1] = a + (c - a) * (y - b) / (d - b)
        end
      end
      if #xs >= 2 then _sp(y, math.min(xs[1], xs[2]), math.max(xs[1], xs[2]), k) end
    end
  end,
  stamp = function(px, py, t, k)
    for r = 1, #t do
      local s = t[r]
      for c = 1, #s do
        local ch = s:sub(c, c)
        if ch == "1" or ch == "#" then _sp(py + r - 1, px + c - 1, px + c - 1, k) end
      end
    end
  end,
  bits = function(px, py, w, h, m, k)
    local tot = w * h
    for i = 0, tot - 1 do
      if ((m >> (tot - 1 - i)) & 1) == 1 then _sp(py + i // w, px + i % w, px + i % w, k) end
    end
  end,
  cells = function() return table.concat(_G) end,
}

-- ---------- Skeletal / keyframe rig shim (hub.rig) ----------
local _RS = {
  x = 50, vx = 0, lift = 0, vy = 0, squash = 1, lean = 0, head = 0,
  arm_l = 0, arm_r = 0, extra = 0, stride = 0, facing = 1,
  flap_phase = 0, flap = 0, bank = 0, twirl = 0, face = 0,
  frame = 0, age = 0, dur = 48, ai = false, mood = "idle", choreo = "none",
  base = "idle", acts = {}, ai_i = 1, cap = "Exploring desk...", pin = nil, dl = 0,
}
local _RG = {
  reset = function(dl)
    _RS.x, _RS.vx, _RS.dl, _RS.lift, _RS.vy = 50, 0, dl or 0, dl or 0, 0
    _RS.squash, _RS.lean, _RS.head, _RS.arm_l, _RS.arm_r, _RS.extra = 1, 0, 0, 0, 0, 0
    _RS.stride, _RS.facing, _RS.flap_phase, _RS.flap, _RS.bank, _RS.twirl = 0, 1, 0, 0, 0, 0
    _RS.face, _RS.frame, _RS.age, _RS.dur = 0, 0, 0, 48
    _RS.ai, _RS.mood, _RS.base, _RS.choreo, _RS.acts, _RS.ai_i, _RS.pin = false, "idle", "idle", "none", {}, 1, nil
  end,
  set_acts = function(t)
    local list = {}
    if type(t) == "table" then
      local src = (#t > 0) and t or t.idle or t.open or {}
      for i = 1, #src do
        if type(src[i]) == "string" then list[#list + 1] = src[i] end
      end
    end
    _RS.acts = list
    _RS.ai_i = 1
    _RS.age = 0
    if _RS.base == "idle" and #_RS.acts > 0 then _RS.mood = _RS.acts[1] end
  end,
  set_mood = function(m, t)
    _RS.base = (m == "lively" and "idle") or m or "idle"
    _RS.mood = (_RS.base == "idle" and #_RS.acts > 0) and _RS.acts[1] or _RS.base
    _RS.choreo = "none"
    _RS.age = 0
    _RS.pin = t
    _RS.cap = t or "Exploring desk..."
  end,
  play_clip = function() return true end,
  play_choreo = function(c, tx, cap)
    _RS.choreo = c or "none"
    if cap and cap ~= "" then _RS.pin = cap end
    return true
  end,
  step = function(P, ctx)
    local s = _RS
    s.frame = s.frame + 1
    s.age = s.age + 1
    local t = s.frame
    if s.base == "idle" and #s.acts > 0 and s.age >= s.dur then
      s.age = 0
      s.ai_i = s.ai_i % #s.acts + 1
      s.mood = s.acts[s.ai_i]
    end
    local m = s.mood
    local isSad = (m == "sad" or m == "behind" or m == "loss" or m == "sulk")
    local isWorried = (m == "worried" or m == "delay")
    local isPanic = (m == "panic")
    local tx = (ctx and ctx.focus_x) or (isSad and 46) or ((m == "calm" or m == "sleep") and 52)
      or (isWorried and (50 + math.sin(t * 0.1) * 12)) or (50 + math.sin(t * 0.07) * 16)
    local av = ctx and ctx.avoid_x
    if av and tx > av - 24 and tx < av + 24 then
      tx = (av + 24 <= 78 and (av - 24 < 18 or 78 - (av + 24) >= av - 24 - 18)) and (av + 24) or math.max(18, av - 24)
    end
    local px, pl = s.x, s.lift
    s.x = s.x + (math.max(18, math.min(80, tx)) - s.x) * 0.16
    s.vx = s.x - px
    s.stride = s.stride + math.abs(s.vx) * 0.65
    if av and s.x > av - 22 and s.x < av + 22 then
      s.x = (tx >= av and av + 22 <= 78) and (av + 22) or math.max(18, av - 22)
    end
    if math.abs(s.vx) > 0.15 then
      s.facing = s.vx > 0 and 1 or -1
    elseif ctx and ctx.look_x then
      s.facing = ctx.look_x >= s.x and 1 or -1
    elseif av then
      s.facing = av > s.x and 1 or -1
    end
    s.lift = s.dl + ((m == "cheer" or m == "alert" or isPanic)
      and math.abs(math.sin(t * (isPanic and 0.45 or 0.35))) * (isPanic and 6 or 5) or 0)
    s.vy = s.lift - pl
    s.squash = isSad and (0.92 + math.sin(t * 0.08) * 0.02)
      or (1 + math.sin(t * 0.25) * ((m == "alert" or isPanic) and 0.14 or 0.06))
    s.lean = isSad and -0.15 or math.sin(t * 0.18) * 0.3
    s.head = isSad and -2.2 or ((m == "alert" or isPanic) and 3.5) or (m == "sleep" and -1.2)
      or (isWorried and math.sin(t * 0.25) * 2.0) or math.sin(t * 0.16) * 1.2
    s.arm_l = isSad and -0.5 or (m == "cheer" and math.sin(t * 0.4))
      or ((m == "alert" or isPanic) and 0.95) or math.sin(t * 0.2) * 0.45
    s.arm_r = isSad and -0.5 or (m == "cheer" and math.cos(t * 0.4))
      or ((m == "alert" or isPanic) and 0.95) or -math.sin(t * 0.2) * 0.45
    s.extra = isSad and -0.35 or math.sin(t * 0.25) * 0.7
    s.face = isSad and 8 or (m == "sleep" and 4) or (m == "cheer" and 1)
      or ((m == "alert" or isPanic) and 2) or (m == "hurry" and 3)
      or ((m == "rain" or isWorried) and 5) or ((t % 42 >= 40) and 7 or 0)
    local two_pi = 6.2831853
    local resting = isSad or s.face == 4 or m == "calm" or m == "sleep" or m == "hang" or m == "snooze" or m == "perch"
    local urgent = isPanic or s.face == 2 or m == "alert" or m == "hurry"
    local spd = math.abs(s.vx)
    s.flap_phase = (s.flap_phase + (resting and 0.08 or urgent and 0.78 or spd > 0.75 and 0.18 or 0.44)) % two_pi
    local asym = s.flap_phase < 2.2 and (1 - (s.flap_phase / 2.2) * 2) or (-1 + ((s.flap_phase - 2.2) / (two_pi - 2.2)) * 2)
    local want_flap = resting and 0 or (asym * (spd > 0.75 and 0.35 or 1))
    s.flap = s.flap + (want_flap - s.flap) * 0.45
    local twirling = (m == "twirl" or s.choreo == "loop_twirl") and s.age >= 6 and s.age <= 38
    s.twirl = twirling and math.max(0, math.min(1, (s.age - 6) / 32)) or 0
    local spin_bank = twirling and math.sin(s.twirl * two_pi * 2) * 0.55 or 0
    local want_bank = math.max(-0.75, math.min(0.75, s.vx * 0.32 + s.lean * 0.35 + spin_bank))
    s.bank = s.bank + (want_bank - s.bank) * 0.40
    P = P or {}
    P.x, P.vx, P.lift, P.vy, P.squash, P.lean, P.head = s.x, s.vx, s.lift, s.vy, s.squash, s.lean, s.head
    P.arm_l, P.arm_r, P.extra, P.stride, P.facing = s.arm_l, s.arm_r, s.extra, s.stride, s.facing
    P.flap, P.bank, P.twirl = s.flap, s.bank, s.twirl
    P.face, P.frame, P.age, P.dur, P.ai, P.mood, P.choreo = s.face, s.frame, s.age, s.dur, s.ai, s.mood, s.choreo
    return P
  end,
  caption = function(fb) return _RS.pin or fb or _RS.cap end,
  draw_prop = function() end,
}

-- ---------- Time & text helpers (hub.time / hub.text) ----------
local MDAYS = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}
local function _leap(y) return (y % 4 == 0) and ((y % 100 ~= 0) or (y % 400 == 0)) end
local function _mdays(y, m) return (m == 2 and _leap(y)) and 29 or (MDAYS[m] or 30) end
local function _days(y, m, d)
  if m <= 2 then y, m = y - 1, m + 12 end
  return 365 * y + y // 4 - y // 100 + y // 400 + (153 * m - 457) // 5 + d - 719469
end
local function _parse_iso_parts(s)
  if type(s) ~= "string" then return nil end
  local y, m, d, h, mi, sec = s:match("^(%d%d%d%d)%-(%d%d)%-(%d%d)T(%d%d):(%d%d):?(%d*)")
  if not y then return nil end
  return tonumber(y), tonumber(m), tonumber(d), tonumber(h), tonumber(mi), tonumber(sec) or 0
end
local _TM = {
  days = _days,
  parse_iso = function(s)
    local y, m, d, h, mi = _parse_iso_parts(s)
    if not y then return nil end
    return _days(y, m, d) * 1440 + h * 60 + mi
  end,
  now_min = function() return _days(CLK.year, CLK.month, CLK.day) * 1440 + CLK.hour * 60 + CLK.minute end,
  now_sec = function() return (_days(CLK.year, CLK.month, CLK.day) * 1440 + CLK.hour * 60 + CLK.minute) * 60 + CLK.second end,
  local_time = function(tz, iso)
    tz = tz or "CET"
    local y, m, d, h, mi, sec
    if iso ~= nil then
      y, m, d, h, mi, sec = _parse_iso_parts(iso)
      if not y then return nil end
    else
      y, m, d, h, mi, sec = CLK.year, CLK.month, CLK.day, CLK.hour, CLK.minute, CLK.second
    end
    local utc_min = _days(y, m, d) * 1440 + h * 60 + mi
    local off, label = 0, "UTC"
    if tz == "CET" then
      local cest = (m > 3 and m < 10)
      if m == 3 or m == 10 then
        local dow31 = ((_days(y, m, 31) + 4) % 7 + 7) % 7
        local last_sun = 31 - dow31
        cest = (m == 3) and (d > last_sun or (d == last_sun and h >= 1))
          or (d < last_sun or (d == last_sun and h < 1))
      end
      off = cest and 2 or 1
      label = cest and "CEST" or "CET"
    elseif tz ~= "UTC" then
      local v = tonumber(tz)
      if v and v >= -12 and v <= 14 then off = math.floor(v) end
      label = off == 0 and "UTC" or string.format("UTC%+d", off)
    end
    h = h + off
    if h >= 24 then
      h = h - 24; d = d + 1
      if d > _mdays(y, m) then d = 1; m = m + 1; if m > 12 then m = 1; y = y + 1 end end
    elseif h < 0 then
      h = h + 24; d = d - 1
      if d < 1 then m = m - 1; if m < 1 then m = 12; y = y - 1 end; d = _mdays(y, m) end
    end
    return {
      year = y, month = m, day = d, hour = h, minute = mi, second = sec,
      utc_min = utc_min, label = label,
      hhmm = string.format("%02d:%02d", h, mi),
      date = string.format("%04d-%02d-%02d %s", y, m, d, label),
      short = string.format("%02d-%02d %02d:%02d %s", m, d, h, mi, label),
    }
  end,
}

local UML = {
  ["\195\164"] = "ae", ["\195\182"] = "oe", ["\195\188"] = "ue",
  ["\195\132"] = "Ae", ["\195\150"] = "Oe", ["\195\156"] = "Ue", ["\195\159"] = "ss",
}
local _TX = {
  ascii = function(s)
    if s == nil then return "" end
    return (tostring(s):gsub("\195[\128-\191]", function(ch) return UML[ch] or ch end))
  end,
}

-- ---------- Lightweight pure-Lua JSON decoder (hub.http.json_decode) ----------
local function _json_decode(s)
  if type(s) ~= "string" then return nil end
  local pos, len = 1, #s
  local function ws()
    local _, e = s:find("^[ \t\r\n]*", pos)
    if e then pos = e + 1 end
  end
  local parse_val
  local function parse_str()
    pos = pos + 1
    local out = {}
    while pos <= len do
      local c = s:sub(pos, pos)
      if c == '"' then pos = pos + 1; return table.concat(out) end
      if c == "\\" then
        pos = pos + 1
        local e = s:sub(pos, pos)
        if e == "n" then out[#out + 1] = "\n"
        elseif e == "r" then out[#out + 1] = "\r"
        elseif e == "t" then out[#out + 1] = "\t"
        elseif e == "u" then
          local hex = tonumber(s:sub(pos + 1, pos + 4), 16) or 32
          pos = pos + 4
          if hex < 128 then out[#out + 1] = string.char(hex)
          elseif hex < 2048 then out[#out + 1] = string.char(192 + (hex // 64), 128 + (hex % 64))
          else out[#out + 1] = "?" end
        else out[#out + 1] = e end
        pos = pos + 1
      else
        local nxt = s:find('["\\]', pos) or (len + 1)
        out[#out + 1] = s:sub(pos, nxt - 1)
        pos = nxt
      end
    end
    return table.concat(out)
  end
  parse_val = function()
    ws()
    local c = s:sub(pos, pos)
    if c == '"' then return parse_str()
    elseif c == "{" then
      pos = pos + 1; local obj = {}; ws()
      if s:sub(pos, pos) == "}" then pos = pos + 1; return obj end
      while pos <= len do
        ws(); if s:sub(pos, pos) ~= '"' then break end
        local k = parse_str(); ws()
        if s:sub(pos, pos) == ":" then pos = pos + 1 end
        obj[k] = parse_val(); ws()
        local sep = s:sub(pos, pos)
        if sep == "," then pos = pos + 1 elseif sep == "}" then pos = pos + 1; break else break end
      end
      return obj
    elseif c == "[" then
      pos = pos + 1; local arr = {}; ws()
      if s:sub(pos, pos) == "]" then pos = pos + 1; return arr end
      while pos <= len do
        local v = parse_val()
        if v ~= nil then arr[#arr + 1] = v else arr[#arr + 1] = false end
        ws()
        local sep = s:sub(pos, pos)
        if sep == "," then pos = pos + 1 elseif sep == "]" then pos = pos + 1; break else break end
      end
      return arr
    elseif s:sub(pos, pos + 3) == "true" then pos = pos + 4; return true
    elseif s:sub(pos, pos + 4) == "false" then pos = pos + 5; return false
    elseif s:sub(pos, pos + 3) == "null" then pos = pos + 4; return nil
    else
      local num = s:match("^%-?%d+%.?%d*[eE]?[%+%-]?%d*", pos)
      if num and #num > 0 then pos = pos + #num; return tonumber(num) end
      pos = pos + 1; return nil
    end
  end
  local ok, res = pcall(parse_val)
  return ok and res or nil
end

local _HTTP = {
  get = function(url)
    for k, body in pairs(FEEDS) do
      if url:find(k, 1, true) then
        HTTP_SEQ = HTTP_SEQ + 1
        HTTP_Q[HTTP_SEQ] = {status = 200, body = body}
        return HTTP_SEQ
      end
    end
    return nil
  end,
  poll = function(id)
    local r = HTTP_Q[id]
    HTTP_Q[id] = nil
    return r
  end,
  json_decode = _json_decode,
}

-- ---------- hub table & preview host entrypoints ----------
hub = {
  width = 400,
  height = 272,
  draw = _DR,
  rig = _RG,
  time = _TM,
  text = _TX,
  http = _HTTP,
  ai = {enabled = function() return false end, poll = function() return nil end, request = function() return false end, event = function() end},
  buttons = function() return {left = false, right = false} end,
  clock = function() return CLK end,
  config = function()
    local c = {}
    for k, v in pairs(CFG) do c[k] = v end
    return c
  end,
  device = function()
    return {wifi_enabled = true, ap_mode = false, setup_hint = "Browser preview", preview = true}
  end,
  module = {
    load = function(name)
      local s = CARDS[name]
      if not s then error("missing card module: " .. tostring(name)) end
      local ch, e = load(s, name, "t")
      if not ch then error(e) end
      return ch()
    end,
  },
  avatar = {
    list = function()
      local o = {}
      for i, n in ipairs(NAMES) do o[i] = n end
      return o
    end,
    current = function() return ACT end,
    set_active = function(n) ACT = n; return true end,
    calm = function(v) if v ~= nil then _CALM = v and true or false end; return _CALM == true end,
    load = function(n)
      local id = n or ACT
      local s = SRC[id]
      if not s then error("missing avatar: " .. tostring(id)) end
      local ch, e = load(s, id, "t")
      if not ch then error(e) end
      return ch()
    end,
  },
}

APP, ERR, RES = nil, nil, nil
function REG(n, s) if not SRC[n] then NAMES[#NAMES + 1] = n end; SRC[n] = s end
function REG_CARD(n, s) CARDS[n] = s end
function SET_ACT(n) ACT = n end
function SET_CLK(y, mo, d, h, mi, s, ts, ds)
  CLK = {year = y, month = mo, day = d, hour = h, minute = mi, second = s, time = ts, date = ds}
end
function SET_CFG(focus, hydr, stop_name, stop_id, city, tz, team_id, cards, auto_rot)
  CFG.focus_min = focus or 25
  CFG.hydrate_min = hydr or 45
  CFG.stop_name = stop_name or "DONNERSBERGERBR."
  CFG.stop_id = stop_id or "de:09162:8"
  CFG.city = city or "Munich"
  CFG.tz = tz or "CET"
  CFG.team_id = tostring(team_id or 87)
  CFG.cards = cards or "clock,weather,transit,matchday,pomodoro,hydration"
  CFG.auto_rotate = auto_rot or 20
end
function CLEAR_FEEDS() FEEDS = {}; HTTP_Q = {} end
function SET_FEED(prefix, body) FEEDS[prefix] = body end
function BOOT(s)
  ERR, APP, RES = nil, nil, nil
  HTTP_Q = {}
  local ch, e = load(s, "app", "t")
  if not ch then ERR = tostring(e); return end
  local ok, a = pcall(ch)
  if not ok then ERR = tostring(a); return end
  APP = a
end
function SET_MOOD(m)
  if APP and APP.set_mood then pcall(APP.set_mood, m) end
end
function TICK()
  RES = nil
  if not APP then return end
  local ok, v = pcall(APP.render, "tick")
  if ok then RES = v else ERR = tostring(v) end
end
