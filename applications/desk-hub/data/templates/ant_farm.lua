-- Name: Ant Farm
local cols, scale = 100, 4
local rows = math.min(60, math.floor((hub.height - 28) / scale))
local ground, entrance = 11, 50
local nest = rows - 6
local x, y, mode, stored, frame = 70, 25, 1, 0, 0
local repeated = false
local food, soil = {}, {}
local ants = {
{x=entrance-3, y=ground-2}, {x=entrance, y=ground-2},
{x=entrance+3, y=ground-2},
}
for row = 1, rows do
soil[row] = string.rep(row >= ground and "1" or "0", cols)
end
local function move(n, target)
if n < target then return n + 1 end
if n > target then return n - 1 end
return n
end
local function carve(cx, cy)
for row = math.max(ground, cy-2), math.min(rows, cy+2) do
local left, right = math.max(1, cx-2), math.min(cols, cx+2)
soil[row] = soil[row]:sub(1, left-1) .. string.rep("0", right-left+1) .. soil[row]:sub(right+1)
end
end
local function update(event)
local direction = event == "left" and -1 or event == "right" and 1 or 0
if event == "tick" then
local buttons = hub.buttons()
if buttons.left ~= buttons.right then
  direction = buttons.left and -1 or 1
  repeated = true
end
elseif direction ~= 0 and repeated then
repeated = false; direction = 0
elseif event == "select" then repeated = false end
if direction ~= 0 then
if mode == 1 then x = math.max(3, math.min(cols-2, x+direction))
else y = math.max(3, math.min(rows-2, y+direction)) end
end
if event == "select" then
if mode == 1 then mode = 2
else
  if #food < 12 then food[#food+1] = {x=x, y=y} end
  mode = 1
end
end
if event ~= "tick" then return end
frame = frame + 1
for _, crumb in ipairs(food) do
if not crumb.claimed and math.random(10) == 1 then
  local nearest, best = nil, cols + rows
  for _, ant in ipairs(ants) do
    local distance = math.abs(ant.x-crumb.x) + math.abs(ant.y-crumb.y)
    if not ant.carrying and not ant.target and distance < best then
      nearest, best = ant, distance
    end
  end
  if nearest then nearest.target = crumb; crumb.claimed = true end
end
end
for i, ant in ipairs(ants) do
local tx, ty
if ant.carrying then
  tx, ty = entrance, nest
elseif ant.target then
  tx, ty = ant.target.x, ant.target.y
else
  if ant.x == ant.wander or not ant.wander then ant.wander = math.random(4, 97) end
  tx, ty = ant.wander, ground-2
end
if ant.x ~= tx and (ant.y == ty or (frame+i) % 2 == 0) then
  ant.x = move(ant.x, tx)
elseif ant.y ~= ty then ant.y = move(ant.y, ty) end
carve(ant.x, ant.y)
if ant.x == tx and ant.y == ty then
  if ant.carrying then
    ant.carrying = false
    stored = stored + 1
    if stored % 3 == 0 and #ants < 7 then
      ants[#ants+1] = {x=entrance, y=nest}
    end
  elseif ant.target then
    for j, crumb in ipairs(food) do
      if crumb == ant.target then table.remove(food, j); break end
    end
    ant.target = nil
    ant.carrying = true
  end
end
end
end
local function view()
local lines = {}
for row = 1, rows do lines[row] = soil[row] end
local function pixel(px, py, value)
if px >= 1 and px <= cols and py >= 1 and py <= rows then
  lines[py] = lines[py]:sub(1, px-1) .. value .. lines[py]:sub(px+1)
end
end
for gx = 6, cols-5, 12 do
pixel(gx, ground-1, "1"); pixel(gx-1, ground-2, "1")
end
for _, crumb in ipairs(food) do
for dy = -2, 2 do
  for dx = -2, 2 do pixel(crumb.x+dx, crumb.y+dy, "0") end
end
pixel(crumb.x, crumb.y, "1"); pixel(crumb.x+1, crumb.y, "1")
pixel(crumb.x, crumb.y-1, "1")
end
for _, ant in ipairs(ants) do
pixel(ant.x-1, ant.y, "1"); pixel(ant.x, ant.y, "1")
pixel(ant.x+1, ant.y, "1"); pixel(ant.x, ant.y-1, "1")
if ant.carrying then pixel(ant.x, ant.y-2, "1") end
end
for d = -3, 3 do
local value = (d % 2 == 0) and "0" or "1"
pixel(x+d, y, value); pixel(x, y+d, value)
end
return {
{type="grid", x=0, y=28, cols=cols, rows=rows, scale=scale, cells=table.concat(lines)},
{text="ANT FARM", x=8, y=4, scale=2},
{text="FOOD " .. stored .. (mode == 1 and "   MOVE X > Y" or "   MOVE Y > DROP"),
 x=130, y=6, width=265, align="center"},
}
end
return {interval=250, render=function(event) update(event); return view() end}
