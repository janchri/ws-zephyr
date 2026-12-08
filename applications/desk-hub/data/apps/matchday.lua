-- Name: Bundesliga
-- Living Home card: Bundesliga Matchday (OpenLigaDB)
local M = math
local sin, abs, pi, fl, mx, mn = M.sin, M.abs, M.pi, M.floor, M.max, M.min
local D, TM, TX = hub.draw, hub.time, hub.text
local CFG = (hub.config and hub.config()) or {}
local TEAM_ID = tonumber(CFG.team_id) or 87
local TZ = CFG.tz or "CET"
local BASE = "https://api.openligadb.de/getmatchdata/bl1"

local url = BASE
local age = 600
local match = nil
local is_matchday = false
local prev_s1, prev_s2 = nil, nil
local goal_timer, goal_frame, goal_dir, shot_x = 0, 0, 1, 50
local sim_mode = nil -- browser preview override: "goal_home", "goal_away", "behind", "fin_win", "fin_loss", "next_up"

local function rd(n) return fl(n + 0.5) end
local function team_name(t)
  return TX.ascii((t.shortName and t.shortName ~= "") and t.shortName or t.teamName)
end

local function cur_match()
  if sim_mode == "goal_home" then
    return {fav = 1, t1 = "Gladbach", t2 = "Away", s1 = 2, s2 = 1, done = false, sim_phase = "live", sim_sub = "GOAL HOME! ~68'"}
  elseif sim_mode == "goal_away" then
    return {fav = 1, t1 = "Gladbach", t2 = "Away", s1 = 1, s2 = 2, done = false, sim_phase = "live", sim_sub = "GOAL AWAY! ~74'"}
  elseif sim_mode == "behind" then
    return {fav = 1, t1 = "Gladbach", t2 = "BVB", s1 = 0, s2 = 1, done = false, sim_phase = "live", sim_sub = "64' trailing..."}
  elseif sim_mode == "fin_win" then
    return {fav = 1, t1 = "Gladbach", t2 = "BVB", s1 = 3, s2 = 1, done = true, sim_phase = "finished", sim_sub = "FINAL"}
  elseif sim_mode == "fin_loss" then
    return {fav = 1, t1 = "Gladbach", t2 = "BVB", s1 = 0, s2 = 2, done = true, sim_phase = "finished", sim_sub = "FINAL"}
  elseif sim_mode == "next_up" then
    return {fav = 1, t1 = "Gladbach", t2 = "Bayern", s1 = nil, s2 = nil, done = false, sim_phase = "next", sim_sub = "12-06 15:30 CET"}
  end
  return match
end

local function match_phase(m, online)
  if not m then return online and "Loading" or "Offline", "next" end
  if m.sim_phase then return m.sim_sub, m.sim_phase end
  if m.done then return "FINAL", "finished" end
  local d = m.kick and (TM.now_min() - m.kick) or nil
  if not d then return "SCHED", "next" end
  if d < 0 then
    local lt = TM.local_time(TZ, m.date)
    return lt and lt.short or "SOON", "next"
  end
  if d <= 150 then
    local lbl = d < 45 and ("~" .. d .. "'")
      or d < 60 and "~HT"
      or d < 105 and ("~" .. (d - 15) .. "'")
      or "~90+'"
    return lbl .. " LIVE", "live"
  end
  return "FINAL", "finished"
end

local function score_line(m)
  if not m then return "BL1" end
  return m.t1 .. " " .. (m.s1 or "-") .. ":" .. (m.s2 or "-") .. " " .. m.t2
end

