-- Name: Companion Transit
-- Live Munich MVG departures with 40px departure board & interactive companion commute.
local CFG = (hub.config and hub.config()) or {}
local STOP_ID = CFG.stop_id or "de:09162:8"
local STOP_NAME = CFG.stop_name or "DONNERSBERGERBR."
local BASE = "https://www.mvg.de/api/bgw-pt/v3/departures?globalId=" .. STOP_ID .. "&limit=12&transportTypes="
local FILTERS = {{"BUS,SBAHN", "ALL"}, {"BUS", "BUS"}, {"SBAHN", "S-BAHN"}}

local function round(n) return math.floor(n + 0.5) end
local function ascii(s)
  return (tostring(s or ""):gsub("ä", "ae"):gsub("ö", "oe"):gsub("ü", "ue")
    :gsub("Ä", "Ae"):gsub("Ö", "Oe"):gsub("Ü", "Ue"):gsub("ß", "ss"))
end

local function epochSec(c)
  local y, m, d = c.year, c.month, c.day
  if m <= 2 then y, m = y - 1, m + 12 end
  local days = 365 * y + y // 4 - y // 100 + y // 400 + (153 * m - 457) // 5 + d - 719469
  return ((days * 24 + c.hour) * 60 + c.minute) * 60 + (c.second or 0)
end

local pet = hub.avatar.load()
local filterIdx, deps, idx = 1, {}, 1
local req, status = nil, "Loading..."
local ticks, ageMs, cycleMs, holdMs, fltTimer = 0, 0, 0, 0, 0
local app = {interval = pet and pet.interval or 100}

