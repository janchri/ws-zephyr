-- Name: Companion Hydration
-- Calm desk hydration & posture buddy: pixel water glass drains over time; Select to drink & cheer.
local CFG = (hub.config and hub.config()) or {}
local REMIND_MIN = tonumber(CFG.hydrate_min) or 45
local REMIND_SEC = REMIND_MIN * 60

local sin = math.sin
local function round(n) return math.floor(n + 0.5) end

local names = hub.avatar.list()
local idx = 1
local active = hub.avatar.current()
for i, n in ipairs(names) do if n == active then idx = i end end
local pet = hub.avatar.load(names[idx])

local remain = REMIND_SEC
local cups = 0
local msAccum, ticks, sipTimer = 0, 0, 0
local HEART = {"01010", "11111", "11111", "01110", "00100"}
local app = {interval = pet and pet.interval or 100}

local function syncMood()
  if not (pet and pet.set_mood) then return end
  if sipTimer > 0 then
    pet.set_mood("cheer", "Hydrated! (" .. cups .. (cups == 1 and " cup)" or " cups)"))
  elseif remain <= 0 then
    pet.set_mood("panic", "Drink water & stretch!")
  else
    pet.set_mood("calm", "Stay hydrated...")
  end
end

syncMood()

local function switchPet(delta)
  if #names == 0 then return end
  idx = (idx - 1 + delta) % #names + 1
  pet = hub.avatar.load(names[idx])
  syncMood()
end

local function update(e)
  if e == "left" then switchPet(-1); return
  elseif e == "right" then switchPet(1); return
  elseif e == "select" then
    cups = cups + 1
    remain = REMIND_SEC
    msAccum = 0
    sipTimer = 22
    syncMood()
    app.interval = pet and pet.interval or 100
    return
  elseif e ~= "tick" then
    return
  end

  local dt = app.interval or 100
  ticks = ticks + 1
  if sipTimer > 0 then
    sipTimer = sipTimer - 1
    if sipTimer == 0 then syncMood() end
  end
  msAccum = msAccum + dt
  while msAccum >= 1000 do
    msAccum = msAccum - 1000
    if remain > 0 then
      remain = remain - 1
      if remain == 0 then syncMood() end
    end
  end

  local due = remain <= 0
  if pet then
    pet.step("tick", {
      embedded = true, no_sky = true,
      ambient = (not due and sipTimer == 0),
      focus_x = (due or sipTimer > 0) and 68 or 64,
      avoid_x = 92, look_x = 92,
    })
  end
  app.interval = pet and pet.interval or 100
end

local function view()
  local cols, scale, GY = 100, 4, 96
  local rows = math.min(52, (hub.height - GY - 18) // scale)
  local ground = rows - 2
  local D = hub.draw
  local useD = D and (not pet or pet.draw_rig ~= nil)
  local g, span
  if useD then
    D.begin(cols, rows)
    span = D.span
  else
    g = {}
    for i = 1, rows do g[i] = string.rep("0", cols) end
    span = function(y, a, b, ink)
      y, a, b = round(y), math.max(1, round(a)), math.min(cols, round(b))
      if g[y] and a <= b then
        g[y] = g[y]:sub(1, a - 1) .. string.rep(ink or "1", b - a + 1) .. g[y]:sub(b + 1)
      end
    end
  end

  span(ground, 1, cols)

  -- Tapered pixel water glass on the far right (drains as countdown ticks, refills with bubbles on Select).
  local gx, gbot = 92, ground - 1
  local gh = 15
  local gtop = gbot - gh
  local pct = sipTimer > 0 and (1 - sipTimer / 22) or (remain / REMIND_SEC)
  local fillRows = round(pct * (gh - 3))
  local due = remain <= 0 and sipTimer == 0
  for dy = 0, gh do
    local y = gtop + dy
    local half = 4.6 - (dy / gh) * 1.1
    local left, right = round(gx - half), round(gx + half)
    if dy == gh or dy == gh - 1 then
      span(y, left, right)
    else
      span(y, left, left); span(y, right, right)
      local fromBot = gh - 1 - dy
      if fromBot <= fillRows and fromBot >= 1 then
        if fromBot == fillRows then
          -- Rippling water surface line
          span(y, left + 1, right - 1)
        elseif (dy + ticks) % 2 == 0 then
          span(y, left + 1, right - 1)
          span(y, gx - 1 + (ticks % 2), gx - 1 + (ticks % 2), "0")
        else
          span(y, left + 1, right - 1)
        end
      end
    end
  end
  -- Sparkle droplet / prompt above glass when due or just refilled!
  if due and ticks % 6 < 4 then
    span(gtop - 4, gx, gx); span(gtop - 3, gx - 1, gx + 1); span(gtop - 2, gx - 1, gx + 1)
  elseif sipTimer > 0 then
    local b = (22 - sipTimer) % 6
    span(gtop - 2 - b, gx - 2, gx - 2); span(gtop - 1 - (b // 2), gx + 2, gx + 2)
  end

  if useD then
    if pet and pet.draw_rig then
      pet.draw_rig({cols = cols, ground = ground, no_floor = true, no_sky = true})
      if hub.rig and hub.rig.draw_prop then hub.rig.draw_prop(ground) end
    end
  elseif pet and pet.draw_into then
    pet.draw_into(g, {cols = cols, ground = ground, no_floor = true, no_sky = true})
  end

  if sipTimer > 0 then
    local ax = (pet and pet.anchor and pet.anchor().x) or 50
    local py = math.max(2, round(ground - 24 - (22 - sipTimer) * 0.5))
    local px = round(ax - 2 + sin(sipTimer * 0.5) * 3)
    for i, line in ipairs(HEART) do
      for j = 1, #line do
        if line:sub(j, j) == "1" then span(py + i - 1, px + j - 1, px + j - 1) end
      end
    end
  end

  local title = due and "DRINK!" or string.format("%02d:%02d", remain // 60, remain % 60)
  local sub = string.format("%d %s | Select to sip", cups, cups == 1 and "cup" or "cups")
  local cap = (pet and pet.caption and pet.caption()) or ""
  local gridW = {type = "grid", x = 0, y = GY, cols = cols, rows = rows, scale = scale}
  if useD then
    if D.direct then gridW.draw_buf = true else gridW.cells = D.cells() end
  else
    gridW.cells = table.concat(g)
  end
  return {
    gridW,
    {type = "rect", x = 8, y = 93, width = hub.width - 16, height = 1},
    {text = title, x = 12, y = 8, scale = 4, width = 280},
    {text = sub, x = 14, y = 58, scale = 2, width = 376},
    {text = cap, x = 8, y = hub.height - 16, width = hub.width - 16, align = "center"},
  }
end

app.render = function(e) update(e); return view() end
return app
