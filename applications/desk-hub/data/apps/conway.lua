-- Name: Game of Life
local cols, rows = 100, 60
local seeds = {
"2o24b2o$2o24b2o$18b2o$17bo2bo$18b2o$14bo$13bobo$12bo3bo$12bo2bo2$12bo2bo$11bo3bo$12bobo$13bo$8b2o$7bo2bo$8b2o$2o24b2o$2o24b2o!",
"",
"9bo15bo$9b2o13b2o$9b2o13b2o$10bo13bo5$12b2o7b2o$3o10b2o5b2o10b3o$b3o10b2o3b2o10b3o2$8bo17bo$8b2o15b2o$9b2o13b2o$10bo13bo4$10bo13bo$9b2o13b2o$8b2o15b2o$8bo17bo2$b3o10b2o3b2o10b3o$3o10b2o5b2o10b3o$12b2o7b2o5$10bo13bo$9b2o13b2o$9b2o13b2o$9bo15bo!",
nil
}
local function set_cell(grid, x, y)
	grid[(y - 1) * cols + x] = true
end
local function set_rle(grid, rle, width, height)
local ox, oy = math.floor((cols - width) / 2), math.floor((rows - height) / 2)
local x, y, run = 0, 0, 0
for i = 1, #rle do
local token = rle:sub(i, i)
if token:match("%d") then run = run * 10 + tonumber(token)
else
  local count = run == 0 and 1 or run; run = 0
		if token == "o" then for cell = 0, count - 1 do set_cell(grid, ox+x+cell+1, oy+y+1) end; x = x + count
  elseif token == "b" then x = x + count
  elseif token == "$" then y = y + count; x = 0
  elseif token == "!" then break end
end
end
end
local function seed(i)
local grid = {}
if i == 4 then
  -- Cluster random cells so they have neighbors and can evolve.
  for cluster = 1, 4 do
    local ox, oy = math.random(cols - 9), math.random(rows - 9)
    for y = oy, oy + 7 do for x = ox, ox + 7 do
      if math.random(3) == 1 then set_cell(grid, x, y) end
    end end
  end
elseif i == 2 then
local gun = {{24,0},{22,1},{24,1},{12,2},{13,2},{20,2},{21,2},{34,2},{35,2},{11,3},{15,3},{20,3},{21,3},{34,3},{35,3},{0,4},{1,4},{10,4},{16,4},{20,4},{21,4},{0,5},{1,5},{10,5},{14,5},{16,5},{17,5},{22,5},{24,5},{10,6},{16,6},{24,6},{11,7},{15,7},{12,8},{13,8}}
local y, left = math.floor((rows - 9) / 2), math.floor((cols - 74) / 2)
for _, cell in ipairs(gun) do local x0, y0 = cell[1], cell[2]; set_cell(grid, left+x0+1, y+y0+1); set_cell(grid, left+38+35-x0+1, y+8-y0+1) end
else set_rle(grid, seeds[i], i == 1 and 28 or 35, i == 1 and 19 or 35) end
return grid
end
local choice, grid = 1, seed(1)
local function step()
	local neighbors = {}
	for i in pairs(grid) do
		local left, right = (i - 1) % cols ~= 0, i % cols ~= 0
		local up, down = i > cols, i <= cols * (rows - 1)
		if left then neighbors[i-1] = (neighbors[i-1] or 0) + 1 end
		if right then neighbors[i+1] = (neighbors[i+1] or 0) + 1 end
		if up then
			neighbors[i-cols] = (neighbors[i-cols] or 0) + 1
			if left then neighbors[i-cols-1] = (neighbors[i-cols-1] or 0) + 1 end
			if right then neighbors[i-cols+1] = (neighbors[i-cols+1] or 0) + 1 end
		end
		if down then
			neighbors[i+cols] = (neighbors[i+cols] or 0) + 1
			if left then neighbors[i+cols-1] = (neighbors[i+cols-1] or 0) + 1 end
			if right then neighbors[i+cols+1] = (neighbors[i+cols+1] or 0) + 1 end
		end
	end
	for i in pairs(grid) do if not neighbors[i] then grid[i] = nil end end
	for i, count in pairs(neighbors) do
		grid[i] = count == 3 or count == 2 and grid[i] or nil
	end
end
local function cells()
local output = {}
	for y = 1, rows do output[y] = string.rep("0", cols) end
	for i in pairs(grid) do
		local y, x = (i - 1) // cols + 1, (i - 1) % cols + 1
		local row = output[y]
		output[y] = row:sub(1, x - 1) .. "1" .. row:sub(x + 1)
	end
return table.concat(output)
end
local function update(event)
if event == "left" or event == "right" then choice=((choice-1+(event=="right" and 1 or -1))%4)+1; grid=seed(choice)
elseif event == "tick" then step() end
end
local function view()
return {{text="GAME OF LIFE / SEED "..(choice-1),x=8,y=4,scale=2},
  {type="grid",x=0,y=32,cols=cols,rows=rows,scale=4,cells=cells()}}
end
return {interval=100,render=function(event) update(event); return view() end}
