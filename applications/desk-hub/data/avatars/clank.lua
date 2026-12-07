-- Name: Clank
-- Hybrid skeletal/keyframe skin driven by firmware hub.rig + hub.draw.
local M, H = math, hub
local sin, cos, abs, fl, mx, mn, sq = M.sin, M.cos, M.abs, M.floor, M.max, M.min, M.sqrt
local D, R = H.draw, H.rig
local P = {x = 50, vx = 0, lift = 0, squash = 1, lean = 0, head = 0, arm_l = 0, arm_r = 0, extra = 0, stride = 0, facing = 1, face = 0, frame = 0, ai = false, mood = "idle"}
local SLEEP_CTX = {focus_x = 20}
local CAPS = {
  idle = "Scanning desk...", calm = "Standby mode...", sleep = "Recharging... zzz", charge = "Recharging... zzz",
  cheer = "Beep-boop beats!", rave = "Beep-boop rave!!", juggle = "Look, no hands!",
  hurry = "Turbo mode!!", zoom = "Turbo mode!!", alert = "Alert!! Overload!!", overload = "Alert!! Overload!!",
  rain = "Waterproof mode",
}

R.reset(0)
if R.set_acts then R.set_acts({"idle", "rave", "juggle", "zoom", "overload"}) end

local function rd(n) return fl(n + 0.5) end

local function step(e, ctx)
  if e ~= "tick" then return end
  if P.mood == "sleep" or P.mood == "charge" then
    SLEEP_CTX.avoid_x = ctx and ctx.avoid_x or nil
    R.step(P, SLEEP_CTX)
  else
    R.step(P, ctx)
  end
end

