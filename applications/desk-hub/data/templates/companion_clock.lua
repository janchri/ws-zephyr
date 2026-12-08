-- Name: Companion Clock
-- Unified living clock (honors hub.config().tz) with tap-to-pet hearts.
local CFG = (hub.config and hub.config()) or {}
local TZ = CFG.tz or "CET"
local names = hub.avatar.list()
local idx = 1
local current = hub.avatar.current()
for i, n in ipairs(names) do
  if n == current then idx = i end
end
local pet = hub.avatar.load(names[idx])
local ticks, lastHour, petTimer = 0, -1, 0
local HEART = {"01010", "11111", "11111", "01110", "00100"}

local function isLeap(y) return y % 4 == 0 and (y % 100 ~= 0 or y % 400 == 0) end
local function mdays(y, m)
  local t = {31, isLeap(y) and 29 or 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}
  return t[m]
end
local function dow(y, m, d)
  if m < 3 then y, m = y - 1, m + 12 end
  return (d + (13 * (m + 1)) // 5 + y + y // 4 - y // 100 + y // 400 + 6) % 7
end
local function localNow()
  local c = hub.clock()
  local y, m, d, h, mi = c.year, c.month, c.day, c.hour, c.minute
  local off, lbl = 0, "UTC"
  if TZ == "CET" then
    local cest = m > 3 and m < 10
    if m == 3 or m == 10 then
      local ls = 31 - dow(y, m, 31)
      cest = m == 3 and (d > ls or (d == ls and h >= 1)) or (d < ls or (d == ls and h < 1))
    end
    off, lbl = cest and 2 or 1, cest and "CEST" or "CET"
  elseif TZ ~= "UTC" then
    off = tonumber(TZ) or 0
    lbl = off == 0 and "UTC" or (off > 0 and ("UTC+" .. off) or ("UTC" .. off))
  end
  h = h + off
  if h >= 24 then
    h = h - 24; d = d + 1
    if d > mdays(y, m) then d = 1; m = m + 1; if m > 12 then m = 1; y = y + 1 end end
  elseif h < 0 then
    h = h + 24; d = d - 1
    if d < 1 then m = m - 1; if m < 1 then m, y = 12, y - 1 end; d = mdays(y, m) end
  end
  return {
    hour = h, minute = mi,
    hhmm = string.format("%02d:%02d", h, mi),
    date = string.format("%04d-%02d-%02d %s", y, m, d, lbl),
  }
end

local app = {interval = pet and pet.interval or 100}

local function switchPet(delta)
  if #names == 0 then return end
  idx = (idx - 1 + delta) % #names + 1
  pet = hub.avatar.load(names[idx])
  lastHour = -1
end

local function update(e)
  local now = localNow()
  local night = now.hour >= 22 or now.hour < 6
  if e == "left" then switchPet(-1)
  elseif e == "right" then switchPet(1)
  elseif e == "select" and pet then
    petTimer = 18
    pet.set_mood("cheer", "<3 Happy buddy!")
  elseif e == "tick" and pet then
    ticks = ticks + 1
    local noc = pet.nocturnal
    local nMood = noc and "chase" or "sleep"
    if petTimer > 0 then
      petTimer = petTimer - 1
      if petTimer == 0 then pet.set_mood(night and nMood or "idle") end
    elseif lastHour >= 0 and now.hour ~= lastHour then
      pet.set_mood("alert", now.hhmm .. "!!")
    elseif lastHour < 0 and night then
      pet.set_mood(nMood)
    end
    lastHour = now.hour
    pet.step("tick", {
      embedded = true, no_sky = true, ambient = (petTimer == 0),
      focus_x = (night and not noc) and 64 or nil, avoid_x = 92, look_x = night and 92 or nil,
    })
  end
  app.interval = pet and pet.interval or 100
end

local function view()
  local now = localNow()
  local cols, scale, GY = 100, 4, 96
  local rows = math.min(52, (hub.height - GY - 18) // scale)
  local ground = rows - 2
  local D = hub.draw
  local useD = D and (not pet or pet.draw_rig ~= nil)
  local grid, span, oval
  if useD then
    D.begin(cols, rows)
    span, oval = D.span, D.oval
  else
    grid = {}
    for i = 1, rows do grid[i] = string.rep("0", cols) end
    span = function(y, a, b, ink)
      y, a, b = math.floor(y + 0.5), math.max(1, math.floor(a + 0.5)), math.min(cols, math.floor(b + 0.5))
      if grid[y] and a <= b then
        grid[y] = grid[y]:sub(1, a - 1) .. string.rep(ink or "1", b - a + 1) .. grid[y]:sub(b + 1)
      end
    end
    oval = function(cx, cy, rx, ry, ink)
      for y = math.ceil(cy - ry), math.floor(cy + ry) do
        local dx = rx * math.sqrt(math.max(0, 1 - ((y - cy) / ry) ^ 2))
        span(y, cx - dx, cx + dx, ink)
      end
    end
  end
  local function stamp(px, py, shape)
    px, py = math.floor(px + 0.5), math.floor(py + 0.5)
    for i, line in ipairs(shape) do
      for j = 1, #line do
        if line:sub(j, j) == "1" then span(py + i - 1, px + j - 1, px + j - 1) end
      end
    end
  end

  local night = now.hour >= 22 or now.hour < 6
  if night then
    -- Astronomically accurate moon phase from UTC clock (synodic month = 29.53059d).
    local c0 = hub.clock()
    local y, mo, d = c0.year, c0.month, c0.day
    if mo <= 2 then y, mo = y - 1, mo + 12 end
    local days = 365 * y + y // 4 - y // 100 + y // 400 + (153 * mo - 457) // 5 + d - 719469
    local mins = days * 1440 + c0.hour * 60 + c0.minute
    local p = ((mins - 15786374) / 42524.05) % 1
    local cs = math.cos(p * 2 * math.pi)
    oval(91, 6, 5, 5); oval(91, 6, 3.8, 3.8, "0")
    for yy = 2, 10 do
      local w = math.sqrt(math.max(0, 25 - (yy - 6) ^ 2))
      if p < 0.5 then span(yy, 91 - w, 91 + cs * w) else span(yy, 91 - cs * w, 91 + w) end
    end
    local st = {{24, 5}, {44, 8}, {64, 5}, {76, 9}}
    for i, s in ipairs(st) do
      if (ticks + i * 3) % 10 < 7 then span(s[2], s[1], s[1]) end
    end
  else
    oval(91, 6, 3.8, 3.8)
    for i = 0, 7 do
      local a = i * math.pi / 4 + ticks * 0.03
      span(6 + math.sin(a) * 5.6, 91 + math.cos(a) * 5.6, 91 + math.cos(a) * 5.6)
    end
  end

  -- Cozy desk lamp on the far right (clicks ON with a dotted warm cone at night).
  local lx = 93
  span(ground - 1, lx - 3, lx + 3); span(ground - 2, lx - 2, lx + 2)
  for y = ground - 11, ground - 3 do span(y, lx + 1, lx + 1) end
  span(ground - 12, lx - 1, lx + 1); span(ground - 13, lx - 2, lx)
  span(ground - 13, lx - 4, lx - 2); span(ground - 12, lx - 5, lx - 1)
  span(ground - 11, lx - 6, lx - 1); span(ground - 10, lx - 6, lx - 2)
  if night then
    for dy = 1, 8 do
      local spread = dy * 0.65
      local cx = lx - 4 - dy * 0.35
      if (dy + ticks) % 2 == 0 then
        span(ground - 10 + dy, cx - spread, cx - spread)
        span(ground - 10 + dy, cx + spread * 0.6, cx + spread * 0.6)
      end
    end
  end

  span(ground, 1, cols)
  if useD then
    if pet and pet.draw_rig then
      pet.draw_rig({cols = cols, ground = ground, no_floor = true, no_sky = true})
      if hub.rig and hub.rig.draw_prop then hub.rig.draw_prop(ground) end
    end
  elseif pet and pet.draw_into then
    pet.draw_into(grid, {cols = cols, ground = ground, no_floor = true, no_sky = true})
  end

  -- Floating tap-to-pet heart rising above the companion!
  if petTimer > 0 then
    local ax = (pet and pet.anchor and pet.anchor().x) or 50
    local rise = (18 - petTimer) * 0.5
    stamp(ax - 2 + math.sin(petTimer * 0.5) * 3, math.max(2, ground - 24 - rise), HEART)
  end

  local cap = (pet and pet.caption and pet.caption()) or ""
  local gridW = {type = "grid", x = 0, y = GY, cols = cols, rows = rows, scale = scale}
  if useD then
    if D.direct then gridW.draw_buf = true else gridW.cells = D.cells() end
  else
    gridW.cells = table.concat(grid)
  end
  return {
    gridW,
    {type = "rect", x = 8, y = 93, width = hub.width - 16, height = 1},
    {text = now.hhmm, x = 12, y = 8, scale = 4, width = 360},
    {text = now.date, x = 14, y = 58, scale = 2, width = 360},
    {text = cap, x = 8, y = hub.height - 16, width = hub.width - 16, align = "center"},
  }
end

app.render = function(e) update(e); return view() end
return app
