-- Name: Companion Matchday
-- Live Bundesliga matchday (CET/CEST kickoffs, finished/live/next behavior) with your active companion.
local CFG = (hub.config and hub.config()) or {}
local TEAM_ID = tonumber(CFG.team_id) or 87
local BASE = "https://api.openligadb.de/getmatchdata/bl1"
local url = BASE

local sin, abs = math.sin, math.abs
local function round(n) return math.floor(n + 0.5) end
local function ascii(s)
  return (tostring(s or ""):gsub("ä", "ae"):gsub("ö", "oe"):gsub("ü", "ue")
    :gsub("Ä", "Ae"):gsub("Ö", "Oe"):gsub("Ü", "Ue"):gsub("ß", "ss"))
end

local function toMin(y, mo, d, h, mi)
  local j = y - 1
  local a = 365 * j + j // 4 - j // 100 + j // 400 + d
  local lens = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}
  for i = 1, mo - 1 do a = a + lens[i] end
  if mo > 2 and y % 4 == 0 and (y % 100 ~= 0 or y % 400 == 0) then a = a + 1 end
  return a * 1440 + h * 60 + mi
end

local function parseIso(s)
  if not s then return nil end
  local y, mo, d, h, mi = s:match("^(%d%d%d%d)%-(%d%d)%-(%d%d)T(%d%d):(%d%d)")
  return y and toMin(tonumber(y), tonumber(mo), tonumber(d), tonumber(h), tonumber(mi)) or nil
end

local function isLeap(y) return y % 4 == 0 and (y % 100 ~= 0 or y % 400 == 0) end
local function mdays(y, m)
  local t = {31, isLeap(y) and 29 or 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}
  return t[m]
