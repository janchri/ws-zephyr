-- Name: Desk
-- Living Home card: Desk (local clock + Open-Meteo weather in one view).
local M = math
local sin, cos, pi, fl = M.sin, M.cos, M.pi, M.floor
local D, TM, tn = hub.draw, hub.time, tonumber
local CFG = (hub.config and hub.config()) or {}
local TZ = CFG.tz or "CET"
local CITY = (CFG.city or "Munich"):upper()
local URL = "https://api.open-meteo.com/v1/forecast?latitude=" .. (CFG.lat or "48.137")
  .. "&longitude=" .. (CFG.lon or "11.575")
  .. "&current=temperature_2m,weather_code,is_day&hourly=temperature_2m,weather_code&forecast_days=1&timezone=auto"

local LABELS = {SN = "SNOW", RN = "RAIN", STM = "STORM", SUN = "SUNNY", CLD = "CLOUDY", FOG = "FOGGY"}
local KINDS = {SN = "snow", RN = "rain", STM = "rain", SUN = "sun"}

local wx = nil
local POLL_NORMAL = 3000   -- 5 min at 10 ticks/s
local POLL_SAVER = 36000   -- 60 min in battery saver mode
local age = POLL_SAVER

local function poll_limit()
  local c = hub.config and hub.config()
  return (c and c.battery_mode == true) and POLL_SAVER or POLL_NORMAL
end

local function rd(n) return fl(n + 0.5) end
local function wx_tag(code)
  code = tn(code) or 0
  if (code >= 71 and code <= 77) or code == 85 or code == 86 then return "SN" end
  if code >= 95 then return "STM" end
  if (code >= 51 and code <= 67) or (code >= 80 and code <= 82) then return "RN" end
  if code == 45 or code == 48 then return "FOG" end
  if code <= 1 then return "SUN" end
  return "CLD"
end

local function draw_cloud(x, w)
  D.oval(x - w, 8, w, 2.6)
  D.oval(x + w, 8, w, 2.6)
  D.oval(x, 6, w + 1, 3.4)
end

local function draw_sun_moon(night, tk)
  if night then
    D.oval(91, 6, 4.5, 4.5)
    D.oval(93.2, 5, 3.8, 3.8, "0")
  else
    D.oval(91, 6, 3.8, 3.8)
    for i = 0, 7 do
      local a = i * pi / 4 + tk * 0.04
      D.span(6 + sin(a) * 5.6, 91 + cos(a) * 5.6)
    end
  end
end

local function draw_lamp(G, night, tk)
  D.span(G - 1, 90, 96)
  D.rect(94, G - 11, 94, G - 2)
  D.rect(88, G - 12, 92, G - 10)
  if night then
    for j = 1, 8, 2 do D.span(G - 10 + j + (tk % 2), 89 - j) end
  end
end

