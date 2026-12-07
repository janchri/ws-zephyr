-- Name: Sir Brays-a-Lot
-- Hybrid skeletal/keyframe noble desk donkey driven by firmware hub.rig + hub.draw.
local M, H = math, hub
local sin, cos, abs, fl, mx, mn, sq = M.sin, M.cos, M.abs, M.floor, M.max, M.min, M.sqrt
local D, R = H.draw, H.rig
local P = {x = 50, vx = 0, lift = 0, squash = 1, lean = 0, head = 0, arm_l = 0, arm_r = 0, extra = 0, stride = 0, facing = 1, face = 0, frame = 0, ai = false, mood = "idle"}
local CAPS = {
  idle = "Moderately impressed.", calm = "Standing stoically.", sleep = "Officially off duty", snooze = "Officially off duty",
  cheer = "Huzzah. I suppose.", joust = "Charge!! For honor!!", hurry = "Noble trot engaged", trot = "Noble trot engaged",
  alert = "HEE-HAW!! Urgent!!", bray = "HEE-HAW!!", buck = "Hey!! Watch the hooves!",
  rain = "Refusing to move.", stubborn = "Refusing to move.", stare = "Judging silently...",
}

R.reset(0)
if R.set_acts then R.set_acts({"trot", "joust", "bray", "stubborn", "buck"}) end

local function rd(n) return fl(n + 0.5) end

local function step(e, ctx)
  if e ~= "tick" then return end
  R.step(P, ctx)
end

