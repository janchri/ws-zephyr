-- Name: Aquarium
local cols, scale = 100, 4
local rows = math.min(60, math.floor((hub.height - 28) / scale))
local width = cols * scale
local selected, frame = 1, 0
local fish = {
  {x=15,y=10,dir=1,speed=1},
  {x=64,y=22,dir=-1,speed=1},
  {x=34,y=35,dir=1,speed=2},
}
local food = {}
local sprite = {
  "000001110000",
  "000111111000",
  "101111111100",
  "011111110110",
  "101111111100",
  "000111111000",
  "000001110000",
}
local plant = {
  "001000100",
  "011001100",
  "001011000",
  "001110000",
  "000100000",
  "001110000",
  "000100000",
}
local function clamp(n, low, high)
  return math.max(low, math.min(high, n))
end
local function draw(rows_out, x, y, shape, reverse)
  for i, pixels in ipairs(shape) do
    local row = y + i
    if row >= 1 and row <= rows then
      if reverse then pixels = pixels:reverse() end
      local line = rows_out[row]
      rows_out[row] = line:sub(1, x) .. pixels .. line:sub(x + #pixels + 1)
    end
  end
end
local function update(event)
  if event == "left" then selected = (selected - 2) % #fish + 1
  elseif event == "right" then selected = selected % #fish + 1
  elseif event == "select" then
    local x = clamp(fish[selected].x + 5, 2, cols - 3)
    for i = -1, 1 do food[#food+1] = {x=x+i*2, y=1} end
    while #food > 12 do table.remove(food, 1) end
  end
  frame = frame + 1
  for i, f in ipairs(fish) do
    if frame % f.speed == 0 then
      local target = food[1]
      if target then
        local dx, dy = target.x - (f.x + 6), target.y - (f.y + 3)
        if dx ~= 0 then f.dir = dx > 0 and 1 or -1 end
        if math.abs(dy) > 1 then f.y = f.y + (dy > 0 and 1 or -1) end
      end
      f.x = f.x + f.dir
      if f.x < 1 or f.x > cols - 13 then
        f.dir = -f.dir
        f.x = clamp(f.x, 1, cols - 13)
      end
      if not target and frame % 8 == i then f.y = f.y + ((frame // 8 + i) % 2 == 0 and 1 or -1) end
      f.y = clamp(f.y, 2, rows - 10)
    end
  end
  for i = #food, 1, -1 do
    local pellet = food[i]
    if frame % 2 == 0 then pellet.y = pellet.y + 1 end
    local eaten = pellet.y >= rows - 2
    for _, f in ipairs(fish) do
      if math.abs(pellet.x - (f.x + 6)) <= 4 and math.abs(pellet.y - (f.y + 3)) <= 3 then
        eaten = true
      end
    end
    if eaten then table.remove(food, i) end
  end
end
local function view()
  local lines = {}
  for y = 1, rows do lines[y] = string.rep("0", cols) end
  draw(lines, 5, rows - 8, plant)
  draw(lines, 25, rows - 8, plant, true)
  draw(lines, 72, rows - 8, plant)
  draw(lines, 88, rows - 8, plant, true)
  lines[rows] = string.rep("10", cols // 2)
  for _, f in ipairs(fish) do draw(lines, f.x, f.y, sprite, f.dir < 0) end
  draw(lines, fish[selected].x + 4, fish[selected].y - 3, {"010", "111"})
  for _, pellet in ipairs(food) do draw(lines, pellet.x, pellet.y, {"1"}) end
  for i = 1, 6 do
    local y = 2 + ((frame + i * 9) % (rows - 4))
    local x = 4 + (i * 17) % 92
    draw(lines, x, rows - y, {"01", "10"})
  end
  return {
    {type="grid", x=0, y=28, cols=cols, rows=rows, scale=scale,
     cells=table.concat(lines)},
    {text="AQUARIUM", x=8, y=4, scale=2},
    {text="FISH " .. selected .. " / " .. #fish .. "   SELECT: FEED",
     x=130, y=6, width=width-135, align="center"},
  }
end
return {interval=250, render=function(event) update(event); return view() end}
