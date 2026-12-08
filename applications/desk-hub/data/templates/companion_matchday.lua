-- Name: Companion Matchday
-- Live Bundesliga matchday (CET/CEST kickoffs, finished/live/next behavior) with reactive companion & AI.
local CFG = (hub.config and hub.config()) or {}
local TEAM_ID = tonumber(CFG.team_id) or 87
local BASE = "https://api.openligadb.de/getmatchdata/bl1"
local url, ISO = BASE, "^(%d%d%d%d)%-(%d%d)%-(%d%d)T(%d%d):(%d%d)"
local M = math
local sin, cos, abs, fl, mx, mn, pi = M.sin, M.cos, M.abs, M.floor, M.max, M.min, M.pi
local D, RG, AI, tn = hub.draw, hub.rig, hub.ai, tonumber
local function rd(n) return fl(n + 0.5) end
local function ascii(s)
  return (tostring(s or ""):gsub("ä", "ae"):gsub("ö", "oe"):gsub("ü", "ue")
    :gsub("Ä", "Ae"):gsub("Ö", "Oe"):gsub("Ü", "Ue"):gsub("ß", "ss"))
end
local function dy(y, m, d)
  if m <= 2 then y, m = y - 1, m + 12 end
  return 365 * y + y // 4 - y // 100 + y // 400 + (153 * m - 457) // 5 + d - 719469
end
local function parseIso(s)
  local y, m, d, h, i = (s or ""):match(ISO)
  return y and (dy(tn(y), tn(m), tn(d)) * 1440 + tn(h) * 60 + tn(i)) or nil
end
local function localKick(s)
  local y, m, d, h, i = (s or ""):match(ISO); if not y then return nil end
  y, m, d, h, i = tn(y), tn(m), tn(d), tn(h), tn(i)
  local cest = m > 3 and m < 10
  if m == 3 or m == 10 then
    local ls = 31 - (dy(y, m, 31) + 4) % 7
    cest = m == 3 and (d > ls or d == ls and h >= 1) or (d < ls or d == ls and h < 1)
  end
  h = h + (cest and 2 or 1)
  local DM = {31, (y % 4 == 0 and (y % 100 ~= 0 or y % 400 == 0)) and 29 or 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31}
  if h >= 24 then h, d = h - 24, d + 1; if d > DM[m] then d, m = 1, m + 1; if m > 12 then m, y = 1, y + 1 end end end
  return string.format("%02d-%02d %02d:%02d %s", m, d, h, i, cest and "CEST" or "CET"),
    string.format("%02d:%02d %s", h, i, cest and "CEST" or "CET")
end

local pet = hub.avatar.load()
local games, idx, holdMs, req, status = {}, 1, 0, nil, "Loading..."
local ticks, ageMs, prevS1, prevS2, moodState = 0, 0, nil, nil, "next"
local goalDir, goalTimer, goalFrame, shotX = nil, 0, 0, 50
local aiCool, aiBeat, aiStep = 0, {t = 0}, 0
local app = {interval = pet and pet.interval or 100}

local function matchStatus(m, nowMin)
  local d = m.kick and (nowMin - m.kick) or nil
  if m.done then return "FINAL", "finished" end
  if not d then return "TIME UNKNOWN", "next" end
  if d < 0 then return localKick(m.date) or ((m.date or ""):sub(6, 16):gsub("T", " ") .. " UTC"), "next" end
  if d <= 150 then
    local lbl = d < 45 and ("~" .. d .. "' LIVE") or d < 60 and "~HT LIVE"
      or d < 105 and ("~" .. (d - 15) .. "' LIVE") or "~90+' LIVE"
    return lbl, "live"
  end
  return "AWAITING RESULT", "finished"
end
local function favInfo(m)
  if not m then return nil, nil, nil end
  local fh, fa = m.id1 == TEAM_ID, m.id2 == TEAM_ID
  return fh and m.s1 or fa and m.s2 or nil, fh and m.s2 or fa and m.s1 or nil, fh and m.t1 or fa and m.t2 or m.t1
