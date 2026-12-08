-- Name: Pomodoro
-- Living Home card: Pomodoro Focus Timer
local M = math
local fl, mx = M.floor, M.max
local D = hub.draw
local CFG = (hub.config and hub.config()) or {}
local FOCUS_SEC = (tonumber(CFG.focus_min) or 25) * 60
local BREAK_SEC = (tonumber(CFG.break_min) or 5) * 60

local running = false
local is_focus = true
local remain = FOCUS_SEC

local function rd(n) return fl(n + 0.5) end
local function mmss(sec) return string.format("%02d:%02d", sec // 60, sec % 60) end

return {
  id = "pomodoro",
  app_name = "pomodoro",
  no_props = false,
  needs_net = false,
  pill = function() return "FOCUS" end,
  want_auto = function() return running end,
  hold_auto = function() return running end,
  urgent = function() return not is_focus end,

  set_sim = function(m)
    if m == "break" then
      is_focus, running, remain = false, true, BREAK_SEC
    elseif m == "focus" then
      is_focus, running, remain = true, true, FOCUS_SEC
    end
  end,

  tick = function(ctx)
    if ctx.ticks % 10 ~= 0 or not running then return end
    if remain > 0 then
      remain = remain - 1
    else
      ctx.ai_event(is_focus and "focus" or "break")
      is_focus = not is_focus
      remain = is_focus and FOCUS_SEC or BREAK_SEC
      if ctx.active then ctx.sync() end
    end
  end,

  on_select = function(ctx)
    running = not running
    ctx.hold(running and 600 or 0)
  end,

  state = function(want_ai)
    local tag = "p:" .. (is_focus and (running and "f" or "p") or "b")
    local mood = not is_focus and "cheer" or running and "calm" or "idle"
    local cap = not is_focus and "BREAK!" or running and "Focusing" or "Paused"
    return {
      tag = tag,
      mood = mood,
      caption = cap,
      focus_x = is_focus and 64 or nil,
      avoid_x = 92,
      look_x = 92,
      ambient = is_focus,
      ext = want_ai and ((is_focus and "focus " or "break ") .. (remain // 60) .. "m") or nil,
    }
  end,

  draw = function(ctx)
    local G, tk = ctx.ground, ctx.ticks
    local total = is_focus and FOCUS_SEC or BREAK_SEC
    local done = 1 - remain / total
    local b, t0 = G - 1, G - 17
    D.span(G + 1, 1, mx(1, 100 * done))
    D.rect(87, t0, 97, t0 + 1)
    D.rect(87, b - 1, 97, b)
    local top_fill, bot_fill = rd((1 - done) * 6), rd(done * 6)
    for j = 1, 6 do
      local w, u, v = 4 - fl(j * 0.55), t0 + 1 + j, b - 1 - j
      D.span(u, 92 - w, 92 + w)
      D.span(v, 92 - w, 92 + w)
      if w > 1 then
        if j <= 6 - top_fill then D.span(u, 93 - w, 91 + w, "0") end
        if j > bot_fill then D.span(v, 93 - w, 91 + w, "0") end
      end
    end
    D.span(b - 8, 91, 93)
    if running and remain > 0 then D.span(b - 7 + (tk % 5), 92) end

    ctx.add_text(mmss(remain), 10, 8, 4)
    ctx.add_text(not is_focus and "BREAK!" or running and "FOCUS" or "PAUSED", 12, 56, 3)
    ctx.add_text("Select: " .. (running and "pause" or "start"), 220, 62, 1, 172, "right")
  end,
}
