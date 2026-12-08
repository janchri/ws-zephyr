-- Name: Sir Brays-a-Lot
-- Noble desk donkey with stubborn haunch-sit, earnest gallop, joust lance & droopy sad ears.
local M, H = math, hub
local sin, cos, abs, fl, mx, mn, sq = M.sin, M.cos, M.abs, M.floor, M.max, M.min, M.sqrt
local D, R = H.draw, H.rig
local P = {
  x = 50, vx = 0, lift = 0, vy = 0, squash = 1, lean = 0, head = 0,
  arm_l = 0, arm_r = 0, extra = 0, stride = 0, facing = 1, face = 0,
  frame = 0, age = 0, dur = 48, ai = false, mood = "idle", choreo = "none",
}
local CAPS = {
  idle = "Moderately impressed.", calm = "Standing stoically.", sleep = "Officially off duty... zzz",
  snooze = "Officially off duty... zzz", cheer = "Huzzah. I suppose.", joust = "Charge!! For honor!!",
  hurry = "Noble trot engaged!", panic = "HEE-HAW!! RUN!!", trot = "Noble trot engaged",
  alert = "HEE-HAW!! Urgent!!", bray = "HEE-HAW!!", buck = "Hey!! Watch the hooves!",
  rain = "Refusing to move.", stubborn = "Refusing to budge.", stare = "Judging silently...",
  sad = "Even donkeys sigh...", behind = "Alas... trailing behind...", loss = "Valiant effort... *sigh*",
  worried = "Ears twitching nervously...",
}

R.reset(0)
if R.set_acts then R.set_acts({
  idle = {"trot", "joust", "bray", "stubborn", "buck"},
  open = {"trot", "joust", "bray", "stubborn", "buck", "stare", "snooze"},
  cheer = {"joust", "trot", "bray", "buck"},
  sad = {"stubborn", "stare"}, worried = {"stubborn", "stare"},
  panic = {"bray", "trot", "buck"}, hurry = {"bray", "trot", "buck"},
  quiet = {"stare", "snooze"}, night = {"stare", "snooze"},
  rain = {"stubborn", "stare"},
}) end

local function rd(n) return fl(n + 0.5) end
local function clamp(v, a, b) return v < a and a or v > b and b or v end
local function is_sad()
  return P.face == 8 or P.mood == "sad" or P.mood == "behind" or P.mood == "loss" or P.mood == "sulk"
end

local function step(e, ctx)
  if e ~= "tick" then return end
  R.step(P, ctx)
end