return {
  id = "desk",
  app_name = "desk",
  no_props = true,
  needs_net = false,
  pill = function() return "DESK" end,

  tick = function()
    age = age + 1
  end,

  poll_http = function()
    if age >= poll_limit() then
      age = 0
      return URL
    end
  end,

  on_http = function(d, ctx)
    local cur = type(d) == "table" and d.current
    if type(cur) ~= "table" then return end
    local tp, is_day = tn(cur.temperature_2m), tn(cur.is_day)
    if not tp then return end
    local tag = wx_tag(cur.weather_code)
    local kind = is_day == 0 and "night" or KINDS[tag] or "cloud"
    local label = is_day == 0 and "CLEAR" or LABELS[tag] or tag
    local fc = {}
    local hr = type(d.hourly) == "table" and d.hourly
    if hr and type(hr.temperature_2m) == "table" then
      local hc = hr.weather_code or {}
      for _, slot in ipairs({{10, "AM"}, {13, "NOON"}, {18, "PM"}}) do
        local v = tn(hr.temperature_2m[slot[1]])
        if v then fc[#fc + 1] = {slot[2] .. " " .. wx_tag(hc[slot[1]]), rd(v) .. "C"} end
      end
    end
    wx = {t = rd(tp), k = kind, l = label, fc = fc}
    if ctx.active then ctx.sync() end
  end,

  on_http_error = function()
    age = poll_limit() - 300
  end,

  on_select = function(ctx)
    age = 3000
    ctx.trigger_pet()
  end,

  state = function(want_ai, ctx)
    local now = TM.local_time(TZ)
    local w = wx
    local night_clk = now.hour >= 22 or now.hour < 6
    local k = w and w.k or (night_clk and "night" or "sun")
    local n_mood = ctx.nocturnal and "chase" or "sleep"
    local mood = k == "rain" and "rain"
      or k == "snow" and "cheer"
      or k == "night" and n_mood
      or "idle"
    local ext = nil
    if want_ai then
      if w then
        local fc = {}
        for _, col in ipairs(w.fc or {}) do fc[#fc + 1] = col[1] .. " " .. col[2] end
        ext = now.hhmm .. " " .. now.date .. " " .. CITY .. " " .. w.t .. "C " .. w.l
          .. (#fc > 0 and (" [" .. table.concat(fc, ", ") .. "]") or "")
      else
        ext = now.hhmm .. " " .. now.date .. " " .. CITY
      end
    end
    local prop = k == "rain" and "rain clouds"
      or k == "snow" and "snowman at x=91"
      or k == "night" and "desk lamp at x=92 & moon"
      or k == "sun" and "desk lamp at x=92 & sun"
      or "desk lamp at x=92 & clouds"
    return {
      tag = "w:" .. k,
      mood = mood,
      prop = prop,
      focus_x = (k == "snow" or (k == "night" and not ctx.nocturnal)) and 68 or nil,
      avoid_x = k ~= "rain" and 92 or nil,
      look_x = 91,
      ambient = (k ~= "rain" and k ~= "snow"),
      ext = ext,
    }
  end,

  draw = function(ctx)
    local now = TM.local_time(TZ)
    local w, G, tk = wx, ctx.ground, ctx.ticks
    local night_clk = now.hour >= 22 or now.hour < 6
    local k = w and w.k or (night_clk and "night" or "sun")
    if k == "rain" then
      draw_cloud(28, 4.5); draw_cloud(79, 5)
      for j = 1, 12 do D.span(12 + (tk * 2 + j * 7) % (G - 14), (j * 19 + tk * 2) % 92 + 4) end
    elseif k == "snow" then
      for j = 1, 14 do
        D.span(4 + (tk + j * 5) % (G - 6), (j * 17 + rd(sin(tk * 0.08 + j) * 4)) % 92 + 4)
      end
      D.oval(91, G - 4, 4, 3.4); D.oval(91, G - 4, 2.6, 2, "0")
      D.oval(91, G - 10, 2.8, 2.4); D.oval(91, G - 10, 1.6, 1.2, "0")
      D.span(G - 13, 88, 94)
    elseif k == "sun" or k == "night" then
      draw_sun_moon(k == "night", tk)
      draw_lamp(G, k == "night", tk)
    else
      draw_cloud(74 + sin(tk * 0.03) * 4, 6)
      draw_lamp(G, false, tk)
    end

    ctx.add_text(now.hhmm, 10, 0, 4)
    ctx.add_text(now.date, 10, 39, 1, 138)
    if w then
      ctx.add_text(w.t .. "C " .. w.l, 152, 6, 3, 182)
      ctx.add_text(CITY, 152, 39, 1, 182)
      ctx.add_rect(10, 55, 380, 1)
      for j, col in ipairs(w.fc or {}) do
        local x = 10 + (j - 1) * 130
        if j > 1 then ctx.add_rect(x - 6, 59, 1, 30) end
        ctx.add_text(col[1], x, 58)
        ctx.add_text(col[2], x, 73, 2)
      end
    else
      ctx.add_text(ctx.online and (CITY .. " ...") or CITY, 152, 14, 2, 182)
    end
  end,
}
