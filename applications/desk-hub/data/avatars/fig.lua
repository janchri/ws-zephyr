-- Name: Fig
-- Expressive fruit bat using hub.rig flight channels (flap/bank/twirl), ceiling rest & firefly tag.
local M, H = math, hub
local sin, cos, abs, fl, mx, mn, sq, pi = M.sin, M.cos, M.abs, M.floor, M.max, M.min, M.sqrt, M.pi
local D, R = H.draw, H.rig
local P = {
  x = 50, vx = 0, lift = 4, vy = 0, squash = 1, lean = 0, head = 0,
  arm_l = 0, arm_r = 0, extra = 0, stride = 0, facing = 1, flap = 0, bank = 0, twirl = 0, face = 0,
  frame = 0, age = 0, dur = 48, ai = false, mood = "idle", choreo = "none",
}
local CAPS = {
  idle = "Playing tag with firefly", calm = "Hanging cozy upside down...",
  sleep = "Hanging upside down... zzz", hang = "Hanging upside down... zzz",
  snooze = "Hanging upside down... zzz", perch = "Quiet dusk watch...",
  cheer = "Caught the firefly!", twirl = "Wheee!! Loop-de-loop!",
  hurry = "Night swoop!! Flap faster!", panic = "EEK!! HURRY!!",
  chase = "Almost got that firefly!", alert = "Sonar ping!! (( ))",
  sad = "Droopy wings... sigh...", behind = "Nooo... wings down...",
  loss = "Tough match... *sigh*", worried = "Fluttering nervously...",
  rain = "Bat-cape umbrella!",
}

R.reset(4)
if R.set_acts then R.set_acts({
  idle = {"chase", "twirl", "hang", "chase", "perch"},
  open = {"chase", "twirl", "perch", "hang"},
  cheer = {"chase", "twirl"},
  sad = {"perch", "hang"}, worried = {"perch", "hang"}, rain = {"perch", "hang"},
  panic = {"chase", "twirl"}, hurry = {"chase", "twirl"},
  quiet = {"perch", "hang"}, night = {"chase", "twirl", "perch"},
}) end

local cape_t, hang_t = 0, 0
local ffx, ffy = 66, 20
local function rd(n) return fl(n + 0.5) end
local function clamp(v, a, b) return v < a and a or v > b and b or v end
local function lerp(a, b, t) return a + (b - a) * t end

local function is_sad()
  return P.face == 8 or P.mood == "sad" or P.mood == "behind" or P.mood == "loss" or P.mood == "sulk"
end

local function is_hang_pose()
  return P.face == 4 or P.mood == "hang" or P.mood == "sleep" or P.mood == "snooze" or P.mood == "calm"
end

local function step(e, ctx)
  if e ~= "tick" then return end
  R.step(P, ctx)
  local fr, age = P.frame, P.age or 0
  local no_sky = ctx and (ctx.no_sky or ctx.no_props) or false
  local want_hang = is_hang_pose()
  local want_cape = (not want_hang) and (is_sad() or P.mood == "calm" or P.mood == "rain" or (no_sky and P.mood == "perch"))
  hang_t = hang_t + ((want_hang and 1 or 0) - hang_t) * 0.25
  cape_t = cape_t + ((want_cape and 1 or 0) - cape_t) * 0.24

  -- Firefly dances on its own figure-8 path so Fig actually chases & reacts to it.
  local base_y = no_sky and 22 or 20
  local tx = 50 + sin(fr * 0.11) * 26 + cos(fr * 0.07) * 6
  local ty = base_y + sin(fr * 0.23) * 4.5
  if P.mood == "chase" and age >= 22 and age <= 34 then
    tx = clamp(P.x + (P.facing >= 0 and 8 or -8), 12, 88)
    ty = base_y - 5.5
  end
  ffx = ffx + (tx - ffx) * 0.28
  ffy = ffy + (ty - ffy) * 0.28
end

