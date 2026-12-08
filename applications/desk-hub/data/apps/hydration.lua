-- Name: Hydration
-- Living Home card: Hydration Reminder
local M = math
local fl = M.floor
local D = hub.draw
local CFG = (hub.config and hub.config()) or {}
local HYDR_SEC = (tonumber(CFG.hydrate_min) or 45) * 60

local remain = HYDR_SEC
local cups = 0
local sip_timer = 0

local function rd(n) return fl(n + 0.5) end
local function mmss(sec) return string.format("%02d:%02d", sec // 60, sec % 60) end

return {
  id = "hydration",
  app_name = "hydration",
  no_props = false,
  needs_net = false,
  pill = function() return "SIP" end,
  urgent = function() return remain <= 0 or sip_timer > 0 end,
  has_hearts = function() return sip_timer > 0 end,

  set_sim = function(m)
    if m == "due" then
      remain, sip_timer = 0, 0
    elseif m == "sip" then
      cups = cups + 1
      remain, sip_timer = HYDR_SEC, 22
    elseif m == "calm" then
      remain, sip_timer = HYDR_SEC, 0
    end
  end,

  tick = function(ctx)
    if sip_timer > 0 then
      sip_timer = sip_timer - 1
      if sip_timer == 0 and ctx.active then ctx.sync() end
    end
    if ctx.ticks % 10 == 0 and remain > 0 then
      remain = remain - 1
      if remain == 0 and ctx.active then ctx.sync() end
    end
  end,

  on_select = function(ctx)
    cups = cups + 1
    remain = HYDR_SEC
    sip_timer = 22
    ctx.ai_event("sip")
  end,

  state = function(want_ai)
    local due = remain <= 0
    if sip_timer > 0 then
      return {
        tag = "h:sip", mood = "cheer", caption = "Sipped " .. cups .. "c",
        focus_x = 66, avoid_x = 92, look_x = 92, ambient = false,
      }
    end
    return {
      tag = "h:" .. (due and 1 or 0),
      mood = due and "panic" or "calm",
      caption = due and "Drink!" or "Hydrate",
      focus_x = due and 66 or 62,
      avoid_x = 92,
      look_x = 92,
      ambient = not due,
      ext = want_ai and (cups .. "c " .. (due and "due" or "ok")) or nil,
    }
  end,

  draw = function(ctx)
    local G = ctx.ground
    local fill = rd((sip_timer > 0 and (1 - sip_timer / 22) or (remain / HYDR_SEC)) * 12)
    for j = 0, 15 do
      local y = G - 16 + j
      local half = 4.6 - j * 0.073
      local l, r = rd(92 - half), rd(92 + half)
      D.span(y, l, r)
      if j < 14 and (14 - j) > fill then D.span(y, l + 1, r - 1, "0") end
    end
    ctx.add_text(remain <= 0 and "DRINK!" or mmss(remain), 10, 8, 4)
    ctx.add_text(cups .. " cups | Select to sip", 12, 58, 2)
  end,
}
