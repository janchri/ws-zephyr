-- Name: Companion Weather
-- Live Munich weather in one unified outdoor world with your active companion.
local CFG = (hub.config and hub.config()) or {}
local CITY = CFG.city or "Munich"
local URL = "https://api.open-meteo.com/v1/forecast?latitude=" .. (CFG.lat or "48.137")
  .. "&longitude=" .. (CFG.lon or "11.575")
  .. "&current=temperature_2m,weather_code,is_day&hourly=temperature_2m,weather_code&forecast_days=1&timezone=auto"

local sin, cos, pi = math.sin, math.cos, math.pi
local function round(n) return math.floor(n + 0.5) end

local names = hub.avatar.list()
local idx = 1
local active = hub.avatar.current()
for i, n in ipairs(names) do if n == active then idx = i end end
local pet = hub.avatar.load(names[idx])

local req, wx, status = nil, nil, "Loading..."
local ticks, ageMs, lastKind, petTimer = 0, 0, nil, 0
local HEART = {"01010", "11111", "11111", "01110", "00100"}
local app = {interval = pet and pet.interval or 100}

local function classify(code, isDay)
  if isDay == 0 then return "night", "CLEAR" end
  if (code >= 71 and code <= 77) or code == 85 or code == 86 then return "snow", "SNOW" end
  if (code >= 51 and code <= 67) or (code >= 80 and code <= 82) or code >= 95 then
    return "rain", "RAIN"
  end
  if code <= 1 then return "sun", "SUNNY" end
  return "cloud", "CLOUDY"
end

local function syncMood()
  if not (pet and pet.set_mood and wx) then return end
  if wx.kind == "rain" then pet.set_mood("rain")
  elseif wx.kind == "snow" then pet.set_mood("cheer")
  elseif wx.kind == "night" then pet.set_mood("sleep")
  else pet.set_mood("idle") end
end

local function fetch()
  if req or not (hub.http and hub.http.get) then return end
  local id, err = hub.http.get(URL)
  if id then req = id; ageMs = 0
  elseif err and err:find("running", 1, true) then status = "Loading..."; ageMs = 299000
  else status = err or "Offline" end
end

local function wxTag(code)
  code = tonumber(code) or 0
  if (code >= 71 and code <= 77) or code == 85 or code == 86 then return "SN" end
  if code >= 95 then return "STM" end
  if (code >= 51 and code <= 67) or (code >= 80 and code <= 82) then return "RN" end
  if code == 45 or code == 48 then return "FOG" end
  if code <= 1 then return "SUN" end
  return "CLD"
end