local function draw_eyes(hx, hy, dir, face, invert)
  local ink = invert and "0" or "1"
  local ex, ey = hx + dir * 0.8, hy - 0.4
  local lx, rx = ex - 2.1, ex + 2.1
  if face == 1 then
    D.span(ey - 1, lx, lx, ink); D.span(ey, lx - 1, lx - 1, ink); D.span(ey, lx + 1, lx + 1, ink)
    D.span(ey - 1, rx, rx, ink); D.span(ey, rx - 1, rx - 1, ink); D.span(ey, rx + 1, rx + 1, ink)
  elseif face == 2 then
    D.oval(lx, ey, 1.4, 1.4, ink); D.span(ey, lx, lx, invert and "1" or "0")
    D.oval(rx, ey, 1.4, 1.4, ink); D.span(ey, rx, rx, invert and "1" or "0")
  elseif face == 4 or face == 7 then
    D.span(ey, lx - 1, lx + 1, ink); D.span(ey, rx - 1, rx + 1, ink)
  elseif face == 5 then
    D.line(lx - 1, ey - 1, lx + 1, ey + 1, 0, ink); D.line(lx - 1, ey + 1, lx + 1, ey - 1, 0, ink)
    D.line(rx - 1, ey - 1, rx + 1, ey + 1, 0, ink); D.line(rx - 1, ey + 1, rx + 1, ey - 1, 0, ink)
  elseif face == 6 then
    D.bits(lx - 1, ey - 1, 3, 3, 0x17A, ink); D.bits(rx - 1, ey - 1, 3, 3, 0x17A, ink)
  elseif face == 8 then
    D.line(lx - 1.2, ey + 0.4, lx + 1.0, ey - 0.6, 0, ink)
    D.line(rx - 1.0, ey - 0.6, rx + 1.2, ey + 0.4, 0, ink)
    D.span(hy + 1.8, ex - 1, ex + 1, ink)
    D.span(hy + 2.5, ex - 1.5, ex - 1.5, ink); D.span(hy + 2.5, ex + 1.5, ex + 1.5, ink)
    return
  else
    D.oval(lx, ey, 1.2, 1.3, ink); D.span(ey, lx + dir * 0.4, lx + dir * 0.4, invert and "1" or "0")
    D.oval(rx, ey, 1.2, 1.3, ink); D.span(ey, rx + dir * 0.4, rx + dir * 0.4, invert and "1" or "0")
  end
  D.span(hy + 1.9, ex - 1.3, ex - 1.3, ink); D.span(hy + 1.9, ex + 1.3, ex + 1.3, ink)
end