local function draw_rig(opts)
  opts = opts or {}
  local cols = opts.cols or 100
  local ground = opts.ground or 37
  local fr, cx, lift = P.frame, P.x, P.lift
  local sqv = mx(0.72, mn(1.25, P.squash))
  local dir = P.facing >= 0 and 1 or -1

  if not opts.no_floor then D.span(ground, 1, cols) end
  if lift > 1.2 then
    D.span(ground - 1, cx - mx(2, rd(7 - lift * 0.3)), cx + mx(2, rd(7 - lift * 0.3)))
  end

  local foot_y = ground - 1 - lift
  local bw = 8.4 / sq(sqv)
  local bh = 4.6 * sqv
  local bx = cx + P.lean * 2.2
  local by = foot_y - 7.0

  -- Tufted donkey tail swishing with P.extra
  local tx0, ty0 = bx - dir * (bw - 0.5), by - 0.5
  local tx1, ty1 = tx0 - dir * 3.8, ty0 + 4.2 - P.extra * 3.2
  D.line(tx0, ty0, tx1, ty1, 0.45)
  D.oval(tx1, ty1 + 0.6, 1.3, 1.5)

  -- 4 articulated legs + hooves (hind kicks on arm_l, front raises on arm_r)
  local st = sin(P.stride) * (abs(P.vx) > 0.1 and 2.6 or 0.4)
  local hind_x = bx - dir * 5.6
  local front_x = bx + dir * 5.6
  local kick = mx(0, P.arm_l) * 4.5
  local paw = mx(0, P.arm_r) * 4.5
  D.line(hind_x - 1.2, by + 2.5, hind_x - 1.6 + st - dir * kick * 0.8, foot_y - kick, 0.6)
  D.line(hind_x + 1.4, by + 2.5, hind_x + 1.2 - st, foot_y, 0.6)
  D.line(front_x - 1.4, by + 2.5, front_x - 1.2 + st, foot_y, 0.6)
  D.line(front_x + 1.2, by + 2.5, front_x + 1.6 - st + dir * paw * 0.7, foot_y - paw, 0.6)

  -- Barrel torso + light saddle belly highlight
  D.oval(bx, by, bw, bh)
  D.span(by + 2, bx - 3, bx + 3, "0")

  -- Upright neck + spiky mane + noble donkey head
  local nx0, ny0 = bx + dir * 5.2, by - 1.8
  local hx = nx0 + dir * 3.0 + P.lean * 1.8
  local hy = ny0 - 6.0 - P.head * 0.85
  D.line(nx0, ny0, hx - dir * 1.2, hy + 1.5, 2.3)
  -- Tufted mane spikes along back of neck
  for i = 0, 2 do
    local mx0 = nx0 - dir * 1.8 + (hx - nx0) * (i * 0.32)
    local my0 = ny0 - 1.2 + (hy - ny0) * (i * 0.32)
    D.span(my0, mx0 - 1, mx0 + 1)
  end

  -- Long iconic donkey ears reacting to P.head & P.extra
  local flop = P.face == 4 and 3.8 or (P.extra * 2.2)
  D.line(hx - dir * 1.5, hy - 2.5, hx - dir * (3.2 + flop * 0.4), hy - 10.2 + abs(flop) * 0.5, 1.1)
  D.line(hx + dir * 0.5, hy - 2.5, hx - dir * (0.2 - flop * 0.5), hy - 10.6 + abs(flop) * 0.4, 1.1)
  D.line(hx - dir * 1.5, hy - 3.5, hx - dir * (2.9 + flop * 0.4), hy - 9.0 + abs(flop) * 0.5, 0.25, "0")

  -- Head + pale snout + deadpan eyes
  D.oval(hx, hy, 4.4, 3.6)
  D.oval(hx + dir * 3.8, hy + 1.2, 3.0, 2.4)
  D.oval(hx + dir * 4.4, hy + 1.4, 1.8, 1.4, "0")
  D.span(hy + 1.0, hx + dir * 5.0, hx + dir * 5.0) -- nostril

  local ex, ey = hx + dir * 1.4, hy - 0.8
  if P.face == 4 or P.face == 7 then
    D.span(ey, ex - 1, ex + 1, "0")
    if P.face == 4 then D.bits(hx + 6, hy - 10 - (fr // 4) % 4, 3, 3, 0x1D7) end
  elseif P.face == 2 then
    D.oval(ex, ey, 1.4, 1.4, "0"); D.span(ey, ex, ex)
  elseif P.face == 1 or P.face == 6 then
    D.span(ey - 1, ex, ex, "0"); D.span(ey, ex - 1, ex - 1, "0"); D.span(ey, ex + 1, ex + 1, "0")
  else -- classic deadpan half-lidded eye
    D.rect(ex - 1.0, ey - 0.4, ex + 1.0, ey + 1.0, "0")
    D.span(ey + 0.3, ex + dir * 0.3, ex + dir * 0.3)
  end

  -- Braying soundwaves, noble joust lance + fluttering pennant, or stubborn braced stance!
  if P.mood == "bray" or P.face == 2 then
    -- Open braying lower jaw + dramatic HEE-HAW sound arcs!
    D.line(hx + dir * 3.0, hy + 2.5, hx + dir * 6.5, hy + 4.2, 0.7)
    if fr % 4 < 2 then
      local sx = hx + dir * 8.5
      D.line(sx, hy - 1.5, sx + dir * 3.0, hy - 3.2)
      D.line(sx, hy + 1.2, sx + dir * 3.2, hy + 1.2)
      D.line(sx, hy + 3.5, sx + dir * 2.8, hy + 4.8)
    end
  elseif P.mood == "joust" or P.mood == "hurry" then
    local lx = bx + dir * 21.5
    local ly = by - 3.5
    D.line(bx + dir * 1, by - 1.5, lx, ly, 0.55)
    D.tri(bx + dir * 13, ly + 0.3, bx + dir * 18, ly - 0.2, bx + dir * 14, ly + 4.0 + sin(fr * 0.6) * 0.9) -- bold fluttering pennant!
  elseif P.mood == "buck" then
    if fr % 4 < 2 then D.oval(bx - dir * 11, ground - 2, 1.6, 1.2); D.span(ground - 4, bx - dir * 13, bx - dir * 12) end
  elseif P.mood == "stubborn" or P.mood == "rain" then
    -- Exasperated little sweat drop on brow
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