local function parse(body)
  local d = hub.http.json_decode(body, true)
  if type(d) ~= "table" or type(d.current) ~= "table" then status = "Bad weather"; return end
  local cur = d.current
  local temp = tonumber(cur.temperature_2m)
  local code = tonumber(cur.weather_code) or 0
  local isDay = tonumber(cur.is_day)
  if not temp then status = "No temp"; return end
  local kind, label = classify(code, isDay)
  local fc = {}
  if type(d.hourly) == "table" and type(d.hourly.temperature_2m) == "table" then
    local ht, hc = d.hourly.temperature_2m, d.hourly.weather_code or {}
    for _, slot in ipairs({{10, "AM"}, {13, "NOON"}, {18, "PM"}}) do
      local tv = tonumber(ht[slot[1]])
      if tv then fc[#fc + 1] = {slot[2] .. " " .. wxTag(hc[slot[1]]), round(tv) .. "C"} end
    end
  end
  wx = {temp = round(temp), kind = kind, label = label, fc = fc}
  status = nil
  if kind ~= lastKind then lastKind = kind; syncMood() end
end

local function switchPet(delta)
  if #names == 0 then return end
  idx = (idx - 1 + delta) % #names + 1
  pet = hub.avatar.load(names[idx])
  syncMood()
end

fetch()

local function update(e)
  if e == "left" then switchPet(-1); return
  elseif e == "right" then switchPet(1); return
  elseif e == "select" then
    petTimer = 18
    if pet and pet.set_mood then pet.set_mood("cheer", "<3 Cozy weather!") end
    fetch(); return
  elseif e ~= "tick" then return end

  local dt = app.interval or 100
  ticks, ageMs = ticks + 1, ageMs + dt
  if petTimer > 0 then
    petTimer = petTimer - 1
    if petTimer == 0 then syncMood() end
  end
  if req then
    local r = hub.http.poll(req)
    if r then
      req = nil
      if r.status == 200 and r.body then parse(r.body)
      else status = "Retained" end
    end
  elseif ageMs >= 300000 then
    fetch()
  end
  local k = wx and wx.kind or "cloud"
  if pet then
    local fx = (k == "snow" or k == "night") and 70 or nil
    pet.step("tick", {
      embedded = true,
      no_props = true,
      no_sky = true,
      ambient = (petTimer == 0 and (k == "night" or k == "cloud" or k == "sun")),
      focus_x = fx,
      look_x = 91,
    })
  end
  app.interval = pet and pet.interval or 100
end

local function view()
  local cols, scale, W, H, GY = 100, 4, hub.width, hub.height, 96
  local rows = math.min(52, (H - GY - 18) // scale)
  local ground = rows - 2
  local D = hub.draw
  local useD = D and (not pet or pet.draw_rig ~= nil)
  local g, span, oval, seg
  if useD then
    D.begin(cols, rows)
    span, oval = D.span, D.oval
    seg = function(x1, y1, x2, y2, ink) D.line(x1, y1, x2, y2, 0, ink) end
  else
    g = {}
    for i = 1, rows do g[i] = string.rep("0", cols) end
    span = function(y, a, b, ink)
      y, a, b = round(y), math.max(1, round(a)), math.min(cols, round(b))
      if g[y] and a <= b then
        g[y] = g[y]:sub(1, a - 1) .. string.rep(ink or "1", b - a + 1) .. g[y]:sub(b + 1)
      end
    end
    oval = function(cx, cy, rx, ry, ink)
      for y = math.ceil(cy - ry), math.floor(cy + ry) do
        local dx = rx * math.sqrt(math.max(0, 1 - ((y - cy) / ry) ^ 2))
        span(y, cx - dx, cx + dx, ink)
      end
    end
    seg = function(x1, y1, x2, y2, ink)
      local n = math.max(math.abs(x2 - x1), math.abs(y2 - y1), 1)
      for i = 0, n do
        local u = i / n
        span(y1 + (y2 - y1) * u, x1 + (x2 - x1) * u, x1 + (x2 - x1) * u, ink)
      end
    end
  end

  local kind = wx and wx.kind or "cloud"
  local propX = 91

  if kind == "rain" then
    for _, cx in ipairs({26, 78}) do
      local ox = cx + sin(ticks * 0.04 + cx) * 3
      oval(ox - 5, 8, 5, 2.8); oval(ox + 5, 8, 5, 2.8); oval(ox, 6, 6, 3.4)
    end
    for i = 1, 12 do
      local rx = (i * 19 + ticks * 2) % 90 + 5
      local ry = 12 + (ticks * 2 + i * 7) % math.max(1, ground - 14)
      seg(rx, ry, rx - 1, ry + 2)
    end
    span(ground, 1, cols)
    local rp = 2 + (ticks % 6)
    span(ground + 1, propX - rp, propX + rp)
  elseif kind == "snow" then
    for i = 1, 14 do
      local sx = (i * 17 + round(sin(ticks * 0.08 + i) * 4)) % 92 + 4
      local sy = 4 + (ticks + i * 5) % math.max(1, ground - 6)
      span(sy, sx, sx)
    end
    oval(propX, ground - 4, 4.5, 3.8); oval(propX, ground - 4, 3.0, 2.4, "0")
    oval(propX, ground - 10, 3.2, 2.8); oval(propX, ground - 10, 2.0, 1.6, "0")
    span(ground - 10, propX - 1, propX - 1); span(ground - 10, propX + 1, propX + 1)
    span(ground - 13, propX - 3, propX + 3); span(ground - 14, propX - 2, propX + 2)
    span(ground, 1, cols)
  elseif kind == "sun" then
    oval(84, 8, 4.8, 4.8)
    for i = 0, 7 do
      local ang = i * pi / 4 + ticks * 0.05
      seg(84 + cos(ang) * 6.5, 8 + sin(ang) * 6.5, 84 + cos(ang) * 9, 8 + sin(ang) * 9)
    end
    span(ground, 1, cols)
  elseif kind == "night" then
    oval(85, 8, 4.5, 4.5); oval(87.2, 7, 4, 4, "0")
    for i = 1, 5 do
      local sx, sy = 18 + i * 13, 4 + (i * 3) % 10
      if (ticks + i * 3) % 8 < 5 then span(sy, sx, sx) end
    end
    for dy = 0, 5 do span(ground - 6 + dy, propX - 3, propX + 3) end
    for dy = 1, 4 do span(ground - 6 + dy, propX - 2, propX + 2, "0") end
    span(ground - 5, propX + 3, propX + 5); span(ground - 2, propX + 3, propX + 5)
    seg(propX + 5, ground - 5, propX + 5, ground - 2)
    local sw = sin(ticks * 0.25) * 1.2
    seg(propX - 1 + sw, ground - 8, propX + sw, ground - 11)
    span(ground, 1, cols)
  else
    local ox = 74 + sin(ticks * 0.03) * 4
    oval(ox - 6, 9, 6, 3); oval(ox + 6, 9, 6, 3); oval(ox, 6, 7, 3.8)
    span(ground, 1, cols)
  end

  if useD then
    if pet and pet.draw_rig then
      pet.draw_rig({cols = cols, ground = ground, no_floor = true, no_sky = true, no_props = true})
      if hub.rig and hub.rig.draw_prop then hub.rig.draw_prop(ground) end
    end
  elseif pet and pet.draw_into then
    pet.draw_into(g, {cols = cols, ground = ground, no_floor = true, no_sky = true, no_props = true})
  end
  if petTimer > 0 then
    local ax = (pet and pet.anchor and pet.anchor().x) or 50
    local py = math.max(2, round(ground - 24 - (18 - petTimer) * 0.5))
    local px = round(ax - 2 + sin(petTimer * 0.5) * 3)
    for i, line in ipairs(HEART) do
      for j = 1, #line do
        if line:sub(j, j) == "1" then span(py + i - 1, px + j - 1, px + j - 1) end
      end
    end
  end

  local gridW = {type = "grid", x = 0, y = GY, cols = cols, rows = rows, scale = scale}
  if useD then
    if D.direct then gridW.draw_buf = true else gridW.cells = D.cells() end
  else
    gridW.cells = table.concat(g)
  end
  local w = {
    gridW,
    {type = "rect", x = 8, y = 93, width = W - 16, height = 1},
    {text = (pet and pet.caption and pet.caption()) or "", x = 8, y = H - 16, width = W - 16, align = "center"},
  }
  if wx then
    w[#w + 1] = {text = wx.temp .. "C", x = 10, y = 4, scale = 4, width = 112}
    w[#w + 1] = {text = wx.label, x = 122, y = 6, scale = 3, width = 266}
    w[#w + 1] = {text = CITY:upper() .. (status and (" | " .. status) or ""), x = 122, y = 32, width = 266}
    w[#w + 1] = {type = "rect", x = 10, y = 50, width = W - 20, height = 1}
    for i, f in ipairs(wx.fc or {}) do
      local bx = 10 + (i - 1) * 130
      if i > 1 then w[#w + 1] = {type = "rect", x = bx - 6, y = 55, width = 1, height = 32} end
      w[#w + 1] = {text = f[1], x = bx, y = 54, width = 120}
      w[#w + 1] = {text = f[2], x = bx, y = 70, scale = 2, width = 120}
    end
  else
    w[#w + 1] = {text = CITY:upper() .. " WX", x = 10, y = 12, scale = 3, width = 360}
    w[#w + 1] = {text = status or "Loading...", x = 10, y = 50, scale = 2, width = 360}
  end
  return w
end

app.render = function(e) update(e); return view() end
return app