local function draw_hang(cx, cols, fr, no_sky)
  local sway = sin(fr * 0.14) * 1.4
  local bx = cx + sway
  local top_y = no_sky and 1.0 or 4.0
  local by = top_y + 9.5
  if no_sky then
    -- Cling directly to the Living Home ceiling divider bar at row 1 (solid anchor!)
    D.span(1, cx - 5, cx + 5)
    D.span(2, cx - 3, cx + 3)
  else
    -- Solo mode tapered tree branch anchored to the nearest screen edge
    local from_left = cx <= cols * 0.5
    local edge_x = from_left and 1 or cols
    local sgn = from_left and 1 or -1
    local tip_x = clamp(cx + sgn * 15, 4, cols - 4)
    D.line(edge_x, 2.2, edge_x + sgn * 16, 3.0, 1.3)
    D.line(edge_x + sgn * 14, 3.0, cx + sgn * 4, 3.8, 0.85)
    D.line(cx + sgn * 2, 3.8, tip_x, 4.2, 0.45)
    D.line(edge_x + sgn * 10, 3.0, edge_x + sgn * 18, 1.0, 0.35)
    D.line(cx + sgn * 8, 4.0, cx + sgn * 13, 1.8, 0.3)
    D.oval(cx + sgn * 13, 1.8, 2.2, 1.0); D.oval(tip_x, 4.4, 2.0, 1.0)
    D.oval(edge_x + sgn * 18, 1.2, 2.2, 1.0)
  end
  -- Gripping feet + wrapped upside-down body + inverted ears + blinking eyes
  D.line(cx - 1.6, top_y, bx - 1.6, top_y + 3.0, 0.55)
  D.line(cx + 1.6, top_y, bx + 1.6, top_y + 3.0, 0.55)
  D.oval(bx, by, 5.6, 6.4)
  D.line(bx - 4.0, by - 2.0, bx + 3.6, by + 2.4, 0.2, "0")
  D.line(bx + 4.0, by - 2.0, bx - 3.0, by + 2.6, 0.2, "0")
  D.oval(bx, by + 5.2, 4.4, 3.4)
  D.tri(bx - 4.0, by + 6.8, bx - 5.0, by + 11.6, bx - 1.0, by + 8.0)
  D.tri(bx + 4.0, by + 6.8, bx + 5.0, by + 11.6, bx + 1.0, by + 8.0)
  D.tri(bx - 3.4, by + 7.6, bx - 4.1, by + 10.0, bx - 2.0, by + 8.2, "0")
  D.tri(bx + 3.4, by + 7.6, bx + 4.1, by + 10.0, bx + 2.0, by + 8.2, "0")
  if (fr % 44) >= 38 then
    D.oval(bx - 1.8, by + 5.0, 1.0, 1.0, "0"); D.span(by + 5.0, bx + 0.8, bx + 2.6, "0")
  else
    D.span(by + 5.0, bx - 2.6, bx - 0.8, "0"); D.span(by + 5.0, bx + 0.8, bx + 2.6, "0")
  end
  D.bits(bx + 8, mx(2, by - 2 - (fr // 4) % 4), 3, 3, 0x1D7)
end

local function draw_rig(opts)
  opts = opts or {}
  local cols = opts.cols or 100
  local ground = opts.ground or 37
  local fr, cx, lift = P.frame, P.x, P.lift
  local sqv = clamp(P.squash, 0.72, 1.26)
  local dir = P.facing >= 0 and 1 or -1
  local no_sky = opts.no_sky or opts.no_props

  if not opts.no_floor then D.span(ground, 1, cols) end
  if not no_sky and not opts.no_props then
    for i, s in ipairs({{14, 5}, {36, 7}, {76, 4}, {88, 8}}) do
      if (fr + i * 5) % 14 < 9 then D.span(s[2], s[1], s[1]) end
    end
  end

  if is_hang_pose() and hang_t > 0.55 then
    draw_hang(cx, cols, fr, no_sky)
    return
  end

  -- Upright swooping pirouette driven by hub.rig P.twirl (0..1)
  local tw = P.twirl or 0
  local twirling = tw > 0
  local loop_dx, loop_dy = 0, 0
  if twirling then
    local th = tw * 2 * pi
    loop_dx = dir * sin(th) * 9.0
    loop_dy = -(1 - cos(th)) * 4.2
  end

  local min_by = no_sky and 19.0 or 13.5
  local max_by = ground - 7.5
  local hover = (cape_t > 0.5 or twirling) and 0 or (sin(fr * 0.22) * 1.1 * (1 - cape_t))
  local fly_y = clamp(ground - 11.0 - lift * 0.65 + hover, min_by, max_by)
  local by = clamp(lerp(fly_y, ground - 6.8, cape_t) + loop_dy, min_by, ground - 6.5)
  local bx = clamp(cx + P.lean * 2.8 + P.vx * 1.4 + loop_dx, 14, cols - 14)

  local sw = mx(2, rd(5.5 - (ground - by) * 0.13))
  D.span(ground - 1, bx - sw, bx + sw)

  if twirling then
    local base_bx = clamp(cx + P.lean * 2.8 + P.vx * 1.4, 14, cols - 14)
    local base_by = lerp(fly_y, ground - 6.8, cape_t)
    for k = 1, 3 do
      local tu = tw - k * 0.08
      if tu > 0 then
        local tth = tu * 2 * pi
        D.span(clamp(base_by - (1 - cos(tth)) * 4.2, no_sky and 11 or 4, ground - 4),
               clamp(base_bx + dir * sin(tth) * 9.0, 4, cols - 4))
      end
    end
  end

  -- Wings driven directly by hub.rig P.flap & P.bank
  local flap, bank = P.flap or 0, P.bank or 0
  local function wing(side, val)
    local spin_s = twirling and (0.45 + 0.55 * abs(cos(tw * 2 * pi + side * 0.6))) or 1.0
    local open_f = (1 - cape_t * 0.85) * spin_s
    local v = clamp((val * 0.45 + flap * 0.65) + side * bank, -1, 1) * open_f
    local sx, sy = bx + side * (4.0 * open_f + 1.2), by - 1.2
    local wr_x, wr_y = sx + side * (6.2 * open_f + 1.2), sy - (3.2 + v * 5.0) * open_f + cape_t * 1.2
    local tip_x, tip_y = sx + side * ((12.5 - abs(v) * 1.6) * open_f + 1.8), sy - (0.8 + v * 7.6) * open_f + cape_t * 4.5
    local bot_x, bot_y = sx + side * (6.6 * open_f + 0.8), sy + 4.4 - v * 1.6 * open_f + cape_t * 1.5
    D.tri(sx, sy, wr_x, wr_y, bot_x, bot_y)
    D.tri(wr_x, wr_y, tip_x, tip_y, bot_x, bot_y)
    if cape_t < 0.6 then
      D.span(wr_y - 1.0, wr_x, wr_x + side * 0.6)
      D.line(wr_x, wr_y + 0.7, bot_x, bot_y - 0.5, 0, "0")
      D.oval(sx + side * 4.2 * open_f, bot_y + 1.0, 1.9 * open_f, 1.4, "0")
      D.oval(sx + side * 9.0 * open_f, (tip_y + bot_y) * 0.5 + 1.4, 2.0 * open_f, 1.4, "0")
    end
  end

  if cape_t < 0.75 then wing(-1, P.arm_l); wing(1, P.arm_r) end

  local bw, bh = 5.3 / sq(sqv), 5.6 * sqv
  D.oval(bx, by, bw, bh)
  if cape_t >= 0.75 then
    D.oval(bx, by + 0.8, bw + 1.8, bh + 0.5)
    D.line(bx - 4.0, by - 2.2, bx + 2.8, by + 4.0, 0.2, "0")
    D.line(bx + 4.0, by - 2.2, bx - 2.8, by + 4.0, 0.2, "0")
  else
    D.oval(bx, by + 1.2, bw * 0.48, bh * 0.48, "0")
  end
  D.line(bx - 2.0, by + bh - 0.4, bx - 2.3, mn(ground - 1, by + bh + 1.5), 0.35)
  D.line(bx + 2.0, by + bh - 0.4, bx + 2.3, mn(ground - 1, by + bh + 1.5), 0.35)

  local hx = bx + P.lean * 1.8 + P.vx * 0.5
  local hy = mx(no_sky and 13 or 7, by - bh * 0.66 - 2.2 - P.head * 0.4)
  local sad_droop = is_sad()
  local ear_splay = sad_droop and 4.4 or (P.extra * 1.6)
  local ear_h = sad_droop and 3.4 or 7.6
  local ear_min_y = no_sky and 8 or 2
  local ear_tip_y = mx(ear_min_y, hy - ear_h)
  D.tri(hx - 4.6, hy - 1.2, hx - 5.4 - ear_splay, ear_tip_y, hx - 1.0, hy - 3.4)
  D.tri(hx + 4.6, hy - 1.2, hx + 5.4 + ear_splay, ear_tip_y, hx + 1.0, hy - 3.4)
  D.tri(hx - 4.0, hy - 2.2, hx - 4.5 - ear_splay * 0.7, mx(ear_min_y + 1, hy - (ear_h - 1.8)), hx - 1.8, hy - 3.6, "0")
  D.tri(hx + 4.0, hy - 2.2, hx + 4.5 + ear_splay * 0.7, mx(ear_min_y + 1, hy - (ear_h - 1.8)), hx + 1.8, hy - 3.6, "0")
  D.oval(hx, hy, 5.2, 4.2)

  local face_use = twirling and 1 or (sad_droop and 8 or P.face)
  local eye_dir = twirling and (cos(tw * 2 * pi) >= 0 and dir or -dir) or dir
  draw_eyes(hx, hy, eye_dir, face_use, true)

  if P.mood == "panic" or P.mood == "alert" or P.mood == "hurry" or P.face == 2 then
    local pulse = (fr % 6)
    local sx = clamp(hx + dir * (7 + pulse * 1.8), 6, cols - 6)
    D.line(sx, hy - 2.5, sx + dir * 1.5, hy, 0); D.line(sx + dir * 1.5, hy, sx, hy + 2.5, 0)
    if pulse >= 2 then
      local sx2 = clamp(sx + dir * 3.5, 6, cols - 6)
      D.line(sx2, hy - 3.8, sx2 + dir * 1.8, hy, 0); D.line(sx2 + dir * 1.8, hy, sx2, hy + 3.8, 0)
    end
  end

  if (not opts.no_props and not sad_droop and P.mood ~= "calm" and P.face ~= 4) or P.mood == "chase" or P.mood == "twirl" then
    local fx = clamp(ffx, 6, cols - 6)
    local fy = clamp(ffy, no_sky and 12 or 5, ground - 5)
    local near = abs(fx - bx) < 11 and abs(fy - by) < 8
    D.oval(fx, fy, 1.0, 1.0)
    if near or fr % 6 < 3 or P.face == 1 then
      local r = near and 3.0 or 2.0
      D.span(fy - r, fx, fx); D.span(fy + r, fx, fx)
      D.span(fy, fx - r, fx - r); D.span(fy, fx + r, fx + r)
    end
  end
end

local function draw_into(grid, opts)
  opts = opts or {}
  local cols = opts.cols or (grid[1] and #grid[1]) or 100
  local rows = #grid
  local ground = opts.ground or (rows - 6)
  D.load(grid)
  draw_rig({cols = cols, ground = ground, no_floor = opts.no_floor, no_sky = opts.no_sky, no_props = opts.no_props})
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
  draw_rig({cols = cols, ground = ground, no_floor = opts.no_floor, no_sky = opts.no_sky, no_props = opts.no_props})
  if opts.direct and D.direct then
    return {type = "grid", x = x0, y = y0, cols = cols, rows = rows, scale = scale, draw_buf = true}
  end
  return {type = "grid", x = x0, y = y0, cols = cols, rows = rows, scale = scale, cells = D.cells()}
end

local function cap() return R.caption(CAPS[P.mood] or CAPS.idle) end

return {
  name = "Fig",
  nocturnal = true,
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
      {text = "FIG", x = 8, y = 2},
      {text = cap(), x = 110, y = 2, width = H.width - 118, align = "right"},
    }
  end,
}