local function draw_face(hx, hy, dir, face, fr)
  local ex, ey = hx + dir * 0.9, hy - 0.5
  local lx, rx = ex - 2.3, ex + 2.3
  if face == 1 then -- happy ^ ^
    D.span(ey - 1, lx, lx); D.span(ey, lx - 1, lx - 1); D.span(ey, lx + 1, lx + 1)
    D.span(ey - 1, rx, rx); D.span(ey, rx - 1, rx - 1); D.span(ey, rx + 1, rx + 1)
    D.span(hy + 2, ex - 2, ex + 2); D.span(hy + 1, ex - 3, ex - 3); D.span(hy + 1, ex + 3, ex + 3)
  elseif face == 2 then -- shock O O
    D.rect(lx - 1, ey - 1, lx + 1, ey + 1); D.span(ey, lx, lx, "0")
    D.rect(rx - 1, ey - 1, rx + 1, ey + 1); D.span(ey, rx, rx, "0")
    D.oval(ex, hy + 2, 1.3, 1.1)
  elseif face == 3 then -- smug
    D.span(ey - 1, lx - 1, lx + 1); D.span(ey, lx, lx + 1)
    D.span(ey - 1, rx - 1, rx + 1); D.span(ey, rx, rx + 1)
    D.span(hy + 2, ex - 1, ex + 2); D.span(hy + 1, ex + 2, ex + 3)
  elseif face == 4 then -- sleep - - + Z
    D.span(ey, lx - 1, lx + 1); D.span(ey, rx - 1, rx + 1)
    D.span(hy + 2, ex - 1, ex + 1)
    local zy = hy - 9 - (fr // 4) % 4
    D.bits(hx + 7, zy, 3, 3, 0x1D7)
  elseif face == 5 then -- dizzy X X
    D.line(lx - 1, ey - 1, lx + 1, ey + 1); D.line(lx - 1, ey + 1, lx + 1, ey - 1)
    D.line(rx - 1, ey - 1, rx + 1, ey + 1); D.line(rx - 1, ey + 1, rx + 1, ey - 1)
    D.span(hy + 2, ex - 2, ex - 1); D.span(hy + 1, ex, ex); D.span(hy + 2, ex + 1, ex + 2)
  elseif face == 6 then -- love hearts
    D.bits(lx - 1, ey - 1, 3, 3, 0x17A)
    D.bits(rx - 1, ey - 1, 3, 3, 0x17A)
    D.span(hy + 2, ex - 2, ex + 2)
  elseif face == 7 then -- blink
    D.span(ey, lx - 1, lx + 1); D.span(ey, rx - 1, rx + 1)
    D.span(hy + 2, ex - 1, ex + 1)
  else -- normal
    D.rect(lx - 0.5, ey - 1, lx + 0.5, ey + 1)
    D.rect(rx - 0.5, ey - 1, rx + 0.5, ey + 1)
    D.span(hy + 2, ex - 1, ex + 1)
  end
end

local function draw_rig(opts)
  opts = opts or {}
  local cols = opts.cols or 100
  local ground = opts.ground or 37
  local fr, cx, lift = P.frame, P.x, P.lift
  local sqv = mx(0.65, mn(1.28, P.squash))
  local dir = P.facing >= 0 and 1 or -1

  if not opts.no_floor then
    D.span(ground, 1, cols)
    for x = 6, cols - 4, 14 do D.span(ground + 1, x, x + 1) end
  end

  -- Shadow when airborne
  if lift > 1.2 then
    local sw = mx(2, rd(6 - lift * 0.35))
    D.span(ground - 1, cx - sw, cx + sw)
  end

  local foot_y = ground - 1 - lift
  local bh = 7.5 * sqv
  local bw = 6.2 / sq(sqv)
  local lean_x = P.lean * 2.8
  local hip_y = foot_y - 4.2
  local bx = cx + lean_x * 0.5
  local by = hip_y - bh * 0.5

  -- Legs + boots (or rocket thrusters when jumping/flying)
  local st = sin(P.stride) * (abs(P.vx) > 0.1 and 2.3 or 0.4)
  local lfx, rfx = cx - 3.0 + st, cx + 3.0 - st
  local lfy = foot_y - (st > 0 and st * 0.5 or 0)
  local rfy = foot_y - (st < 0 and -st * 0.5 or 0)
  D.line(bx - 2.6, hip_y, lfx, lfy - 1, 0.5)
  D.line(bx + 2.6, hip_y, rfx, rfy - 1, 0.5)
  D.rect(lfx - 1.6, lfy - 1, lfx + 1.6, lfy)
  D.rect(rfx - 1.6, rfy - 1, rfx + 1.6, rfy)
  if lift > 2.2 then
    local flm = 2 + (fr % 3)
    D.tri(lfx - 1.2, lfy + 1, lfx + 1.2, lfy + 1, lfx, lfy + 1 + flm)
    D.tri(rfx - 1.2, rfy + 1, rfx + 1.2, rfy + 1, rfx, rfy + 1 + flm)
  end

  local asleep = P.face == 4 or P.mood == "sleep" or P.mood == "charge"
  local docked = asleep and not P.ai and bx <= 23

  -- Articulated arms + pincer claws (left arm plugs straight into wall outlet once docked!)
  local sy = by - bh * 0.25
  local function arm(side, val)
    local sx = bx + side * (bw + 0.5)
    local ang = -0.55 + val * 1.35
    local ex = sx + side * cos(ang) * 4.0
    local ey = sy - sin(ang) * 4.0
    local hx = ex + side * cos(ang + 0.35) * 3.4
    local hy = ey - sin(ang + 0.35) * 3.4
    D.line(sx, sy, ex, ey, 0.65)
    D.line(ex, ey, hx, hy, 0.55)
    D.oval(hx, hy, 1.4, 1.4)
    D.span(hy, hx + side * 0.7, hx + side * 0.7, "0")
  end
  if not docked then arm(-1, P.arm_l) end
  arm(1, P.arm_r)

  -- Rounded robot torso + animated chest battery/equalizer
  D.rect(bx - bw, by - bh * 0.5, bx + bw, by + bh * 0.5)
  D.span(by - bh * 0.5, bx - bw, bx - bw, "0"); D.span(by - bh * 0.5, bx + bw, bx + bw, "0")
  D.rect(bx - bw + 2, by - bh * 0.3, bx + bw - 2, by + bh * 0.3, "0")
  local bars = docked and ((fr // 6) % 3 + 1) or asleep and 1 or mx(1, mn(3, rd(2 + P.extra * 1.2 + sin(fr * 0.3) * 0.6)))
  for i = 0, bars - 1 do
    local x0 = rd(bx - 3 + i * 3)
    D.rect(x0, by - 1, x0 + 1, by + 1)
  end

  -- Left wall outlet: visible during offline sleep/charge; hidden while AI improvises its own recharge
  if asleep and not P.ai then
    local oy = ground - 8
    D.rect(2, oy - 3, 6, oy + 3)
    D.rect(3, oy - 2, 5, oy + 2, "0")
    D.span(oy - 1, 4, 4); D.span(oy + 1, 4, 4)
    if docked then
      D.rect(6, oy - 1, 8, oy + 1)
      local px, py = bx - bw, by + 1
      D.line(8, oy, (8 + px) * 0.5, oy + 2, 0.35)
      D.line((8 + px) * 0.5, oy + 2, px, py, 0.35)
      if fr % 8 < 4 then D.span(oy - 3, 7, 7) end
    end
  end

  -- Stretchy coil spring neck
  local neck_b = by - bh * 0.5
  local head_h = 9.0
  local neck_len = mx(1.2, 1.8 + P.head * 0.75)
  local hx = bx + lean_x * 1.15
  local hy = neck_b - neck_len - head_h * 0.5
  D.line(bx - 1, neck_b, hx + 1, neck_b - neck_len * 0.5, 0.3)
  D.line(hx + 1, neck_b - neck_len * 0.5, hx - 1, neck_b - neck_len, 0.3)

  -- Retro CRT monitor head + ear bolts + expression
  local hw = 7.2
  D.rect(hx - hw, hy - 4.5, hx + hw, hy + 4.5)
  D.span(hy - 4.5, hx - hw, hx - hw, "0"); D.span(hy - 4.5, hx + hw, hx + hw, "0")
  D.span(hy + 4.5, hx - hw, hx - hw, "0"); D.span(hy + 4.5, hx + hw, hx + hw, "0")
  D.rect(hx - hw - 1.5, hy - 1.5, hx - hw - 1, hy + 1.5)
  D.rect(hx + hw + 1, hy - 1.5, hx + hw + 1.5, hy + 1.5)
  D.rect(hx - hw + 2, hy - 3, hx + hw - 2, hy + 3, "0")
  draw_face(hx, hy, dir, (asleep and not docked) and 3 or P.face, fr)

  -- Antenna rod + reactive spark tip
  local ab_y = hy - 4.5
  local ax = hx + P.extra * 3.8 - P.vx * 0.7
  local ay = ab_y - 3.2 - abs(P.extra) * 0.9
  D.line(hx, ab_y, ax, ay, 0.3)
  D.oval(ax, ay, 1.3, 1.3)
  if (abs(P.extra) > 0.65 or P.ai or P.mood == "overload") and (fr % 4 < 2) then
    D.span(ay - 2.5, ax, ax); D.span(ay, ax - 2.8, ax - 2.8); D.span(ay, ax + 2.8, ax + 2.8)
  end
  -- Signature quirk: 3-ball pixel juggling arc above Clank's claws during "juggle" / "rave"!
  if P.mood == "juggle" or P.mood == "rave" then
    for i = 0, 2 do
      local a = fr * 0.32 + i * 2.094
      local jx = bx + cos(a) * 11.5
      local jy = mx(3, hy - 2 - abs(sin(a)) * 8.5)
      D.oval(jx, jy, 1.3, 1.3)
    end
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
  name = "Clank",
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
      {text = "CLANK", x = 8, y = 2},
      {text = cap(), x = 110, y = 2, width = H.width - 118, align = "right"},
    }
  end,
}
