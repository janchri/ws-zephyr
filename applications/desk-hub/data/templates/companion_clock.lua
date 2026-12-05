-- Name: Companion Clock
-- Unified living clock: the avatar inhabits the clock's sky and desk, not a split screen.
local names = hub.avatar.list()
local idx = 1
local current = hub.avatar.current()
for i, n in ipairs(names) do
  if n == current then idx = i end
end
local pet = hub.avatar.load(names[idx])
local ticks, lastHour = 0, -1

local function switchPet(delta)
  if #names == 0 then return end
  idx = (idx - 1 + delta) % #names + 1
  pet = hub.avatar.load(names[idx])
end

local function update(e)
  if e == "left" then switchPet(-1)
  elseif e == "right" then switchPet(1)
  elseif e == "select" and pet then
    pet.set_mood("alert")
  elseif e == "tick" and pet then
    ticks = ticks + 1
    local now = hub.clock()
    if lastHour >= 0 and now.hour ~= lastHour then
      pet.set_mood("alert", now.time:sub(1, 5) .. "!!")
    elseif lastHour < 0 and (now.hour >= 22 or now.hour < 6) then
      pet.set_mood("sleep")
    end
    lastHour = now.hour
    local night = now.hour >= 22 or now.hour < 6
    pet.step("tick", {embedded = true, ambient = true, focus_x = night and 70 or nil})
  end
end

local function view()
  local now = hub.clock()
  local cols, scale = 100, 4
  local rows = math.min(73, (hub.height - 20) // scale)
  local ground = rows - 2
  local grid = {}
  for i = 1, rows do grid[i] = string.rep("0", cols) end

  local function span(y, a, b, ink)
    y, a, b = math.floor(y + 0.5), math.max(1, math.floor(a + 0.5)), math.min(cols, math.floor(b + 0.5))
    if grid[y] and a <= b then
      grid[y] = grid[y]:sub(1, a - 1) .. string.rep(ink or "1", b - a + 1) .. grid[y]:sub(b + 1)
    end
  end
  local function oval(cx, cy, rx, ry, ink)
    for y = math.ceil(cy - ry), math.floor(cy + ry) do
      local dx = rx * math.sqrt(math.max(0, 1 - ((y - cy) / ry) ^ 2))
      span(y, cx - dx, cx + dx, ink)
    end
  end

  -- One shared sky: moon & twinkling stars at night, subtle sun rays by day.
  local night = now.hour >= 22 or now.hour < 6
  if night then
    oval(86, 10, 4.5, 4.5); oval(88.2, 9, 4, 4, "0")
    local st = {{56, 12}, {66, 17}, {72, 14}, {93, 19}}
    for i, s in ipairs(st) do
      if (ticks + i * 3) % 10 < 7 then span(s[2], s[1], s[1]) end
    end
  else
    oval(86, 10, 4, 4)
    for i = 0, 7 do
      local a = i * math.pi / 4 + ticks * 0.03
      span(10 + math.sin(a) * 7, 86 + math.cos(a) * 7, 86 + math.cos(a) * 7)
    end
  end

  -- Cozy desk lamp on the far right (clicks ON with a warm dotted light cone at night!).
  local lx = 93
  span(ground - 1, lx - 3, lx + 3); span(ground - 2, lx - 2, lx + 2)
  for y = ground - 11, ground - 3 do span(y, lx + 1, lx + 1) end
  span(ground - 12, lx - 1, lx + 1); span(ground - 13, lx - 2, lx)
  -- Lampshade angled left over the desk
  span(ground - 13, lx - 4, lx - 2); span(ground - 12, lx - 5, lx - 1)
  span(ground - 11, lx - 6, lx - 1); span(ground - 10, lx - 6, lx - 2)
  if night then
    -- Soft glowing light cone pooling onto the desk
    for dy = 1, 8 do
      local spread = dy * 0.65
      local cx = lx - 4 - dy * 0.35
      if (dy + ticks) % 2 == 0 then
        span(ground - 10 + dy, cx - spread, cx - spread)
        span(ground - 10 + dy, cx + spread * 0.6, cx + spread * 0.6)
      end
    end
  end

  -- Desk edge & companion living right on it.
  span(ground, 1, cols)
  if pet and pet.draw_into then
    pet.draw_into(grid, {cols = cols, ground = ground, no_floor = true, no_sky = true})
  end

  local cap = (pet and pet.caption and pet.caption()) or ""
  return {
    {type = "grid", x = 0, y = 0, cols = cols, rows = rows, scale = scale, cells = table.concat(grid)},
    {text = now.time:sub(1, 5), x = 14, y = 8, scale = 3},
    {text = now.date .. " UTC", x = 16, y = 36},
    {text = cap, x = 8, y = hub.height - 16, width = hub.width - 16, align = "center"},
  }
end

return {
  interval = pet and pet.interval or 100,
  render = function(e) update(e); return view() end,
}
