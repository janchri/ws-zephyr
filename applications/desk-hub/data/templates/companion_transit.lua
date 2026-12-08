-- Name: Companion Transit
-- Live Munich MVG departures with smooth vehicle motion, urgent companion alerts & AI storytelling.
local CFG = (hub.config and hub.config()) or {}
local STOP_ID = CFG.stop_id or "de:09162:8"
local STOP_NAME = CFG.stop_name or "DONNERSBERGERBR."
local BASE = "https://www.mvg.de/api/bgw-pt/v3/departures?globalId=" .. STOP_ID .. "&limit=12&transportTypes="
local FILTERS = {{"BUS,SBAHN", "ALL"}, {"BUS", "BUS"}, {"SBAHN", "S-BAHN"}}

local M = math
local sin, fl, mx, mn = M.sin, M.floor, M.max, M.min
local D, RG, AI = hub.draw, hub.rig, hub.ai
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
local departX, aiCool, aiBeat, aiStep, lastTag = 70, 0, {t = 0}, 0, ""
local app = {interval = pet and pet.interval or 100}

local function depMinutes(d)
  local now = epochSec(hub.clock())
  local ms = (d.realtime and d.rtMs) or d.planMs or 0
  return mx(0, fl((ms // 1000 - now + 30) / 60))
end

local function vehX(mins)
  if mins == 0 then
    return departX
  elseif mins <= 2 then
    return 70
  elseif mins <= 5 then
    return 18 + (5 - mins) * 14 + sin(ticks * 0.25) * 1.2
  else
    return 12 + sin(ticks * 0.08) * 2.5
  end
end

local function curTag(d)
  if not d then return "t:none" end
  local m = depMinutes(d)
  local band = m == 0 and "0" or m <= 2 and "2" or m <= 5 and "5" or (d.delay >= 5 and "del" or "wait")
  return "t:" .. d.label .. ":" .. band
end

local function aiCtx(d)
  if not d then return "app=transit;tag=t:none;cue=open;stop=" .. STOP_NAME end
  local m = depMinutes(d)
  local cue = m <= 2 and "panic" or m <= 5 and "hurry" or (d.delay >= 5 and "worried" or "open")
  return string.format(
    "app=transit;tag=%s;cue=%s;stop=%s;line=%s;dest=%s;departs_in=%dm;delay=+%dm;stage=sign_92",
    curTag(d), cue, STOP_NAME, d.label, d.dest, m, d.delay or 0)
end

local function syncMood(d)
  if not (pet and pet.set_mood) then return end
  if fltTimer > 0 then pet.set_mood("cheer", "Checking " .. FILTERS[filterIdx][2] .. "!"); return end
  if not d then pet.set_mood("idle", "Checking MVG..."); return end
  local m = depMinutes(d)
  if m == 0 then
    pet.set_mood("panic", d.label .. " LEAVING NOW!!")
  elseif m <= 2 then
    pet.set_mood("panic", "RUN!! " .. d.label .. " in " .. m .. "m!!")
  elseif m <= 5 then
    pet.set_mood("hurry", "Grab keys! " .. d.label .. " in " .. m .. "m!")
  elseif d.delay and d.delay >= 5 then
    pet.set_mood("worried", "MVG delay +" .. d.delay .. "m on " .. d.label)
  else
    pet.set_mood("idle", "Waiting for " .. d.label .. " (" .. m .. "m)")
  end
  local tag = curTag(d)
  if tag ~= lastTag then
    lastTag = tag; aiBeat = {t = 0}; aiCool = mn(aiCool, 8)
    if m <= 2 and AI and AI.event then AI.event("rush") end
  end
end

local function fetch()
  if req or not (hub.http and hub.http.get) then return end
  local id, err = hub.http.get(BASE .. FILTERS[filterIdx][1])
  if id then req = id; ageMs = 0
  elseif err and err:find("running", 1, true) then status = "Loading..."; ageMs = 44000
  else status = err or "Offline" end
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
  local d = deps[idx]
  local mins = d and depMinutes(d) or 9
  if mins == 0 then
    departX = departX + 2.2
    if departX > 106 then departX = -22 end
  else
    departX = 70
  end

  if aiCool > 0 then aiCool = aiCool - 1 end
  if aiBeat.t > 0 then
    aiBeat.t = aiBeat.t - 1
    if aiBeat.t == 0 then
      if aiStep == 1 and aiBeat.next_caption then
        aiStep = 2; aiBeat.t = 48
        if pet and pet.set_mood then
          pet.set_mood(aiBeat.next_act or aiBeat.next_mood or "idle", aiBeat.next_caption)
        end
        if aiBeat.next_choreo and RG and RG.play_choreo then
          RG.play_choreo(aiBeat.next_choreo, aiBeat.next_x or aiBeat.focus_x or 62, aiBeat.next_caption)
        end
      else
        aiStep = 0; syncMood(d)
      end
    end
  end
  if AI and AI.enabled and AI.enabled() and ticks >= 20 then
    local b = AI.poll()
    if type(b) == "table" and b.caption then
      if not b.tag or b.tag == curTag(d) then
        if pet and pet.set_mood then pet.set_mood(b.act or b.mood, b.caption) end
        if b.choreo and RG and RG.play_choreo then
          RG.play_choreo(b.choreo, b.focus_x or 62, b.caption)
        end
        b.t = 46; aiBeat = b; aiStep = 1
      end
    elseif aiCool <= 0 and d and AI.request(aiCtx(d)) then
      aiCool = 300
    end
  end

  if holdMs > 0 then holdMs = mx(0, holdMs - dt) end
  if fltTimer > 0 then fltTimer = fltTimer - 1; if fltTimer == 0 then syncMood(d) end end
  if #deps > 1 and holdMs == 0 and cycleMs >= 6000 then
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

  local delayed = d and d.delay and d.delay >= 5
  local vx = vehX(mins)
  if pet then
    local isBus = not (d and d.kind == "SBAHN")
    local ax = (isBus and vx >= -4 and vx <= 92) and (vx + 8) or nil
    local fx = isBus and (mins <= 2 and 46 or 72)
      or mins == 0 and mn(66, mx(34, vx - 6))
      or mins <= 2 and 62
      or delayed and 68 or 64
    pet.step("tick", {
      embedded = true, no_props = true, no_sky = true,
      ambient = (fltTimer == 0 and mins > 5 and not delayed),
      focus_x = fx, avoid_x = ax, look_x = 92,
    })
  end
  app.interval = pet and pet.interval or 100
end

local function view()
  local cols, scale, W, H, GY = 100, 4, hub.width, hub.height, 96
  local rows = mn(52, (H - GY - 18) // scale)
  local ground = rows - 2
  D.begin(cols, rows)
  local span, rect, oval = D.span, D.rect, D.oval

  span(ground, 1, cols)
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

  if pet and pet.draw_rig then
    pet.draw_rig({cols = cols, ground = ground, no_floor = true, no_sky = true, no_props = true})
  end

  local gridW = {type = "grid", x = 0, y = GY, cols = cols, rows = rows, scale = scale}
  if D.direct then gridW.draw_buf = true else gridW.cells = D.cells() end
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
      for k = 1, mn(2, #deps - 1) do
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
