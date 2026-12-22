-- Browser preview shim for Desk Hub Lua cards & avatars (injected into index.html by prepare_web.py).
-- Mirrors firmware hub.draw, hub.rig, hub.time, hub.text, hub.module, hub.http, hub.config, hub.device.

local CLK = {year = 2026, month = 1, day = 1, hour = 0, minute = 0, second = 0, time = "00:00:00", date = "2026-01-01"}
local CFG = {
  city = "Munich", lat = "48.137", lon = "11.575", tz = "CET",
  stop_id = "de:09162:8", stop_name = "DONNERSBERGERBR.", team_id = "87",
  focus_min = 25, break_min = 5, hydrate_min = 45, auto_rotate = 30,
  cards = "desk,transit,bundesliga,pomodoro,hydration",
  standby_app = "standby", standby_idle_min = 0, standby_update_sec = 60,
  standby_wifi_off = true, standby_avatar = true, standby_clock = true, standby_battery = true,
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
    local is_eu = tz == "CET" or tz == "GMT" or tz == "UK" or tz == "EET"
    local is_us = tz == "EST" or tz == "CST" or tz == "MST" or tz == "PST"
    if is_eu then
      local dow_mar = ((_days(y, 3, 31) + 4) % 7 + 7) % 7
      local dow_oct = ((_days(y, 10, 31) + 4) % 7 + 7) % 7
      local start_min = (_days(y, 3, 31 - dow_mar) * 24 + 1) * 60
      local end_min = (_days(y, 10, 31 - dow_oct) * 24 + 1) * 60
      local dst = utc_min >= start_min and utc_min < end_min
      local std_off = tz == "CET" and 1 or (tz == "EET" and 2 or 0)
      local std_lbl = tz == "CET" and "CET" or (tz == "EET" and "EET" or "GMT")
      local dst_lbl = tz == "CET" and "CEST" or (tz == "EET" and "EEST" or "BST")
      off = std_off + (dst and 1 or 0)
      label = dst and dst_lbl or std_lbl
    elseif is_us then
      local std_off = tz == "EST" and -5 or (tz == "CST" and -6 or (tz == "MST" and -7 or -8))
      local dst_lbl = tz == "EST" and "EDT" or (tz == "CST" and "CDT" or (tz == "MST" and "MDT" or "PDT"))
      local dow_mar1 = ((_days(y, 3, 1) + 4) % 7 + 7) % 7
      local second_sun_mar = 1 + (7 - dow_mar1) % 7 + 7
      local dow_nov1 = ((_days(y, 11, 1) + 4) % 7 + 7) % 7
      local first_sun_nov = 1 + (7 - dow_nov1) % 7
      local start_min = (_days(y, 3, second_sun_mar) * 24 + (2 - std_off)) * 60
      local end_min = (_days(y, 11, first_sun_nov) * 24 + (1 - std_off)) * 60
      local dst = utc_min >= start_min and utc_min < end_min
      off = std_off + (dst and 1 or 0)
      label = dst and dst_lbl or tz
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
  rig = nil,
  time = _TM,
  text = _TX,
  http = _HTTP,
  memory = {read = function(n) return "# " .. tostring(n) end, read_life = function() return nil end, write_life = function() return true end},
  buttons = function() return {left = false, right = false} end,
  log = function() end,
  standby = function() end,
  clock = function() return CLK end,
  config = function()
    local c = {}
    for k, v in pairs(CFG) do c[k] = v end
    return c
  end,
  device = function()
    return {
      wifi_enabled = true, ap_mode = false, setup_hint = "Browser preview", preview = true,
      battery_available = true, battery_mv = 3960, battery_pct = 78,
    }
  end,
  module = {
    load = function(name, optional)
      local s = CARDS[name]
      if not s then
        if optional then return nil end
        error("missing card module: " .. tostring(name))
      end
      local ch, e = load(s, name, "t")
      if not ch then error(e) end
      return ch()
    end,
    list = function()
      local out = {}
      for k in pairs(CARDS) do
        if k ~= "ai" and k ~= "dashboard" and k ~= "rig" then out[#out + 1] = k end
      end
      table.sort(out)
      return out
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
function SET_RIG(s)
  local ch, e = load(s, "rig", "t")
  if not ch then error(e) end
  hub.rig = ch()
end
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
  CFG.cards = cards or "desk,transit,bundesliga,pomodoro,hydration"
  CFG.auto_rotate = auto_rot ~= nil and auto_rot or 30
end
function SET_STANDBY_CFG(app_id, idle_min, upd_sec, wifi_off, show_av, show_clk, show_bat)
  CFG.standby_app = app_id or "standby"
  CFG.standby_idle_min = idle_min or 0
  CFG.standby_update_sec = upd_sec ~= nil and upd_sec or 60
  CFG.standby_wifi_off = wifi_off ~= 0
  CFG.standby_avatar = show_av ~= 0
  CFG.standby_clock = show_clk ~= 0
  CFG.standby_battery = show_bat ~= 0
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
  if type(a) == "table" and not a.render and type(a.draw) == "function" then
    local wok, wrapped = pcall(function() return hub.module.load("dashboard").app({card = a}) end)
    if not wok then ERR = tostring(wrapped); return end
    a = wrapped
  end
  APP = a
end
function SET_MOOD(m)
  if APP and APP.set_mood then pcall(APP.set_mood, m)
  elseif APP and APP.render and (m == "select" or m == "left" or m == "right") then pcall(APP.render, m) end
end
function TICK()
  RES = nil
  if not APP then return end
  local ok, v = pcall(APP.render, "tick")
  if ok then RES = v else ERR = tostring(v) end
end
