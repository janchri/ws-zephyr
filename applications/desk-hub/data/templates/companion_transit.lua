-- Name: Companion Transit
-- Live Munich MVG departures (Bus & S-Bahn) with next-up preview and your active companion.
local STOP_ID = "de:09162:8"
local STOP_NAME = "DONNERSBERGERBR."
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
local filterIdx = 1
local deps, idx = {}, 1
local req, status = nil, "Loading..."
local ticks, ageMs, cycleMs, holdMs, moodState = 0, 0, 0, 0, "idle"
local app = {interval = pet and pet.interval or 100}

local function depMinutes(d)
  local now = epochSec(hub.clock())
  local ms = (d.realtime and d.rtMs) or d.planMs or 0
  return math.max(0, math.floor((ms // 1000 - now + 30) / 60))
end

local function syncMood(d)
  if not (pet and pet.set_mood) then return end
  local nextState, cap = "idle", nil
  if d then
    local mins = depMinutes(d)
    if mins <= 2 then
      nextState = "alert"; cap = "RUN!! Leaving now!!"
    elseif mins <= 5 then
      nextState = "hurry"; cap = "Time to head out!"
    elseif d.delay and d.delay >= 5 then
      nextState = "rain"; cap = "+" .. d.delay .. " min delay... MVG!"
    end
  end
  if nextState == moodState and not cap then return end
  moodState = nextState
  if nextState == "alert" then pet.set_mood("alert", cap)
  elseif nextState == "hurry" then pet.set_mood("hurry", cap)
  elseif nextState == "rain" then pet.set_mood("rain", cap)
  else pet.set_mood("idle") end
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
        label = ascii(item.label),
        dest = ascii(item.destination),
        realtime = item.realtime == true,
        delay = tonumber(item.delayInMinutes) or 0,
        planMs = tonumber(item.plannedDepartureTime),
        rtMs = tonumber(item.realtimeDepartureTime),
      }
      if #out >= 8 then break end
    end
  end
  if #out == 0 then
    deps, idx, status = {}, 1, "No departures"
    syncMood(nil)
    return
  end
  deps, status = out, nil
  if idx > #deps then idx = 1 end
  syncMood(deps[idx])
end

fetch()

local function update(e)
  if e == "left" and #deps > 0 then
    idx = (idx - 2) % #deps + 1; holdMs = 15000; cycleMs = 0
    syncMood(deps[idx]); return
  elseif e == "right" and #deps > 0 then
    idx = idx % #deps + 1; holdMs = 15000; cycleMs = 0
    syncMood(deps[idx]); return
  elseif e == "select" then
    filterIdx = filterIdx % #FILTERS + 1
    cycleMs = 0; holdMs = 0; req = nil; fetch(); return
  elseif e ~= "tick" then return end

  local dt = app.interval or 100
  ticks, ageMs, cycleMs = ticks + 1, ageMs + dt, cycleMs + dt
  if holdMs > 0 then holdMs = math.max(0, holdMs - dt) end
  if #deps > 1 and holdMs == 0 and cycleMs >= 5000 then
    cycleMs = 0
    idx = idx % #deps + 1
    syncMood(deps[idx])
  end
  if req then
    local r = hub.http.poll(req)
    if r then
      req = nil
      if r.status == 200 and r.body then parse(r.body)
      else status = "[old]" end
    end
  elseif ageMs >= 30000 then
    fetch()
  end
  local d = deps[idx]
  local mins = d and depMinutes(d) or 9
  local delayed = d and d.delay and d.delay >= 5
  if pet then
    local fx = mins <= 2 and 74 or mins <= 5 and 68 or 60
    pet.step("tick", {embedded = true, ambient = (mins > 5 and not delayed), focus_x = fx})
  end
  app.interval = (not req and mins > 5 and not delayed) and 300 or (pet and pet.interval or 100)
end

local function view()
  local cols, scale = 100, 4
  local rows = math.min(73, (hub.height - 20) // scale)
  local ground = rows - 2
  local g = {}
  for i = 1, rows do g[i] = string.rep("0", cols) end

  local function span(y, a, b, ink)
    y, a, b = round(y), math.max(1, round(a)), math.min(cols, round(b))
    if g[y] and a <= b then
      g[y] = g[y]:sub(1, a - 1) .. string.rep(ink or "1", b - a + 1) .. g[y]:sub(b + 1)
    end
  end
  local function rect(x1, y1, x2, y2, ink)
    for y = round(y1), round(y2) do span(y, x1, x2, ink) end
  end
  local function oval(cx, cy, rx, ry, ink)
    for y = math.ceil(cy - ry), math.floor(cy + ry) do
      local dx = rx * math.sqrt(math.max(0, 1 - ((y - cy) / ry) ^ 2))
      span(y, cx - dx, cx + dx, ink)
    end
  end

  -- Sidewalk edge along the bottom.
  span(ground, 1, cols)

  -- Classic Munich 'H' bus-stop signpost on the far right (clear of all companions & props).
  local sx = 93
  rect(sx, ground - 16, sx + 1, ground - 1)
  oval(sx + 0.5, ground - 20, 4.4, 4.4)
  oval(sx + 0.5, ground - 20, 3.0, 3.0, "0")
  -- Crisp 'H' inside the sign ring
  rect(sx - 1, ground - 22, sx - 1, ground - 18)
  rect(sx + 2, ground - 22, sx + 2, ground - 18)
  span(ground - 20, sx - 1, sx + 2)

  -- Upper-right Donnersbergerbruecke deck with urgency-paced Bus or S-Bahn (clear of text & avatar).
  local deckY = 15
  span(deckY, 72, 99)
  span(deckY + 1, 74, 75); span(deckY + 2, 74, 75)
  span(deckY + 1, 95, 96); span(deckY + 2, 95, 96)
  local d = deps[idx]
  local isSbahn = d and d.kind == "SBAHN"
  local minsNow = d and depMinutes(d) or 9
  local stepDiv = minsNow <= 2 and 1 or (d and d.delay and d.delay >= 5) and 5 or 2
  local vx = 74 + (ticks // stepDiv) % 14
  if minsNow <= 2 then
    span(deckY - 4, vx - 3, vx - 2); span(deckY - 2, vx - 4, vx - 2)
  end
  if isSbahn then
    -- Streamlined S-Bahn train gliding over the bridge!
    rect(vx, deckY - 5, vx + 15, deckY - 1)
    span(deckY - 5, vx, vx, "0"); span(deckY - 5, vx + 15, vx + 15, "0")
    for wx = 2, 11, 3 do rect(vx + wx, deckY - 4, vx + wx + 1, deckY - 3, "0") end
  else
    -- Classic boxy Munich city bus!
    rect(vx, deckY - 6, vx + 13, deckY - 2)
    for wx = 2, 10, 3 do rect(vx + wx, deckY - 5, vx + wx + 1, deckY - 4, "0") end
    oval(vx + 3, deckY - 1, 1.3, 1.3); oval(vx + 10, deckY - 1, 1.3, 1.3)
  end

  if pet and pet.draw_into then
    pet.draw_into(g, {cols = cols, ground = ground, no_floor = true, no_sky = true})
  end

  local title, sub, nextLine = STOP_NAME, FILTERS[filterIdx][2] .. " · " .. (status or "Loading..."), ""
  if d then
    local mins = depMinutes(d)
    local tag = d.kind == "SBAHN" and d.label or ("BUS " .. d.label)
    local dest = #d.dest > 15 and (d.dest:sub(1, 14) .. ".") or d.dest
    title = tag .. "  " .. dest
    local rt = d.realtime and "LIVE" or "SCHED"
    local del = (d.delay and d.delay > 0) and (" +" .. d.delay) or ""
    sub = string.format("In %d min  %s%s  (%d/%d)%s",
      mins, rt, del, idx, #deps, status and (" " .. status) or "")
    if #deps > 1 then
      local parts = {}
      for k = 1, math.min(2, #deps - 1) do
        local nd = deps[(idx + k - 1) % #deps + 1]
        parts[#parts + 1] = nd.label .. " " .. depMinutes(nd) .. "m"
      end
      nextLine = "Next: " .. table.concat(parts, " · ")
    end
  end
  local cap = (pet and pet.caption and pet.caption()) or ""
  local flt = FILTERS[filterIdx][2]
  local w = {
    {type = "grid", x = 0, y = 0, cols = cols, rows = rows, scale = scale, cells = table.concat(g)},
    {text = title, x = 8, y = 4, scale = 2, width = 276},
    {text = sub, x = 8, y = 24, width = 276},
    {type = "rect", x = hub.width - 70, y = 4, width = 62, height = 18},
    {text = flt, x = hub.width - 70, y = 6, width = 62, align = "center", inverse = 1},
    {text = cap, x = 8, y = hub.height - 16, width = hub.width - 16, align = "center"},
  }
  if nextLine ~= "" then w[#w + 1] = {text = nextLine, x = 8, y = 39, width = 276} end
  return w
end

app.render = function(e) update(e); return view() end
return app
