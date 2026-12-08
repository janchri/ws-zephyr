-- Name: Weather
-- Living Home card: Weather (Open-Meteo)
local M = math
local sin, cos, pi, fl = M.sin, M.cos, M.pi, M.floor
local D, tn = hub.draw, tonumber
local CFG = (hub.config and hub.config()) or {}
local CITY = (CFG.city or "Munich"):upper()
local URL = "https://api.open-meteo.com/v1/forecast?latitude=" .. (CFG.lat or "48.137")
  .. "&longitude=" .. (CFG.lon or "11.575")
  .. "&current=temperature_2m,weather_code,is_day&hourly=temperature_2m,weather_code&forecast_days=1&timezone=auto"

local LABELS = {SN = "SNOW", RN = "RAIN", STM = "STORM", SUN = "SUNNY", CLD = "CLOUDY", FOG = "FOGGY"}
local KINDS = {SN = "snow", RN = "rain", STM = "rain", SUN = "sun"}

local wx = nil
local age = 3000
local sim_mode = nil -- browser preview override: "rain", "snow", "sun", "night"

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

local function cur_wx()
  if sim_mode == "rain" then
    return {t = 4, k = "rain", l = "RAIN", fc = wx and wx.fc or {{"AM RN", "4C"}, {"NOON RN", "6C"}, {"PM CLD", "5C"}}}
  elseif sim_mode == "snow" then
    return {t = -1, k = "snow", l = "SNOW", fc = wx and wx.fc or {{"AM SN", "-2C"}, {"NOON SN", "-1C"}, {"PM CLD", "-3C"}}}
  elseif sim_mode == "sun" then
    return {t = 21, k = "sun", l = "SUNNY", fc = wx and wx.fc or {{"AM SUN", "14C"}, {"NOON SUN", "21C"}, {"PM SUN", "18C"}}}
  elseif sim_mode == "night" then
    return {t = 7, k = "night", l = "CLEAR", fc = wx and wx.fc or {{"AM FOG", "6C"}, {"NOON SUN", "14C"}, {"PM CLD", "9C"}}}
  end
  return wx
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

return {
  id = "weather",
  app_name = "weather",
  no_props = true,
  needs_net = true,
  pill = function() return "WX" end,
  set_sim = function(m) sim_mode = (m == "rain" or m == "snow" or m == "sun" or m == "night") and m or nil end,

  tick = function()
    age = age + 1
  end,

  poll_http = function()
    if age >= 3000 then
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

  on_select = function(ctx)
    age = 3000
    ctx.trigger_pet()
  end,

  state = function(want_ai, ctx)
    local w = cur_wx()
    local k = w and w.k or "cloud"
    local n_mood = ctx.nocturnal and "chase" or "sleep"
    local mood = k == "rain" and "rain"
      or k == "snow" and "cheer"
      or k == "night" and n_mood
      or "idle"
    return {
      tag = "w:" .. k,
      mood = mood,
      focus_x = (k == "snow" or (k == "night" and not ctx.nocturnal)) and 68 or nil,
      avoid_x = 92,
      look_x = 91,
      ambient = (k ~= "rain" and k ~= "snow"),
      ext = want_ai and (w and (w.t .. "C " .. w.l) or CITY) or nil,
    }
  end,

  draw = function(ctx)
    local w, G, tk = cur_wx(), ctx.ground, ctx.ticks
    local k = w and w.k or "cloud"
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
    else
      draw_cloud(74 + sin(tk * 0.03) * 4, 6)
    end

    if not ctx.online and not sim_mode then return end
    if w then
      ctx.add_text(w.t .. "C", 10, 4, 4)
      ctx.add_text(w.l, 122, 6, 3)
      ctx.add_text(CITY, 122, 32)
      ctx.add_rect(10, 50, 380, 1)
      for j, col in ipairs(w.fc or {}) do
        local x = 10 + (j - 1) * 130
        if j > 1 then ctx.add_rect(x - 6, 55, 1, 32) end
        ctx.add_text(col[1], x, 54)
        ctx.add_text(col[2], x, 70, 2)
      end
    else
      ctx.add_text(CITY .. " WX", 10, 12, 3)
      ctx.add_text("Loading", 10, 50, 2)
    end
  end,
}