end
local function dow(y, m, d)
  if m < 3 then y, m = y - 1, m + 12 end
  return (d + (13 * (m + 1)) // 5 + y + y // 4 - y // 100 + y // 400 + 6) % 7
end
local function localKick(s)
  if not s then return nil end
  local y, m, d, h, mi = s:match("^(%d%d%d%d)%-(%d%d)%-(%d%d)T(%d%d):(%d%d)")
  if not y then return nil end
  y, m, d, h, mi = tonumber(y), tonumber(m), tonumber(d), tonumber(h), tonumber(mi)
  local cest = false
  if m > 3 and m < 10 then cest = true
  elseif m == 3 or m == 10 then
    local ls = 31 - dow(y, m, 31)
    cest = m == 3 and (d > ls or (d == ls and h >= 1)) or (d < ls or (d == ls and h < 1))
  end
  h = h + (cest and 2 or 1)
  if h >= 24 then
    h = h - 24; d = d + 1
    if d > mdays(y, m) then d = 1; m = m + 1; if m > 12 then m = 1; y = y + 1 end end
  end
  return string.format("%02d-%02d %02d:%02d %s", m, d, h, mi, cest and "CEST" or "CET"),
    string.format("%02d:%02d %s", h, mi, cest and "CEST" or "CET")
end

local pet = hub.avatar.load()
local games, idx, holdMs = {}, 1, 0
local req, status = nil, "Loading..."
local ticks, ageMs, prevS1, prevS2, moodState = 0, 0, nil, nil, "next"
local goalDir, goalTimer, goalFrame, shotX = nil, 0, 0, 50
local app = {interval = pet and pet.interval or 100}

local function triggerGoal(dir)
  goalDir = dir
  goalTimer = 126
  goalFrame = 0
  local ax = (pet and pet.anchor and pet.anchor().x) or 50
  shotX = math.max(32, math.min(68, ax))
end

local function matchStatus(m, nowMin)
  local d = m.kick and (nowMin - m.kick) or nil
  if m.done then return "FINAL", "finished" end
  if not d then return "TIME UNKNOWN", "next" end
  if d < 0 then
    local lbl = localKick(m.date) or ((m.date or ""):sub(6, 16):gsub("T", " ") .. " UTC")
    return lbl, "next"
  end
  if d <= 150 then
    local lbl = d < 45 and ("~" .. d .. "' LIVE")
      or d < 60 and "~HT LIVE"
      or d < 105 and ("~" .. (d - 15) .. "' LIVE")
      or "~90+' LIVE"
    return lbl, "live"
  end
  return "AWAITING RESULT", "finished"
end

local function syncMood(m, phase, scored)
  if not (pet and pet.set_mood) then return end
  local nextState = phase or "next"
  local cap = nil
  if m then
    local favHome, favAway = m.id1 == TEAM_ID, m.id2 == TEAM_ID
    local fav = favHome and m.s1 or favAway and m.s2 or nil
    local opp = favHome and m.s2 or favAway and m.s1 or nil
    if scored then
      nextState = "goal"
      cap = m.scorer and ("GOOOAL!! " .. m.scorer) or "GOOOAL!!"
    elseif phase == "finished" then
      if fav and opp and fav > opp then
        nextState = "fin_win"; cap = "Full time victory!!"
      elseif fav and opp and fav < opp then
        nextState = "fin_loss"; cap = "Tough loss..."
      else
        nextState = "fin_draw"; cap = "Full time!"
      end
    elseif phase == "live" then
      if fav and opp and fav > opp then nextState = "win"
      elseif fav and opp and fav < opp then nextState = "behind"
      else nextState = "live" end
    else
      nextState = "next"
      local _, hhmm = localKick(m.date)
      cap = hhmm and ("Kickoff " .. hhmm) or "Warming up..."
    end
  end
  if nextState == moodState and not scored then return end
  moodState = nextState
  if nextState == "goal" or nextState == "fin_win" then pet.set_mood("cheer", cap)
  elseif nextState == "win" then pet.set_mood("cheer")
  elseif nextState == "behind" or nextState == "fin_loss" then pet.set_mood("rain", cap)
  elseif nextState == "fin_draw" then pet.set_mood("sleep", cap)
  elseif nextState == "live" then pet.set_mood("hurry")
  else pet.set_mood("idle", cap) end
end

local function fetch()
  if req or not (hub.http and hub.http.get) then return end
  local id, err = hub.http.get(url)
  if id then req = id; ageMs = 0 else status = err or "Offline" end
end

local function parse(body)
  local list = hub.http.json_decode(body, true)
  if type(list) ~= "table" or #list == 0 then status = "No matches"; return end
  local first = list[1]
  -- Discover explicit matchday URL once so OpenLigaDB returns fresh live scores.
  if url == BASE and first.leagueSeason and first.group and first.group.groupOrderID then
    url = BASE .. "/" .. first.leagueSeason .. "/" .. first.group.groupOrderID
    ageMs = 30000
    return
  end
  local out = {}
  for _, m in ipairs(list) do
    if m.matchID and m.team1 and m.team2 then
      local best
      for _, r in ipairs(m.matchResults or {}) do
        if not best or (r.resultOrderID or 0) > (best.resultOrderID or 0) then best = r end
      end
      local s1, s2 = best and best.pointsTeam1, best and best.pointsTeam2
      local last = m.goals and m.goals[#m.goals]
      if not m.matchIsFinished and last and last.scoreTeam1 ~= nil then
        s1, s2 = last.scoreTeam1, last.scoreTeam2
      end
      out[#out + 1] = {
        id = m.matchID,
        id1 = m.team1.teamId,
        id2 = m.team2.teamId,
        t1 = ascii(m.team1.shortName and m.team1.shortName ~= "" and m.team1.shortName or m.team1.teamName),
        t2 = ascii(m.team2.shortName and m.team2.shortName ~= "" and m.team2.shortName or m.team2.teamName),
        s1 = s1, s2 = s2,
        done = m.matchIsFinished,
        date = m.matchDateTimeUTC,
        kick = parseIso(m.matchDateTimeUTC),
        scorer = last and last.goalGetterName and ascii(last.goalGetterName) or nil,
      }
    end
  end
  if #out == 0 then status = "No matches"; return end
  local prevId = games[idx] and games[idx].id
  games, status = out, nil
  if prevId then
    for i, g in ipairs(games) do if g.id == prevId then idx = i; break end end
  else
    -- Prefer favorite team on the current matchday, otherwise any live match.
    local now = hub.clock()
    local nowMin = toMin(now.year, now.month, now.day, now.hour, now.minute)
    idx = 1
    for i, g in ipairs(games) do
      local _, ph = matchStatus(g, nowMin)
      if ph == "live" then idx = i; break end
    end
    for i, g in ipairs(games) do
      if g.id1 == TEAM_ID or g.id2 == TEAM_ID then idx = i; break end
    end
  end
  local cur = games[idx]
  local scored = false
  if prevS1 ~= nil and cur.s1 ~= nil and cur.s2 ~= nil then
    if cur.s1 > prevS1 then
      scored = true; triggerGoal("right")
    elseif cur.s2 > prevS2 then
      scored = true; triggerGoal("left")
    end
  end
  if cur.s1 ~= nil and cur.s2 ~= nil then prevS1, prevS2 = cur.s1, cur.s2 end
  local now = hub.clock()
  local _, ph = matchStatus(cur, toMin(now.year, now.month, now.day, now.hour, now.minute))
  syncMood(cur, ph, scored)
end

fetch()

local function update(e)
  if e == "left" and #games > 0 then
    idx = (idx - 2) % #games + 1; holdMs = 15000; prevS1, prevS2 = nil, nil; goalTimer = 0
    local now = hub.clock()
    local _, ph = matchStatus(games[idx], toMin(now.year, now.month, now.day, now.hour, now.minute))
    syncMood(games[idx], ph, false)
    return
  elseif e == "right" and #games > 0 then
    idx = idx % #games + 1; holdMs = 15000; prevS1, prevS2 = nil, nil; goalTimer = 0
    local now = hub.clock()
    local _, ph = matchStatus(games[idx], toMin(now.year, now.month, now.day, now.hour, now.minute))
    syncMood(games[idx], ph, false)
    return
  elseif e == "select" then
    fetch(); return
  elseif e ~= "tick" then return end

  local dt = app.interval or 100
  ticks, ageMs = ticks + 1, ageMs + dt
  if goalTimer > 0 then
    goalTimer = goalTimer - 1
    goalFrame = (goalFrame + 1) % 42
    if goalFrame == 0 then
      local ax = (pet and pet.anchor and pet.anchor().x) or 50
      shotX = math.max(32, math.min(68, ax))
    end
  end
  if holdMs > 0 then holdMs = math.max(0, holdMs - dt) end
  if req then
    local r = hub.http.poll(req)
    if r then
      req = nil
      if r.status == 200 and r.body then parse(r.body)
      else status = "Retained" end
    end
  elseif ageMs >= 30000 then
    fetch()
  end
  local isFin = moodState == "fin_win" or moodState == "fin_loss" or moodState == "fin_draw"
  local isNext = moodState == "next"
  if pet then
    local fx
    if goalTimer > 0 then
      fx = goalDir == "right" and 84 or 16
    elseif isFin then
      fx = 50
    elseif isNext then
      fx = 50 + sin(ticks * 0.05) * 10
    elseif moodState == "live" or moodState == "win" then
      fx = 50 + sin(ticks * 0.07) * 24
    else
      fx = 50
    end
    pet.step("tick", {embedded = true, no_props = true, ambient = (isNext or moodState == "fin_draw"), focus_x = fx})
  end
  app.interval = pet and pet.interval or 100
end

local function view()
  local cols, scale = 100, 4
  local rows = math.min(73, (hub.height - 20) // scale)
  local ground = rows - 2
  local D = hub.draw
  local useD = D and (not pet or pet.draw_rig ~= nil)
  local g, span, oval
  if useD then
    D.begin(cols, rows)
    span, oval = D.span, D.oval
  else
    g = {}
    for i = 1, rows do g[i] = string.rep("0", cols) end
    span = function(y, a, b, ink)
      y, a, b = round(y), math.max(1, round(a)), math.min(cols, round(b))
      if g[y] and a <= b then
        g[y] = g[y]:sub(1, a - 1) .. string.rep(ink or "1", b - a + 1) .. g[y]:sub(b + 1)
      end
    end
    oval = function(cx, cy, rx, ry, ink)
      for y = math.ceil(cy - ry), math.floor(cy + ry) do
        local dx = rx * math.sqrt(math.max(0, 1 - ((y - cy) / ry) ^ 2))
        span(y, cx - dx, cx + dx, ink)
      end
    end
  end

  -- Pitch turf line with mowed grass ticks & center kick-off spot.
  span(ground, 1, cols)
  for x = 2, cols - 1, 5 do span(ground + 1, x, x + 1) end
  span(ground - 1, 50, 51)

  -- Goals on BOTH sides (left = Home's goal, right = Away's goal), with net shake when scored!
  local gtop = ground - 17
  local activeGoal = goalTimer > 0 and goalDir or nil
  local crossed = activeGoal and goalFrame >= 14
  local netHit = activeGoal and goalFrame >= 14 and goalFrame <= 26

  local NET_PAT = {"101010101010", "010010010010", "001001001001"}
  local function drawGoal(side)
    local isLeft = side == "left"
    local hit = netHit and activeGoal == side
    local bulge = hit and round(sin((goalFrame - 14) * 1.1) * 1.4) or 0
    local post = isLeft and 11 or 89
    local roofEnd = isLeft and 5 or 96
    local sh = hit and (goalFrame % 2) or 0
    for y = gtop + 1, ground - 1 do
      local frac = (y - gtop) / 17
      local back = isLeft and math.max(1, round(5 - frac * 4 - math.max(0, bulge)))
        or math.min(cols, round(96 + frac * 4 + math.max(0, bulge)))
      local pat = NET_PAT[((y - gtop + sh) % 3) + 1]
      if useD then
        if isLeft then
          span(y, back, back); span(y, post, post + 1)
          for x = back + 1, post - 1 do
            local idx = x - back + sh
            if pat:sub(idx, idx) == "1" then span(y, x, x) end
          end
        else
          span(y, post, post + 1); span(y, back, back)
          for x = post + 2, back - 1 do
            local idx = x - post - 1 + sh
            if pat:sub(idx, idx) == "1" then span(y, x, x) end
          end
        end
      else
        local row = g[y]
        if row then
          if isLeft then
            local w = math.max(0, post - back - 1)
            local seg = "1" .. pat:sub(1 + sh, w + sh) .. "11"
            g[y] = row:sub(1, back - 1) .. seg .. row:sub(back + #seg)
          else
            local w = math.max(0, back - post - 2)
            local seg = "11" .. pat:sub(1 + sh, w + sh) .. "1"
            g[y] = row:sub(1, post - 1) .. seg .. row:sub(post + #seg)
          end
        end
      end
    end
    if isLeft then
      span(gtop, roofEnd, post + 1); span(gtop + 1, roofEnd, post + 1)
    else
      span(gtop, post, roofEnd); span(gtop + 1, post, roofEnd)
    end
  end
  drawGoal("left")
  drawGoal("right")

  -- Draw active companion on the pitch (no_props hides desk pots/cans/branches on the grass).
  if useD then
    if pet and pet.draw_rig then
      pet.draw_rig({cols = cols, ground = ground, no_floor = true, no_sky = true, no_props = true})
      if hub.rig and hub.rig.draw_prop then hub.rig.draw_prop(ground) end
    end
  elseif pet and pet.draw_into then
    pet.draw_into(g, {cols = cols, ground = ground, no_floor = true, no_sky = true, no_props = true})
  end

  local bx, by = 50, ground - 3.5
  local trail = nil
  if activeGoal then
    local f = goalFrame
    local toRight = activeGoal == "right"
    local lineX = toRight and 89 or 12
    local netX = toRight and 95 or 6
    if f <= 14 then
      -- Fast kicked arc from companion/midfield straight across the goal line!
      local u = f / 14
      bx = shotX + (lineX - shotX) * u
      by = ground - 4 - sin(u * math.pi * 0.85) * 14
      trail = {}
      for k = 1, 3 do
        local tu = math.max(0, u - k * 0.09)
        trail[k] = {shotX + (lineX - shotX) * tu, ground - 4 - sin(tu * math.pi * 0.85) * 14}
      end
    elseif f <= 20 then
      -- Crossing the goal line into the back of the net!
      local u = (f - 14) / 6
      bx = lineX + (netX - lineX) * u
      by = ground - 10 + u * 3
    else
      -- Dropping & bouncing inside the scored net!
      local u = (f - 20) / 22
      bx = netX
      local bounce = abs(sin(u * math.pi * 2.2)) * (1 - u) * 7
      by = ground - 3.5 - bounce
    end
    -- Goal-line crossing starburst right as the ball crosses the line!
    if f >= 13 and f <= 22 then
      local r = 3.5 + (f - 13) * 0.55
      local gy = ground - 10
      for i = 0, 7 do
        local a = i * math.pi / 4 + f * 0.15
        local sx = lineX + math.cos(a) * r
        local sy = gy + sin(a) * r
        span(sy, sx, sx)
      end
    end
  elseif moodState == "live" or moodState == "win" then
    bx = 50 + sin(ticks * 0.07) * 24
    by = ground - 3.5 - abs(sin(ticks * 0.25)) * 5
  elseif moodState == "fin_win" or moodState == "fin_loss" or moodState == "fin_draw" or moodState == "behind" then
    bx = 50
    by = ground - 3.5
  else
    bx = 50 + sin(ticks * 0.05) * 8
    by = ground - 3.5 - abs(sin(ticks * 0.2)) * 2.5
  end

  if trail then
    for _, pt in ipairs(trail) do span(pt[2], pt[1], pt[1]) end
  end
  oval(bx, by, 3.3, 3.3)
  oval(bx, by, 2.1, 2.1, "0")
  oval(bx + sin(ticks * 0.3) * 0.9, by, 0.9, 0.9)

  if activeGoal or moodState == "win" or moodState == "fin_win" then
    for i = 1, 7 do
      local cx = (i * 13 + ticks * 2) % 76 + 12
      local cy = 13 + (ticks + i * 5) % 12
      span(cy, cx, cx + (i % 2))
    end
  end

  local m = games[idx]
  local score, sub = "BUNDESLIGA", status or ""
  if m then
    local now = hub.clock()
    local st = matchStatus(m, toMin(now.year, now.month, now.day, now.hour, now.minute))
    score = m.t1 .. " " .. (m.s1 or "-") .. ":" .. (m.s2 or "-") .. " " .. m.t2
    if activeGoal and m.scorer then
      sub = "GOAL! " .. m.scorer .. " | " .. st
    else
      sub = st .. " (" .. idx .. "/" .. #games .. ")" .. (status and (" | " .. status) or "")
    end
  end
  local cap = (pet and pet.caption and pet.caption()) or ""
  local gridW = {type = "grid", x = 0, y = 0, cols = cols, rows = rows, scale = scale}
  if useD then
    if D.direct then gridW.draw_buf = true else gridW.cells = D.cells() end
  else
    gridW.cells = table.concat(g)
  end
  local widgets = {
    gridW,
    {text = score, x = 0, y = 6, width = hub.width, align = "center", scale = 2},
    {text = sub, x = 0, y = 28, width = hub.width, align = "center"},
    {text = cap, x = 8, y = hub.height - 16, width = hub.width - 16, align = "center"},
  }
  -- Flashing "GOAL!" callout right above whichever goal the ball just crossed into!
  if crossed and (goalFrame % 6 < 4) then
    local gxPx = activeGoal == "left" and 4 or (hub.width - 68)
    local gyPx = gtop * scale - 20
    widgets[#widgets + 1] = {type = "rect", x = gxPx, y = gyPx, width = 64, height = 18}
    widgets[#widgets + 1] = {text = "GOAL!", x = gxPx, y = gyPx + 2, width = 64, align = "center", inverse = 1}
  end
  return widgets
end

app.render = function(e) update(e); return view() end
return app