end
local function curTag()
  local m = games[idx]; return "m:" .. (m and m.id or 0) .. ":" .. moodState
end
local function aiCtx(m)
  if not m then return "app=matchday;tag=" .. curTag() .. ";cue=open;state=loading" end
  local fav, opp, fname = favInfo(m)
  local cue = (moodState == "goal" or moodState == "win" or moodState == "fin_win") and "cheer"
    or (moodState == "behind" or moodState == "fin_loss" or moodState == "goal_opp") and "sad"
    or moodState == "live" and "worried" or moodState == "fin_draw" and "quiet" or "open"
  return string.format("app=matchday;tag=%s;cue=%s;fav=%s;match=%s %s:%s %s;state=%s%s;stage=goals_11_89,ball_50",
    curTag(), cue, fname or "fav", m.t1, tostring(m.s1 or "-"), tostring(m.s2 or "-"), m.t2,
    moodState, (fav and opp and fav < opp) and ";losing=1" or "")
end
local function syncMood(m, phase, scored, favScored)
  if not (pet and pet.set_mood) then return end
  local ns, cap = phase or "next", nil
  if m then
    local fav, opp, fname = favInfo(m)
    if scored then
      if favScored == false then ns, cap = "goal_opp", m.scorer and ("Oh no! " .. m.scorer .. "...") or "Opponent scored..."
      else ns, cap = "goal", m.scorer and ("GOOOAL!! " .. m.scorer) or "GOOOAL!!" end
    elseif phase == "finished" then
      if fav and opp and fav > opp then ns, cap = "fin_win", "Victory! " .. m.s1 .. ":" .. m.s2 .. "!!"
      elseif fav and opp and fav < opp then ns, cap = "fin_loss", "Tough loss " .. m.s1 .. ":" .. m.s2 .. "..."
      else ns, cap = "fin_draw", "Full time " .. (m.s1 or "-") .. ":" .. (m.s2 or "-") end
    elseif phase == "live" then
      if fav and opp and fav > opp then ns, cap = "win", fname .. " leading " .. fav .. ":" .. opp .. "!"
      elseif fav and opp and fav < opp then ns, cap = "behind", "Down " .. fav .. ":" .. opp .. "... come on!"
      else ns, cap = "live", "Tied " .. (m.s1 or 0) .. ":" .. (m.s2 or 0) .. " | Tense!" end
    else
      local _, hhmm = localKick(m.date); ns, cap = "next", hhmm and ("Kickoff " .. hhmm) or "Warming up..."
    end
  end
  if ns == moodState and not scored then return end
  moodState = ns; aiBeat = {t = 0}; aiCool = mx(aiCool, 10)
  local md0 = (ns == "goal" or ns == "fin_win" or ns == "win") and "cheer"
    or (ns == "goal_opp" or ns == "behind" or ns == "fin_loss") and "sad"
    or ns == "fin_draw" and "calm" or ns == "live" and "worried" or "idle"
  pet.set_mood(md0, cap)
end
local function triggerGoal(dir)
  goalDir, goalTimer, goalFrame = dir, 126, 0
  shotX = mx(32, mn(68, (pet and pet.anchor and pet.anchor().x) or 50))
end
local function fetch()
  if req or not (hub.http and hub.http.get) then return end
  local id, err = hub.http.get(url)
  if id then req = id; ageMs = 0
  elseif err and err:find("running", 1, true) then status = "Loading..."; ageMs = 29000
  else status = err or "Offline" end
end
local function nowM()
  local n = hub.clock(); return dy(n.year, n.month, n.day) * 1440 + n.hour * 60 + n.minute
