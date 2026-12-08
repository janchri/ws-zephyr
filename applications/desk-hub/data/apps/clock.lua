-- Name: Desk Clock
-- Living Home card: Clock
local M = math
local sin, cos, pi = M.sin, M.cos, M.pi
local D, TM = hub.draw, hub.time
local CFG = (hub.config and hub.config()) or {}
local TZ = CFG.tz or "CET"

local sim_mode = nil -- browser preview override: "day", "night", "chime"

local function draw_sun_moon(night, ticks)
  if night then
    D.oval(91, 6, 4.5, 4.5)
    D.oval(93.2, 5, 3.8, 3.8, "0")
  else
    D.oval(91, 6, 3.8, 3.8)
    for i = 0, 7 do
      local a = i * pi / 4 + ticks * 0.04
      D.span(6 + sin(a) * 5.6, 91 + cos(a) * 5.6)
    end
  end
end

local function is_night(now)
  if sim_mode == "night" then return true end
  if sim_mode == "day" or sim_mode == "chime" then return false end
  return now.hour >= 22 or now.hour < 6
end

return {
  id = "clock",
  app_name = "clock",
  no_props = false,
  needs_net = false,
  pill = function() return "CLOCK" end,
  set_sim = function(m) sim_mode = (m == "day" or m == "night" or m == "chime") and m or nil end,

  on_select = function(ctx)
    ctx.trigger_pet()
  end,

  state = function(want_ai, ctx)
    local now = TM.local_time(TZ)
    local night = is_night(now)
    local n_mood = ctx.nocturnal and "chase" or "sleep"
    local mood = sim_mode == "chime" and "cheer" or (night and n_mood or "idle")
    return {
      tag = "c:" .. (night and "n" or "d"),
      mood = mood,
      focus_x = (night and not ctx.nocturnal) and 64 or nil,
      avoid_x = 92,
      look_x = 92,
      ambient = true,
      ext = want_ai and now.hhmm or nil,
    }
  end,

  draw = function(ctx)
    local now = TM.local_time(TZ)
    local night = is_night(now)
    local G, tk = ctx.ground, ctx.ticks
    draw_sun_moon(night, tk)
    D.span(G - 1, 90, 96)
    D.rect(94, G - 11, 94, G - 2)
    D.rect(88, G - 12, 92, G - 10)
    if night then
      for j = 1, 8, 2 do D.span(G - 10 + j + (tk % 2), 89 - j) end
    end
    local hhmm = sim_mode == "night" and "23:15" or sim_mode == "chime" and "19:00" or now.hhmm
    ctx.add_text(hhmm, 10, 8, 4)
    ctx.add_text(now.date, 12, 58, 2)
  end,
}