return {
  id = "match",
  app_name = "matchday",
  no_props = true,
  needs_net = true,
  pill = function() return "BL1" end,
  want_auto = function() return is_matchday end,
  urgent = function() return goal_timer > 0 end,

  set_sim = function(m, ctx)
    if m == "goal_home" or m == "goal_away" or m == "behind" or m == "fin_win" or m == "fin_loss" or m == "next_up" then
      sim_mode = m
      if m == "goal_home" or m == "goal_away" then
        goal_dir = (m == "goal_home") and 1 or 0
        goal_timer = 126
        goal_frame = 0
        shot_x = mx(32, mn(68, ctx and ctx.pet_x() or 50))
      else
        goal_timer = 0
      end
    else
      sim_mode = nil
      goal_timer = 0
    end
  end,

  tick = function()
    age = age + 1
    if goal_timer > 0 then
      goal_timer = goal_timer - 1
      goal_frame = (goal_frame + 1) % 42
    end
  end,

  poll_http = function()
    if age >= 600 then
      age = 0
      return url
    end
  end,

  on_http = function(list, ctx)
    if type(list) ~= "table" or #list == 0 then return end
    local first = list[1]
    if url == BASE and first.leagueSeason and first.group and first.group.groupOrderID then
      url = BASE .. "/" .. first.leagueSeason .. "/" .. first.group.groupOrderID
    end
    local now_m = TM.now_min()
    local pick = nil
    for _, m in ipairs(list) do
      local a, b = m.team1, m.team2
      if a and b then
        local fav = a.teamId == TEAM_ID and 1 or b.teamId == TEAM_ID and 2 or nil
        local kick = TM.parse_iso(m.matchDateTimeUTC)
        local live = not m.matchIsFinished and kick and now_m >= kick and (now_m - kick) <= 150
        if not pick or fav or live then
          local best, best_ord = nil, -1
          for _, r in ipairs(m.matchResults or {}) do
            local ord = r.resultOrderID or 0
            if ord > best_ord then best, best_ord = r, ord end
          end
          local s1 = best and best.pointsTeam1
          local s2 = best and best.pointsTeam2
          local last = m.goals and m.goals[#m.goals]
          if not m.matchIsFinished and last and last.scoreTeam1 ~= nil then
            s1, s2 = last.scoreTeam1, last.scoreTeam2
          end
          pick = {
            fav = fav,
            t1 = team_name(a),
            t2 = team_name(b),
            s1 = s1,
            s2 = s2,
            done = m.matchIsFinished == true,
            date = m.matchDateTimeUTC,
            kick = kick,
            scorer = last and last.goalGetterName and TX.ascii(last.goalGetterName) or nil,
          }
          if fav then break end
        end
      end
    end
    if not pick then return end
    if pick.s1 ~= nil and pick.s2 ~= nil then
      if prev_s1 ~= nil and (pick.s1 > prev_s1 or pick.s2 > prev_s2) then
        goal_dir = pick.s1 > prev_s1 and 1 or 0
        goal_timer = 126
        goal_frame = 0
        shot_x = mx(32, mn(68, ctx.pet_x()))
        local fav_conceded = pick.fav and ((goal_dir == 1) ~= (pick.fav == 1))
        ctx.ai_event(fav_conceded and "loss" or "goal")
      end
      prev_s1, prev_s2 = pick.s1, pick.s2
    end
    match = pick
    is_matchday = pick.kick ~= nil and abs(now_m - pick.kick) <= 720
    if ctx.active then ctx.sync() end
  end,

  on_select = function()
    age = 600
  end,

  state = function(want_ai, ctx)
    local v = cur_match()
    local sub, phase = match_phase(v, ctx.online)
    local focus_x = goal_timer > 0 and (goal_dir == 1 and 72 or 28) or 50
    local look_x = goal_timer > 0 and (goal_dir == 1 and 90 or 10)
      or (phase == "live" and (50 + sin(ctx.ticks * 0.07) * 22) or 50)
    local amb = (goal_timer == 0 and phase ~= "live")
    if not v then
      return {
        tag = "m:" .. phase, mood = "idle", caption = "Matchday",
        focus_x = focus_x, look_x = look_x, ambient = amb,
        ext = want_ai and sub or nil,
      }
    end
    local fav = v.fav
    local f0 = fav == 1 and v.s1 or fav == 2 and v.s2 or nil
    local opp = fav == 1 and v.s2 or fav == 2 and v.s1 or nil
    local fname = fav == 2 and v.t2 or v.t1
    local w = (f0 and opp) and (f0 > opp and 1 or f0 < opp and -1 or 0) or nil
    local sc = (v.s1 or "-") .. ":" .. (v.s2 or "-")
    local mood, cap = "idle", "Matchday"
    if goal_timer > 0 then
      local against = fav and ((goal_dir == 1) ~= (fav == 1))
      mood = against and "sad" or "cheer"
      cap = v.scorer and ((against and "No! " or "GOAL! ") .. v.scorer)
        or (against and "Goal against" or "GOOOAL!")
    elseif phase ~= "next" then
      mood = w == 1 and "cheer" or w == -1 and "sad" or (phase == "finished" and "calm" or "worried")
      if phase == "finished" then
        local fsc = (f0 and opp) and (f0 .. ":" .. opp) or sc
        cap = (w == 1 and (fname .. " won ") or w == -1 and (fname .. " lost ") or "Draw ") .. fsc
      else
        cap = w == 1 and (fname .. " " .. f0 .. ":" .. opp)
          or w == -1 and ("Down " .. f0 .. ":" .. opp)
          or ("Tied " .. sc)
      end
    end
    local outcome = phase == "next" and "upcoming"
      or w == 1 and (phase == "finished" and "WON" or "LEADING")
      or w == -1 and (phase == "finished" and "LOST" or "TRAILING")
      or "TIED"
    return {
      tag = "m:" .. fname .. ":" .. tostring(goal_timer > 0 and goal_dir or w or phase),
      mood = mood,
      caption = cap,
      focus_x = focus_x,
      look_x = look_x,
      ambient = amb,
      ext = want_ai and ("fav=" .. fname .. " " .. outcome .. " (" .. score_line(v) .. " " .. sub .. ")") or nil,
    }
  end,

  draw = function(ctx)
    local G, tk = ctx.ground, ctx.ticks
    for j = 2, 99, 5 do D.span(G + 1, j, j + 1) end
    local q = G - 17
    D.rect(5, q, 12, q + 1); D.rect(89, q, 96, q + 1)
    for j = q + 1, G - 1 do
      local b = mx(1, rd(5 - (j - q) / 17 * 4))
      D.span(j, b); D.span(j, 11, 12); D.span(j, 89, 90); D.span(j, 101 - b)
      for c = b + 1 + (j % 2), 10, 3 do D.span(j, c); D.span(j, 101 - c) end
    end

    local v = cur_match()
    local sub, phase = match_phase(v, ctx.online)
    local x, y = 50, G - 3.5
    if goal_timer > 0 then
      local line_x = goal_dir == 1 and 89 or 12
      local net_x = goal_dir == 1 and 95 or 6
      if goal_frame <= 14 then
        local u = goal_frame / 14
        x, y = shot_x + (line_x - shot_x) * u, G - 4 - sin(u * pi * 0.85) * 14
      else
        local u = (goal_frame - 14) / 28
        x, y = net_x, G - 3.5 - abs(sin(u * pi * 2.5)) * (1 - u) * 8
      end
    elseif phase == "live" then
      x, y = 50 + sin(tk * 0.07) * 22, G - 3.5 - abs(sin(tk * 0.25)) * 5
    end
    D.oval(x, y, 3.2, 3.2); D.oval(x, y, 2, 2, "0"); D.oval(x, y, 0.9, 0.9)

    if ctx.online or sim_mode then
      ctx.add_text(score_line(v), 10, 10, 3, 318)
      ctx.add_text(sub, 10, 50, 2)
    end
  end,
}
