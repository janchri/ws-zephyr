-- Name: Transit
-- Living Home card: Munich Transit (MVG)
local M = math
local sin, fl, mx, mn = M.sin, M.floor, M.max, M.min
local D, TM, TX, tn = hub.draw, hub.time, hub.text, tonumber
local CFG = (hub.config and hub.config()) or {}
local STOP_ID = CFG.stop_id or "de:09162:8"
local STOP_NAME = CFG.stop_name or "DONNERSBERGERBR."
local BASE = "https://www.mvg.de/api/bgw-pt/v3/departures?globalId=" .. STOP_ID .. "&limit=10&transportTypes="
local FILTERS = {{"BUS,SBAHN,UBAHN,TRAM", "ALL"}, {"BUS", "BUS"}, {"SBAHN,UBAHN", "RAIL"}}

local deps, dep_idx, flt_idx = {}, 1, 1
local POLL_NORMAL = 450    -- 45 s at 10 ticks/s while Transit card is active
local POLL_SAVER = 1200    -- 2 min in battery saver mode while Transit card is active
local age, flt_timer, depart_x = POLL_SAVER, 0, 70

local function poll_limit()
  local c = hub.config and hub.config()
  return (c and c.battery_mode == true) and POLL_SAVER or POLL_NORMAL
end