end
local function parse(body)
  local list = hub.http.json_decode(body, true)
  if type(list) ~= "table" or #list == 0 then status = "No matches"; return end
  local first = list[1]
  if url == BASE and first.leagueSeason and first.group and first.group.groupOrderID then
    url = BASE .. "/" .. first.leagueSeason .. "/" .. first.group.groupOrderID; ageMs = 30000; return
  end
  local out = {}
  for _, m in ipairs(list) do
    if m.matchID and m.team1 and m.team2 then
      local best
      for _, r in ipairs(m.matchResults or {}) do if not best or (r.resultOrderID or 0) > (best.resultOrderID or 0) then best = r end end
      local s1, s2 = best and best.pointsTeam1, best and best.pointsTeam2
      local last = m.goals and m.goals[#m.goals]
      if not m.matchIsFinished and last and last.scoreTeam1 ~= nil then s1, s2 = last.scoreTeam1, last.scoreTeam2 end
      out[#out + 1] = {
        id = m.matchID, id1 = m.team1.teamId, id2 = m.team2.teamId,
        t1 = ascii(m.team1.shortName ~= "" and m.team1.shortName or m.team1.teamName),
        t2 = ascii(m.team2.shortName ~= "" and m.team2.shortName or m.team2.teamName),
        s1 = s1, s2 = s2, done = m.matchIsFinished, date = m.matchDateTimeUTC,
        kick = parseIso(m.matchDateTimeUTC),
        scorer = last and last.goalGetterName and ascii(last.goalGetterName) or nil,
      }
    end
  end
  if #out == 0 then status = "No matches"; return end
  local prevId = games[idx] and games[idx].id; games, status = out, nil
  if prevId then
    for i, g in ipairs(games) do if g.id == prevId then idx = i; break end end
  else
    local nm = nowM(); idx = 1
    for i, g in ipairs(games) do local _, ph = matchStatus(g, nm); if ph == "live" then idx = i; break end end
    for i, g in ipairs(games) do if g.id1 == TEAM_ID or g.id2 == TEAM_ID then idx = i; break end end
  end
  local cur, scored, favScored = games[idx], false, nil
  if prevS1 ~= nil and cur.s1 ~= nil and cur.s2 ~= nil then
    if cur.s1 > prevS1 then
      scored = true; triggerGoal("right")
      if cur.id1 == TEAM_ID then favScored = true elseif cur.id2 == TEAM_ID then favScored = false end
    elseif cur.s2 > prevS2 then
      scored = true; triggerGoal("left")
      if cur.id2 == TEAM_ID then favScored = true elseif cur.id1 == TEAM_ID then favScored = false end
    end
  end
  if cur.s1 ~= nil and cur.s2 ~= nil then prevS1, prevS2 = cur.s1, cur.s2 end
  if scored and AI and AI.event then AI.event(favScored == false and "loss" or "goal") end
  local _, ph = matchStatus(cur, nowM())
  syncMood(cur, ph, scored, favScored)
end
fetch()
local function pollAI()
  if not (AI and AI.enabled and AI.enabled() and ticks >= 20) then return end
  local b = AI.poll()
  if type(b) == "table" and b.caption then
    if not b.tag or b.tag == curTag() then
      if pet and pet.set_mood then pet.set_mood(b.act or b.mood, b.caption) end
      if b.choreo and RG and RG.play_choreo then RG.play_choreo(b.choreo, b.focus_x or 50, b.caption) end
      b.t = 46; aiBeat = b; aiStep = 1
    end
  elseif aiCool <= 0 and #games > 0 and AI.request(aiCtx(games[idx])) then aiCool = 320 end
end
local function update(e)
  if (e == "left" or e == "right") and #games > 0 then
    idx = e == "left" and ((idx - 2) % #games + 1) or (idx % #games + 1)
    holdMs, prevS1, prevS2, goalTimer = 15000, nil, nil, 0
    local _, ph = matchStatus(games[idx], nowM())
    syncMood(games[idx], ph, false, nil); aiCool = mn(aiCool, 12); return
  elseif e == "select" then fetch(); return
  elseif e ~= "tick" then return end
  local dt = app.interval or 100
  ticks, ageMs = ticks + 1, ageMs + dt
  if aiCool > 0 then aiCool = aiCool - 1 end
  if aiBeat.t > 0 then
    aiBeat.t = aiBeat.t - 1
    if aiBeat.t == 0 then
      if aiStep == 1 and aiBeat.next_caption then
        aiStep, aiBeat.t = 2, 48
        if pet and pet.set_mood then pet.set_mood(aiBeat.next_act or aiBeat.next_mood or "idle", aiBeat.next_caption) end
        if aiBeat.next_choreo and RG and RG.play_choreo then
          RG.play_choreo(aiBeat.next_choreo, aiBeat.next_x or aiBeat.focus_x or 50, aiBeat.next_caption)
        end
      else
        aiStep = 0; local m = games[idx]
        if m then local _, ph = matchStatus(m, nowM()); moodState = "_reset"; syncMood(m, ph, false, nil) end
      end
    end
  end
  if goalTimer > 0 then
    goalTimer = goalTimer - 1; goalFrame = (goalFrame + 1) % 42
    if goalFrame == 0 then shotX = mx(32, mn(68, (pet and pet.anchor and pet.anchor().x) or 50)) end
  end
  if holdMs > 0 then holdMs = mx(0, holdMs - dt) end
  if req then
    local r = hub.http.poll(req)
    if r then req = nil; if r.status == 200 and r.body then parse(r.body) else status = "Retained" end end
  elseif ageMs >= 30000 then fetch() end
  pollAI()
  local isNext = moodState == "next"
  local ballX = (moodState == "live" or moodState == "win") and (50 + sin(ticks * 0.07) * 22)
    or (isNext and (50 + sin(ticks * 0.05) * 8) or 50)
  if pet then
    pet.step("tick", {
      embedded = true, no_props = true, no_sky = true,
      ambient = (isNext or moodState == "fin_draw"),
      focus_x = goalTimer > 0 and (goalDir == "right" and 72 or 28) or 50,
      look_x = goalTimer > 0 and (goalDir == "right" and 90 or 10) or ballX,
    })
  end
  app.interval = pet and pet.interval or 100
end
local NET_PAT = {"101010101010", "010010010010", "001001001001"}
local function view()
  local cols, scale = 100, 4
  local rows = mn(73, (hub.height - 20) // scale)
  local ground = rows - 2; local gtop = ground - 17
  D.begin(cols, rows); local span, oval = D.span, D.oval
  span(ground, 1, cols); for x = 2, cols - 1, 5 do span(ground + 1, x, x + 1) end; span(ground - 1, 50, 51)
  local activeGoal = goalTimer > 0 and goalDir or nil
  local crossed, netHit = activeGoal and goalFrame >= 14, activeGoal and goalFrame >= 14 and goalFrame <= 26
  local function drawGoal(side)
    local isL = side == "left"; local hit = netHit and activeGoal == side
    local bulge = hit and rd(sin((goalFrame - 14) * 1.1) * 1.4) or 0
    local post, roof, sh = isL and 11 or 89, isL and 5 or 96, hit and (goalFrame % 2) or 0
    for y = gtop + 1, ground - 1 do
      local frac = (y - gtop) / 17
      local back = isL and mx(1, rd(5 - frac * 4 - mx(0, bulge))) or mn(cols, rd(96 + frac * 4 + mx(0, bulge)))
      local pat = NET_PAT[((y - gtop + sh) % 3) + 1]
      local a, b = isL and (back + 1) or (post + 2), isL and (post - 1) or (back - 1)
      local baseX = isL and back or (post + 1)
      span(y, back, back); span(y, post, post + 1)
      for x = a, b do local k = x - baseX + sh; if pat:sub(k, k) == "1" then span(y, x, x) end end
    end
    local r1, r2 = isL and roof or post, isL and (post + 1) or roof
    span(gtop, r1, r2); span(gtop + 1, r1, r2)
  end
  drawGoal("left"); drawGoal("right")
  if pet and pet.draw_rig then pet.draw_rig({cols = cols, ground = ground, no_floor = true, no_sky = true, no_props = true}) end
  local bx, by, trail = 50, ground - 3.5, nil
  if activeGoal then
    local f, toR = goalFrame, activeGoal == "right"
    local lineX, netX = toR and 89 or 12, toR and 95 or 6
    if f <= 14 then
      local u = f / 14; bx, by, trail = shotX + (lineX - shotX) * u, ground - 4 - sin(u * pi * 0.85) * 14, {}
      for k = 1, 3 do local tu = mx(0, u - k * 0.09); trail[k] = {shotX + (lineX - shotX) * tu, ground - 4 - sin(tu * pi * 0.85) * 14} end
    elseif f <= 20 then
      local u = (f - 14) / 6; bx, by = lineX + (netX - lineX) * u, ground - 10 + u * 3
    else
      local u = (f - 20) / 22; bx, by = netX, ground - 3.5 - abs(sin(u * pi * 2.2)) * (1 - u) * 7
    end
    if f >= 13 and f <= 22 then
      local r, gy = 3.5 + (f - 13) * 0.55, ground - 10
      for i = 0, 7 do local a = i * pi / 4 + f * 0.15; span(gy + sin(a) * r, lineX + cos(a) * r, lineX + cos(a) * r) end
    end
  elseif moodState == "live" or moodState == "win" then
    bx, by = 50 + sin(ticks * 0.07) * 22, ground - 3.5 - abs(sin(ticks * 0.25)) * 5
  elseif moodState == "next" then
    bx, by = 50 + sin(ticks * 0.05) * 8, ground - 3.5 - abs(sin(ticks * 0.2)) * 2.5
  end
  if trail then for _, p in ipairs(trail) do span(p[2], p[1], p[1]) end end
  oval(bx, by, 3.3, 3.3); oval(bx, by, 2.1, 2.1, "0"); oval(bx + sin(ticks * 0.3) * 0.9, by, 0.9, 0.9)
  if (activeGoal and moodState ~= "goal_opp") or moodState == "win" or moodState == "fin_win" then
    for i = 1, 7 do local cx, cy = (i * 13 + ticks * 2) % 76 + 12, 13 + (ticks + i * 5) % 12; span(cy, cx, cx + (i % 2)) end
  end
  local m, score, sub = games[idx], "BUNDESLIGA", status or ""
  if m then
    local st = matchStatus(m, nowM())
    score = m.t1 .. " " .. (m.s1 or "-") .. ":" .. (m.s2 or "-") .. " " .. m.t2
    sub = (activeGoal and m.scorer) and ("GOAL! " .. m.scorer .. " | " .. st)
      or (st .. " (" .. idx .. "/" .. #games .. ")" .. (status and (" | " .. status) or ""))
  end
  local gW = {type = "grid", x = 0, y = 0, cols = cols, rows = rows, scale = scale}
  if D.direct then gW.draw_buf = true else gW.cells = D.cells() end
  local W = {
    gW,
    {text = score, x = 0, y = 6, width = hub.width, align = "center", scale = 2},
    {text = sub, x = 0, y = 28, width = hub.width, align = "center"},
    {text = (pet and pet.caption and pet.caption()) or "", x = 8, y = hub.height - 16, width = hub.width - 16, align = "center"},
  }
  if crossed and (goalFrame % 6 < 4) then
    local gx, gy = activeGoal == "left" and 4 or (hub.width - 68), gtop * scale - 20
    W[#W + 1] = {type = "rect", x = gx, y = gy, width = 64, height = 18}
    W[#W + 1] = {text = "GOAL!", x = gx, y = gy + 2, width = 64, align = "center", inverse = 1}
  end
  return W
end
app.render = function(e) update(e); return view() end
return app