local function draw_rig(opts)
  opts = opts or {}
  local cols = opts.cols or 100
  local ground = opts.ground or 37
  local fr, cx, lift = P.frame, P.x, P.lift
  local sqv = clamp(P.squash, 0.72, 1.25)
  local dir = P.facing >= 0 and 1 or -1
  local sad_droop = is_sad()
  local sit_stubborn = (P.mood == "stubborn" or P.mood == "rain") and not sad_droop

  if not opts.no_floor then D.span(ground, 1, cols) end
  if lift > 1.2 then
    D.span(ground - 1, cx - mx(2, rd(7 - lift * 0.3)), cx + mx(2, rd(7 - lift * 0.3)))
  end

  local foot_y = ground - 1 - lift
  local bw = 8.4 / sq(sqv)
  local bh = 4.6 * sqv
  local bx = cx + P.lean * 2.2
  local by = foot_y - (sit_stubborn and 4.8 or (sad_droop and 6.2 or 7.0))

  local tx0, ty0 = bx - dir * (bw - 0.5), by - 0.5
  local tx1, ty1 = tx0 - dir * 3.8, ty0 + (sad_droop and 5.0 or (4.2 - P.extra * 3.2))
  D.line(tx0, ty0, tx1, ty1, 0.45)
  D.oval(tx1, ty1 + 0.6, 1.3, 1.5)

  local st = (sit_stubborn or sad_droop) and 0 or sin(P.stride) * (abs(P.vx) > 0.1 and 2.6 or 0.4)
  local hind_x, front_x = bx - dir * 5.6, bx + dir * 5.6
  local kick = sit_stubborn and 0 or mx(0, P.arm_l) * 4.5
  local paw = sit_stubborn and 0 or mx(0, P.arm_r) * 4.5
  if sit_stubborn then
    -- Sitting stubbornly on haunches with front hooves braced!
    D.line(hind_x, by + 2.0, hind_x + dir * 2.5, foot_y, 0.8)
    D.line(front_x - 1.0, by + 2.0, front_x + dir * 2.0, foot_y, 0.65)
    D.line(front_x + 1.0, by + 2.0, front_x + dir * 3.0, foot_y, 0.65)
  else
    D.line(hind_x - 1.2, by + 2.5, hind_x - 1.6 + st - dir * kick * 0.8, foot_y - kick, 0.6)
    D.line(hind_x + 1.4, by + 2.5, hind_x + 1.2 - st, foot_y, 0.6)
    D.line(front_x - 1.4, by + 2.5, front_x - 1.2 + st, foot_y, 0.6)
    D.line(front_x + 1.2, by + 2.5, front_x + 1.6 - st + dir * paw * 0.7, foot_y - paw, 0.6)
  end

  D.oval(bx, by, bw, bh)
  D.span(by + 2, bx - 3, bx + 3, "0")

  local nx0, ny0 = bx + dir * 5.2, by - 1.8
  local hx = nx0 + dir * (sad_droop and 4.0 or 3.0) + P.lean * 1.8
  local hy = mx(10, ny0 - (sad_droop and 2.6 or 6.0) - P.head * 0.75)
  D.line(nx0, ny0, hx - dir * 1.2, hy + 1.5, 2.3)
  for i = 0, 2 do
    local mx0 = nx0 - dir * 1.8 + (hx - nx0) * (i * 0.32)
    local my0 = ny0 - 1.2 + (hy - ny0) * (i * 0.32)
    D.span(my0, mx0 - 1, mx0 + 1)
  end

  -- Long donkey ears: flopped all the way down when sad or sleeping!
  local flop = (P.face == 4 or sad_droop) and 5.2 or (P.extra * 2.0)
  local ear_top = mx(2, hy - (sad_droop and 5.2 or 10.2) + abs(flop) * 0.45)
  D.line(hx - dir * 1.5, hy - 2.5, hx - dir * (3.2 + flop * 0.55), ear_top, 1.1)
  D.line(hx + dir * 0.5, hy - 2.5, hx - dir * (0.2 + (sad_droop and 2.4 or -flop * 0.5)), ear_top + 0.2, 1.1)
  D.line(hx - dir * 1.5, hy - 3.5, hx - dir * (2.9 + flop * 0.55), ear_top + 1.0, 0.25, "0")

  D.oval(hx, hy, 4.4, 3.6)
  D.oval(hx + dir * 3.8, hy + 1.2, 3.0, 2.4)
  D.oval(hx + dir * 4.4, hy + 1.4, 1.8, 1.4, "0")
  D.span(hy + 1.0, hx + dir * 5.0, hx + dir * 5.0)

  local ex, ey = hx + dir * 1.4, hy - 0.8
  local face = sad_droop and 8 or P.face
  if face == 4 or face == 7 then
    D.span(ey, ex - 1, ex + 1, "0")
    if face == 4 then D.bits(hx + 6, mx(2, hy - 10 - (fr // 4) % 4), 3, 3, 0x1D7) end
  elseif face == 2 then
    D.oval(ex, ey, 1.4, 1.4, "0"); D.span(ey, ex, ex)
  elseif face == 1 or face == 6 then
    D.span(ey - 1, ex, ex, "0"); D.span(ey, ex - 1, ex - 1, "0"); D.span(ey, ex + 1, ex + 1, "0")
  elseif face == 8 then
    D.line(ex - 1.0, ey + 0.5, ex + 1.0, ey - 0.5, 0, "0")
  else
    D.rect(ex - 1.0, ey - 0.4, ex + 1.0, ey + 1.0, "0")
    D.span(ey + 0.3, ex + dir * 0.3, ex + dir * 0.3)
  end

  if P.mood == "bray" or P.mood == "panic" or (P.face == 2 and P.mood ~= "joust") then
    D.line(hx + dir * 3.0, hy + 2.5, hx + dir * 6.5, hy + 4.2, 0.7)
    if fr % 4 < 2 then
      local sx = hx + dir * 8.5
      D.line(sx, hy - 1.5, sx + dir * 3.0, hy - 3.2)
      D.line(sx, hy + 1.2, sx + dir * 3.2, hy + 1.2)
      D.line(sx, hy + 3.5, sx + dir * 2.8, hy + 4.8)
    end
  elseif P.mood == "joust" then
    local lx0, ly0 = bx + dir * 2.0, by + 1.0
    local lx1, ly1 = bx + dir * 30.5, by - 9.8
    local function lp(u) return lx0 + (lx1 - lx0) * u, ly0 + (ly1 - ly0) * u end
    local vx, vy = lp(0.36)
    local vx2, vy2 = lp(0.50)
    -- Conical medieval vamplate (hand-guard) with bright rim & unbroken lance shaft
    D.tri(vx, vy - 1.5, vx, vy + 1.5, vx2, vy2)
    D.line(vx - dir * 0.7, vy - 1.5, vx - dir * 0.7, vy + 1.5, 0, "0")
    D.line(lx0, ly0, vx, vy, 0.25)
    D.line(vx, vy, lx1, ly1, 0)
    local sx, sy = lp(0.89)
    D.tri(sx, sy - 0.65, sx, sy + 0.65, lx1, ly1)
    -- Knight's tournament pennant flying in open sky above/behind the lance point
    local wv = sin(fr * 0.65) * 0.6
    local px0, py0 = lp(0.85)
    local pxa, pya = lp(0.67)
    D.tri(px0, py0, pxa, pya, bx + dir * 19.2, py0 - 1.0 + wv)
  elseif P.mood == "buck" then
    if fr % 4 < 2 then D.oval(bx - dir * 11, ground - 2, 1.6, 1.2); D.span(ground - 4, bx - dir * 13, bx - dir * 12) end
  elseif sit_stubborn or sad_droop then
    if fr % 8 < 5 then D.oval(hx - dir * 3.0, hy - 2.0 + (fr % 4) * 0.5, 0.8, 1.1) end
  end
end

local function draw_into(grid, opts)
  opts = opts or {}
  local cols = opts.cols or (grid[1] and #grid[1]) or 100
  local rows = #grid
  local ground = opts.ground or (rows - 6)
  D.load(grid)
  draw_rig({cols = cols, ground = ground, no_floor = opts.no_floor, no_props = opts.no_props})
  R.draw_prop(ground)
  D.store(grid)
  return grid
end

local function draw(opts)
  opts = opts or {}
  local cols, scale, x0, y0 = opts.cols or 100, opts.scale or 4, opts.x or 0, opts.y or 24
  local rows = opts.rows or mn(60, (H.height - y0 - 20) // scale)
  local ground = opts.ground or (rows - 6)
  D.begin(cols, rows)
  draw_rig({cols = cols, ground = ground, no_floor = opts.no_floor, no_props = opts.no_props})
  if opts.direct and D.direct then
    return {type = "grid", x = x0, y = y0, cols = cols, rows = rows, scale = scale, draw_buf = true}
  end
  return {type = "grid", x = x0, y = y0, cols = cols, rows = rows, scale = scale, cells = D.cells()}
end

local function cap() return R.caption(CAPS[P.mood] or CAPS.idle) end

return {
  name = "Sir Brays-a-Lot",
  interval = 100,
  step = step,
  draw = draw,
  draw_into = draw_into,
  draw_rig = draw_rig,
  set_mood = function(m, txt) P.mood = (m == "lively" and "idle") or m or "idle"; R.set_mood(m, txt) end,
  anchor = function() return {x = rd(P.x)} end,
  caption = cap,
  render = function(e)
    step(e)
    return {
      draw({direct = true}),
      {text = "SIR BRAYS-A-LOT", x = 8, y = 2},
      {text = cap(), x = 110, y = 2, width = H.width - 118, align = "right"},
    }
  end,
}