local function dep_mins(d)
  if not d then return 9 end
  local ms = (d.rt and d.rt_ms) or d.plan_ms or 0
  return mx(0, fl((ms // 1000 - TM.now_sec() + 30) / 60))
end

local function veh_x(mins, tk)
  if mins == 0 then return depart_x end
  if mins <= 2 then return 70 end
  if mins <= 5 then return 18 + (5 - mins) * 14 + sin(tk * 0.25) * 1.2 end
  return 12 + sin(tk * 0.08) * 2.5
end

return {
  id = "transit",
  app_name = "transit",
  no_props = true,
  needs_net = true,
  pill = function() return FILTERS[flt_idx][2] end,

  urgent = function()
    local d = deps[dep_idx]
    return flt_timer > 0 or (d ~= nil and dep_mins(d) <= 2)
  end,

  tick = function(ctx)
    age = age + 1
    if flt_timer > 0 then
      flt_timer = flt_timer - 1
      if flt_timer == 0 and ctx.active then ctx.sync() end
    end
    if ctx.active and #deps > 1 and ctx.ticks % 60 == 0 then
      dep_idx = dep_idx % #deps + 1
      ctx.sync()
    end
    local d = deps[dep_idx]
    if ctx.active and d and dep_mins(d) == 0 then
      depart_x = depart_x > 106 and -22 or (depart_x + 2.2)
    else
      depart_x = 70
    end
  end,

  poll_http = function(ctx)
    if ctx and not ctx.active then return nil end
    if age >= poll_limit() then
      age = 0
      return BASE .. FILTERS[flt_idx][1]
    end
  end,

  on_http = function(list, ctx)
    if type(list) ~= "table" then return end
    local out = {}
    for _, item in ipairs(list) do
      if not item.cancelled and item.label and item.destination then
        local ttype = item.transportType or "BUS"
        out[#out + 1] = {
          kind = ttype,
          sbahn = ttype == "SBAHN" or ttype == "UBAHN" or ttype == "TRAM",
          label = TX.ascii(item.label),
          dest = TX.ascii(item.destination),
          rt = item.realtime == true,
          delay = tn(item.delayInMinutes) or 0,
          plan_ms = tn(item.plannedDepartureTime),
          rt_ms = tn(item.realtimeDepartureTime),
        }
        if #out >= 6 then break end
      end
    end
    if #out > 0 then
      deps = out
      dep_idx = mn(dep_idx, #deps)
    end
    if ctx.active then ctx.sync() end
  end,

  on_http_error = function()
    age = poll_limit() - 150
  end,

  on_select = function(ctx)
    flt_idx = flt_idx % #FILTERS + 1
    age = poll_limit()
    flt_timer = 14
    ctx.hold(200)
    ctx.cancel_http()
  end,

  state = function(want_ai, ctx)
    local prop = "MVG stop sign at x=92 + moving bus/train"
    if flt_timer > 0 then
      return {
        tag = "t:flt:" .. flt_idx, mood = "cheer", caption = FILTERS[flt_idx][2],
        prop = prop, focus_x = 64, avoid_x = 92, look_x = 92,
        ext = want_ai and (STOP_NAME .. " (" .. FILTERS[flt_idx][2] .. ")") or nil,
      }
    end
    local d = deps[dep_idx]
    if not d then
      return {
        tag = "t:0", mood = "idle", caption = "MVG...", prop = prop,
        focus_x = 66, avoid_x = 92, look_x = 92, ambient = true,
        ext = want_ai and STOP_NAME or nil,
      }
    end
    local m, s, l = dep_mins(d), d.label, d.delay
    local vx = veh_x(m, ctx.ticks)
    local is_bus = not d.sbahn
    local band = m <= 2 and 1 or m <= 5 and 2 or l >= 5 and 3 or 0
    local mood = m <= 2 and "panic" or m <= 5 and "hurry" or l >= 5 and "worried" or "idle"
    local cap = m == 0 and (s .. " NOW!")
      or m <= 2 and ("RUN! " .. s .. " " .. m .. "m")
      or m <= 5 and (s .. " " .. m .. "m!")
      or l >= 5 and (s .. " +" .. l .. "m")
      or (s .. " " .. m .. "m")
    local ext = nil
    if want_ai then
      local rows = {}
      for _, dep in ipairs(deps) do
        local dm = dep_mins(dep)
        local dl = dep.delay > 0 and (" +" .. dep.delay .. "m") or ""
        rows[#rows + 1] = (dep.kind or (dep.sbahn and "SBAHN" or "BUS")) .. " " .. dep.label .. "->" .. dep.dest .. " " .. dm .. "m" .. dl
      end
      ext = STOP_NAME .. " (" .. FILTERS[flt_idx][2] .. "): " .. table.concat(rows, ", ")
    end
    return {
      tag = "t:" .. s .. ":" .. band,
      mood = mood,
      caption = cap,
      prop = prop,
      focus_x = is_bus and (m <= 2 and 46 or 70) or m == 0 and mn(66, mx(34, vx - 6)) or 64,
      avoid_x = (is_bus and vx >= -4 and vx <= 92) and (vx + 8) or 92,
      look_x = 92,
      ambient = (m > 5 and l < 5),
      ext = ext,
    }
  end,

  draw = function(ctx)
    local G, tk = ctx.ground, ctx.ticks
    local b = G - 19
    D.rect(92, G - 15, 93, G - 1)
    D.oval(92.5, b, 4, 4); D.oval(92.5, b, 2.6, 2.6, "0")
    D.rect(91, b - 2, 91, b + 2); D.rect(94, b - 2, 94, b + 2); D.span(b, 91, 94)

    local d = deps[dep_idx]
    local m = dep_mins(d)
    local is_s = d and d.sbahn
    local x = veh_x(m, tk)
    local vy = is_s and 5 or (G - 4)
    local vw = is_s and 21 or 16

    if d and d.delay >= 5 then
      D.oval(86, 6, 3.5, 2.2); D.oval(91, 6, 3.5, 2.2)
      if tk % 4 < 2 then D.span(10, 88); D.span(12, 91) end
    end
    if is_s then
      D.span(1, 1, 100); D.rect(x + 6, 2, x + 8, 2); D.rect(x, 3, x + 20, 7)
      for j = 2, 16, 4 do D.rect(x + j, 4, x + j + 2, 5, "0") end
    else
      D.rect(x, G - 7, x + 15, G - 2)
      for j = 2, 11, 3 do D.rect(x + j, G - 6, x + j + 1, G - 4, "0") end
      D.oval(x + 3, G - 1, 1.3, 1.3); D.oval(x + 12, G - 1, 1.3, 1.3)
    end
    if m <= 2 and tk % 4 < 2 then
      D.span(vy, x + vw, x + vw + 1)
    elseif m == 0 then
      D.span(vy, x - 3, x - 2); D.span(vy - 1, x - 5, x - 4)
    end

    if not ctx.online then return end
    if d then
      local dest = #d.dest > 13 and (d.dest:sub(1, 12) .. ".") or d.dest
      local small = m == 0 or m > 99
      ctx.add_frame(10, 8, 74, 34, 2)
      ctx.add_text(d.label, 10, 13, 3, 74, "center")
      ctx.add_text(dest, 90, 14, 2, 142)
      ctx.add_text(m == 0 and "NOW" or (m .. "m"), 232, small and 13 or 4, small and 3 or 4, 100, "right")
      ctx.add_text((d.rt and "LIVE" or "SCHED") .. (d.delay > 0 and (" +" .. d.delay .. "m") or ""), 10, 50, 2)
      if #deps > 1 then
        local nd = deps[dep_idx % #deps + 1]
        ctx.add_text("Next:" .. nd.label .. " " .. dep_mins(nd) .. "m", 172, 52, 1, 220, "right")
      end
      ctx.add_text(STOP_NAME, 10, 74)
    else
      ctx.add_text(STOP_NAME, 10, 12, 3)
      ctx.add_text("Loading", 10, 50, 2)
    end
  end,
}