local function depMinutes(d)
  local now = epochSec(hub.clock())
  local ms = (d.realtime and d.rtMs) or d.planMs or 0
  return math.max(0, math.floor((ms // 1000 - now + 30) / 60))
end

local function vehX(mins)
  if mins == 0 then return 72 + (ticks * 2) % 28
  elseif mins <= 2 then return 72 + (ticks % 2)
  elseif mins <= 5 then return 14 + (5 - mins) * 10 + (ticks % 6)
  else return 4 + (ticks // 3) % 14 end
end

local function syncMood(d)
  if not (pet and pet.set_mood) then return end
  if fltTimer > 0 then pet.set_mood("cheer", "Checking " .. FILTERS[filterIdx][2] .. "!"); return end
  if not d then pet.set_mood("idle", "Checking MVG..."); return end
  local m = depMinutes(d)
  if m == 0 then pet.set_mood("alert", d.label .. " departing!!")
  elseif m <= 2 then pet.set_mood("alert", "RUN!! " .. d.label .. " in " .. m .. "m!!")
  elseif m <= 5 then pet.set_mood("hurry", "Grab keys! " .. d.label .. " in " .. m .. "m!")
  elseif d.delay and d.delay >= 5 then pet.set_mood("rain", "Classic MVG... +" .. d.delay .. "m!")
  else pet.set_mood("idle", "Waiting for " .. d.label .. "...") end
end

local function fetch()
  if req or not (hub.http and hub.http.get) then return end
  local id, err = hub.http.get(BASE .. FILTERS[filterIdx][1])
  if id then req = id; ageMs = 0 else status = err or "Offline" end
end

local function parse(body)
  local list = hub.http.json_decode(body, true)
  if type(list) ~= "table" then status = "Bad feed"; return end
  local out = {}
  for _, item in ipairs(list) do
    if not item.cancelled and item.label and item.destination then
      out[#out + 1] = {
        kind = item.transportType == "SBAHN" and "SBAHN" or "BUS",
        label = ascii(item.label), dest = ascii(item.destination),
        realtime = item.realtime == true, delay = tonumber(item.delayInMinutes) or 0,
        planMs = tonumber(item.plannedDepartureTime), rtMs = tonumber(item.realtimeDepartureTime),
      }
      if #out >= 8 then break end
    end
  end
  if #out == 0 then deps, idx, status = {}, 1, "No departures"; syncMood(nil); return end
  deps, status = out, nil
  if idx > #deps then idx = 1 end
  syncMood(deps[idx])
end

fetch()

local function update(e)
  if e == "left" and #deps > 0 then
    idx = (idx - 2) % #deps + 1; holdMs = 15000; cycleMs = 0; syncMood(deps[idx]); return
  elseif e == "right" and #deps > 0 then
    idx = idx % #deps + 1; holdMs = 15000; cycleMs = 0; syncMood(deps[idx]); return
  elseif e == "select" then
    filterIdx = filterIdx % #FILTERS + 1; cycleMs = 0; holdMs = 0; fltTimer = 14
    req = nil; fetch(); syncMood(deps[idx]); return
  elseif e ~= "tick" then return end

  local dt = app.interval or 100
  ticks, ageMs, cycleMs = ticks + 1, ageMs + dt, cycleMs + dt
  if holdMs > 0 then holdMs = math.max(0, holdMs - dt) end
  if fltTimer > 0 then fltTimer = fltTimer - 1; if fltTimer == 0 then syncMood(deps[idx]) end end
  if #deps > 1 and holdMs == 0 and cycleMs >= 5000 then
    cycleMs = 0; idx = idx % #deps + 1; syncMood(deps[idx])
  end
  if req then
    local r = hub.http.poll(req)
    if r then
      req = nil
      if r.status == 200 and r.body then parse(r.body) else status = "[old]" end
    end
  elseif ageMs >= 30000 then
    fetch()
  end
  local d = deps[idx]
  local mins = d and depMinutes(d) or 9
  local delayed = d and d.delay and d.delay >= 5
  local vx = vehX(mins)
  if pet then
    local isBus = not (d and d.kind == "SBAHN")
    local ax = isBus and (vx + 8) or nil
    local fx = isBus and (mins <= 2 and 48 or 74)
      or mins == 0 and math.min(68, vx - 8)
      or mins <= 2 and 54
      or delayed and 68 or nil
    pet.step("tick", {embedded = true, no_props = true, ambient = (fltTimer == 0 and mins > 5 and not delayed), focus_x = fx, avoid_x = ax})
  end
  app.interval = pet and pet.interval or 100
end

local function view()
  local cols, scale, W, H, GY = 100, 4, hub.width, hub.height, 96
  local rows = math.min(52, (H - GY - 18) // scale)
  local ground = rows - 2
  local D = hub.draw
  local useD = D and (not pet or pet.draw_rig ~= nil)
  local g, span, rect, oval
  if useD then
    D.begin(cols, rows)
    span, rect, oval = D.span, D.rect, D.oval
  else
    g = {}
    for i = 1, rows do g[i] = string.rep("0", cols) end
    span = function(y, a, b, ink)
      y, a, b = round(y), math.max(1, round(a)), math.min(cols, round(b or a))
      if g[y] and a <= b then
        g[y] = g[y]:sub(1, a - 1) .. string.rep(ink or "1", b - a + 1) .. g[y]:sub(b + 1)
      end
    end
    rect = function(x1, y1, x2, y2, ink) for y = round(y1), round(y2) do span(y, x1, x2, ink) end end
    oval = function(cx, cy, rx, ry, ink)
      for y = math.ceil(cy - ry), math.floor(cy + ry) do
        local dx = rx * math.sqrt(math.max(0, 1 - ((y - cy) / ry) ^ 2)); span(y, cx - dx, cx + dx, ink)
      end
    end
  end

  span(ground, 1, cols)
  -- Classic Munich 'H' bus-stop signpost on the right.
  rect(92, ground - 15, 93, ground - 1)
  oval(92.5, ground - 19, 4, 4); oval(92.5, ground - 19, 2.6, 2.6, "0")
  rect(91, ground - 21, 91, ground - 17); rect(94, ground - 21, 94, ground - 17); span(ground - 19, 91, 94)

  local d = deps[idx]
  local isS = d and d.kind == "SBAHN"
  local m = d and depMinutes(d) or 9
  local vx = vehX(m)
  if d and d.delay and d.delay >= 5 then
    oval(86, 6, 3.5, 2.2); oval(91, 6, 3.5, 2.2)
    if ticks % 4 < 2 then span(10, 88); span(12, 91) end
  end
  if isS then
    span(1, 1, cols); rect(vx + 6, 2, vx + 8, 2); rect(vx, 3, vx + 20, 7)
    for j = 2, 16, 4 do rect(vx + j, 4, vx + j + 2, 5, "0") end
  else
    rect(vx, ground - 7, vx + 15, ground - 2)
    for j = 2, 11, 3 do rect(vx + j, ground - 6, vx + j + 1, ground - 4, "0") end
    oval(vx + 3, ground - 1, 1.3, 1.3); oval(vx + 12, ground - 1, 1.3, 1.3)
  end
  local vy, vw = isS and 5 or (ground - 4), isS and 21 or 16
  if m <= 2 and ticks % 4 < 2 then span(vy, vx + vw, vx + vw + 1)
  elseif m == 0 then span(vy, vx - 3, vx - 2); span(vy - 1, vx - 5, vx - 4) end

  if useD then
    if pet and pet.draw_rig then
      pet.draw_rig({cols = cols, ground = ground, no_floor = true, no_sky = true, no_props = true})
      if hub.rig and hub.rig.draw_prop then hub.rig.draw_prop(ground) end
    end
  elseif pet and pet.draw_into then
    pet.draw_into(g, {cols = cols, ground = ground, no_floor = true, no_sky = true, no_props = true})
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
    {type = "rect", x = W - 66, y = 6, width = 58, height = 18},
    {type = "rect", x = W - 65, y = 7, width = 56, height = 16, inverse = 1},
    {text = FILTERS[filterIdx][2], x = W - 66, y = 7, width = 58, align = "center"},
    {text = (pet and pet.caption and pet.caption()) or "", x = 8, y = H - 16, width = W - 16, align = "center"},
  }
  if d then
    local dest = #d.dest > 13 and (d.dest:sub(1, 12) .. ".") or d.dest
    local del = (d.delay and d.delay > 0) and (" +" .. d.delay .. "m") or ""
    w[#w + 1] = {type = "rect", x = 10, y = 8, width = 74, height = 34}
    w[#w + 1] = {type = "rect", x = 12, y = 10, width = 70, height = 30, inverse = 1}
    w[#w + 1] = {text = d.label, x = 10, y = 13, width = 74, scale = 3, align = "center"}
    w[#w + 1] = {text = dest, x = 90, y = 14, scale = 2, width = 142}
    local small = m == 0 or m > 99
    w[#w + 1] = {text = m == 0 and "NOW" or (m .. "m"), x = 232, y = small and 13 or 4, width = 100, scale = small and 3 or 4, align = "right"}
    w[#w + 1] = {text = (d.realtime and "LIVE" or "SCHED") .. del, x = 10, y = 50, scale = 2, width = 165}
    if #deps > 1 then
      local parts = {}
      for k = 1, math.min(2, #deps - 1) do
        local nd = deps[(idx + k - 1) % #deps + 1]
        parts[#parts + 1] = nd.label .. " " .. depMinutes(nd) .. "m"
      end
      w[#w + 1] = {text = "Next: " .. table.concat(parts, " | "), x = 176, y = 52, width = 216, align = "right"}
    end
    w[#w + 1] = {text = STOP_NAME .. " (" .. idx .. "/" .. #deps .. ")", x = 10, y = 74, width = 380}
  else
    w[#w + 1] = {text = STOP_NAME, x = 10, y = 12, scale = 3, width = 318}
    w[#w + 1] = {text = status or "Loading...", x = 10, y = 50, scale = 2, width = 320}
  end
  return w
end

app.render = function(e) update(e); return view() end
return app
