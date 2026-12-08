-- Name: Companion Pomodoro
-- 25/5 desk focus timer: calm companion while focusing, chaotic celebration on break.
local CFG = (hub.config and hub.config()) or {}
local FOCUS_MIN = tonumber(CFG.focus_min) or 25
local BREAK_MIN = tonumber(CFG.break_min) or 5
local FOCUS_SEC = FOCUS_MIN * 60
local BREAK_SEC = BREAK_MIN * 60

local names = hub.avatar.list()
local idx = 1
local active = hub.avatar.current()
for i, n in ipairs(names) do if n == active then idx = i end end
local pet = hub.avatar.load(names[idx])

local phase = "focus"
local running = true
local remain = FOCUS_SEC
local msAccum, animTick = 0, 0
local app = {interval = pet and pet.interval or 100}

local function syncMood()
  if not (pet and pet.set_mood) then return end
  if phase == "break" then
    pet.set_mood("alert", "BREAK TIME!! Stretch!")
  elseif not running then
    pet.set_mood("idle", "Paused | Select to start")
  else
    pet.set_mood("calm", "Quiet focus buddy...")
  end
end

syncMood()

local function update(e)
  if e == "select" then
    running = not running
    syncMood()
    return
  elseif e == "left" then
    remain = phase == "focus" and FOCUS_SEC or BREAK_SEC
    msAccum = 0
    syncMood()
    return
  elseif e == "right" then
    phase = phase == "focus" and "break" or "focus"
    remain = phase == "focus" and FOCUS_SEC or BREAK_SEC
    msAccum = 0
    running = true
    syncMood()
    return
  elseif e ~= "tick" then
    return
  end

  local dt = app.interval or 100
  animTick = animTick + 1
  if running then
    msAccum = msAccum + dt
    while msAccum >= 1000 do
      msAccum = msAccum - 1000
      if remain > 0 then
        remain = remain - 1
      else
        phase = phase == "focus" and "break" or "focus"
        remain = phase == "focus" and FOCUS_SEC or BREAK_SEC
        syncMood()
      end
    end
  end
  if pet then
    pet.step("tick", {
      embedded = true, no_sky = true, ambient = (phase == "focus"),
      focus_x = (phase == "focus") and 66 or nil, avoid_x = 92, look_x = 92,
    })
  end
  app.interval = pet and pet.interval or 100
end

local function view()
  local cols, scale, GY = 100, 4, 96
  local rows = math.min(52, (hub.height - GY - 18) // scale)
  local ground = rows - 3
  local D = hub.draw
  local useD = D and (not pet or pet.draw_rig ~= nil)
  local g, span
  if useD then
    D.begin(cols, rows)
    span = D.span
  else
    g = {}
    for i = 1, rows do g[i] = string.rep("0", cols) end
    span = function(y, a, b)
      a, b = math.max(1, math.floor(a + 0.5)), math.min(cols, math.floor(b + 0.5))
      if g[y] and a <= b then
        g[y] = g[y]:sub(1, a - 1) .. string.rep("1", b - a + 1) .. g[y]:sub(b + 1)
      end
    end
  end

  local total = phase == "focus" and FOCUS_SEC or BREAK_SEC
  local done = 1 - remain / total
  span(ground, 1, cols)
  span(ground + 1, 1, math.max(1, cols * done))
  span(ground + 2, 1, math.max(1, cols * done))

  -- Live pixel hourglass on the far right (top bulb drains as bottom bulb fills!).
  local hx, hbot = 92, ground - 1
  local htop = hbot - 16
  local hmid = hbot - 8
  span(htop, hx - 5, hx + 5); span(htop + 1, hx - 4, hx + 4)
  span(hbot, hx - 5, hx + 5); span(hbot - 1, hx - 4, hx + 4)
  local topFill = math.floor((1 - done) * 6 + 0.5)
  local botFill = math.floor(done * 6 + 0.5)
  for i = 1, 6 do
    local w = 4 - math.floor(i * 0.55)
    -- Top glass walls + remaining sand
    span(htop + 1 + i, hx - w, hx - w); span(htop + 1 + i, hx + w, hx + w)
    if i > (6 - topFill) and w > 1 then span(htop + 1 + i, hx - w + 1, hx + w - 1) end
    -- Bottom glass walls + accumulated sand
    span(hbot - 1 - i, hx - w, hx - w); span(hbot - 1 - i, hx + w, hx + w)
    if i <= botFill and w > 1 then span(hbot - 1 - i, hx - w + 1, hx + w - 1) end
  end
  span(hmid, hx - 1, hx + 1)
  if running and remain > 0 then
    local grainY = hmid + 1 + (animTick % 5)
    span(grainY, hx, hx)
  end

  if useD then
    if pet and pet.draw_rig then
      pet.draw_rig({cols = cols, ground = ground, no_floor = true, no_sky = true})
      if hub.rig and hub.rig.draw_prop then hub.rig.draw_prop(ground) end
    end
  elseif pet and pet.draw_into then
    pet.draw_into(g, {cols = cols, ground = ground, no_floor = true, no_sky = true})
  end

  local mm, ss = remain // 60, remain % 60
  local label = not running and "PAUSED" or (phase == "break" and "BREAK!" or "FOCUS")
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
    {text = string.format("%02d:%02d", mm, ss), x = 12, y = 8, scale = 4, width = 240},
    {text = label, x = 14, y = 56, scale = 3, width = 210},
    {text = "Select: " .. (running and "pause" or "start"), x = 220, y = 62, width = 172, align = "right"},
    {text = cap, x = 8, y = hub.height - 16, width = hub.width - 16, align = "center"},
  }
end

app.render = function(e) update(e); return view() end
return app
