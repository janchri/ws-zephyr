-- Name: Fig
-- Hybrid skeletal/keyframe fruit bat with firefly tag, detailed wings & branch perch.
local M, H = math, hub
local sin, cos, abs, fl, mx, mn, sq = M.sin, M.cos, M.abs, M.floor, M.max, M.min, M.sqrt
local D, R = H.draw, H.rig
local P = {x = 50, vx = 0, lift = 5, squash = 1, lean = 0, head = 0, arm_l = 0, arm_r = 0, extra = 0, stride = 0, facing = 1, face = 0, frame = 0, ai = false, mood = "idle"}
local CAPS = {
  idle = "Playing tag with firefly", calm = "Perched on branch...", sleep = "Hanging upside down", hang = "Hanging upside down",
  perch = "Quiet dusk watch...", cheer = "Caught the firefly!", twirl = "Happy loop-de-loop!",
  hurry = "Night swoop!!", chase = "Almost got it!!", alert = "Eek!! Echo ping!!", rain = "Tucking wings dry",
}

-- Fig naturally hovers in mid-air above the desk.
R.reset(5)
if R.set_acts then R.set_acts({"chase", "twirl", "chase", "perch"}) end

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
  local sqv = mx(0.72, mn(1.26, P.squash))
  local dir = P.facing >= 0 and 1 or -1
  local hang = (P.face == 4 or P.mood == "hang" or P.mood == "sleep") and not P.ai

  if not opts.no_floor then D.span(ground, 1, cols) end
  if not opts.no_sky and not opts.no_props then
    -- Delicate twinkling stars in Solo mode
    for i, s in ipairs({{14, 5}, {36, 7}, {76, 4}, {88, 8}}) do
      if (fr + i * 5) % 14 < 9 then D.span(s[2], s[1], s[1]) end
    end
  end

  local hover = hang and 0 or (sin(fr * 0.28) * 1.8)
  local bx = cx + P.lean * 3.0
  local by = hang and 13.5 or mn(ground - 9, mx(15, ground - 10 - lift + hover))

  if hang then
    -- Gnarled wooden perch branch with tiny leaves + wrapped cocoon bat hanging upside down
    D.line(bx - 14, 3, bx + 14, 4, 0.7)
    D.line(bx - 12, 3, bx - 16, 1, 0.35)
    D.oval(bx + 11, 2.5, 2.2, 1.0); D.oval(bx - 10, 5.2, 2.0, 1.0)
    -- Little feet gripping branch
    D.line(bx - 1.6, 4.0, bx - 1.6, 6.8, 0.55)
    D.line(bx + 1.6, 4.0, bx + 1.6, 6.8, 0.55)
    -- Wrapped wing cocoon with crisp folded creases
    D.oval(bx, by, 5.8, 6.8)
    D.line(bx - 4.2, by - 2.2, bx + 3.8, by + 2.5, 0.2, "0")
    D.line(bx + 4.2, by - 2.2, bx - 3.2, by + 2.8, 0.2, "0")
    -- Upside-down head, notched ears, closed eyes & Zzz
    D.oval(bx, by + 5.6, 4.5, 3.6)
    D.tri(bx - 4.2, by + 7.2, bx - 5.2, by + 12.6, bx - 1.0, by + 8.5)
    D.tri(bx + 4.2, by + 7.2, bx + 5.2, by + 12.6, bx + 1.0, by + 8.5)
    D.tri(bx - 3.6, by + 8.0, bx - 4.3, by + 10.8, bx - 2.0, by + 8.6, "0")
    D.tri(bx + 3.6, by + 8.0, bx + 4.3, by + 10.8, bx + 2.0, by + 8.6, "0")
    D.span(by + 5.4, bx - 2.6, bx - 0.8, "0"); D.span(by + 5.4, bx + 0.8, bx + 2.6, "0")
    D.bits(bx + 8, by - 2 - (fr // 4) % 4, 3, 3, 0x1D7)
    return
  end

  -- Soft ground shadow directly beneath hovering bat
  local sw = mx(2, rd(5 - (ground - by) * 0.12))
  D.span(ground - 1, bx - sw, bx + sw)

  -- Detailed multi-finger scalloped bat wings with white wing-rib highlights
  local auto_flap = sin(fr * 0.52) * 0.58
  local function wing(side, val)
    local v = mx(-1, mn(1, val * 0.65 + auto_flap))
    local sx, sy = bx + side * 4.2, by - 1.0
    local wr_x, wr_y = sx + side * 6.4, sy - 3.4 - v * 5.2
    local tip_x, tip_y = sx + side * (12.8 - abs(v) * 1.6), sy - 0.8 - v * 7.8
    local bot_x, bot_y = sx + side * 6.8, sy + 4.4 - v * 1.8
    D.tri(sx, sy, wr_x, wr_y, bot_x, bot_y)
    D.tri(wr_x, wr_y, tip_x, tip_y, bot_x, bot_y)
    -- Little wing-thumb claw at wrist
    D.span(wr_y - 1.2, wr_x, wr_x + side * 0.6)
    -- Crisp white wing-finger rib + scalloped bottom cutouts
    D.line(wr_x, wr_y + 0.8, bot_x, bot_y - 0.5, 0, "0")
    D.oval(sx + side * 4.2, bot_y + 1.0, 2.0, 1.5, "0")
    D.oval(sx + side * 9.2, (tip_y + bot_y) * 0.5 + 1.5, 2.1, 1.5, "0")
  end
  wing(-1, P.arm_l)
  wing(1, P.arm_r)

  -- Fuzzy fruit-bat torso + pale belly tuft + dangling little feet
  local bw = 5.4 / sq(sqv)
  local bh = 5.8 * sqv
  D.oval(bx, by, bw, bh)
  D.oval(bx, by + 1.2, bw * 0.48, bh * 0.48, "0")
  D.line(bx - 2.0, by + bh - 0.5, bx - 2.4, by + bh + 1.6, 0.35)
  D.line(bx + 2.0, by + bh - 0.5, bx + 2.4, by + bh + 1.6, 0.35)

  -- Detailed fox-bat head + tall notched ears
  local hx = bx + P.lean * 1.8
  local hy = by - bh * 0.68 - 2.4 - P.head * 0.5
  local ear_tilt = P.extra * 1.8
  D.tri(hx - 4.8, hy - 1.4, hx - 5.6 - ear_tilt, hy - 9.0, hx - 1.0, hy - 3.6)
  D.tri(hx + 4.8, hy - 1.4, hx + 5.6 + ear_tilt, hy - 9.0, hx + 1.0, hy - 3.6)
  D.tri(hx - 4.1, hy - 2.6, hx - 4.6 - ear_tilt * 0.7, hy - 6.8, hx - 2.0, hy - 3.9, "0")
  D.tri(hx + 4.1, hy - 2.6, hx + 4.6 + ear_tilt * 0.7, hy - 6.8, hx + 2.0, hy - 3.9, "0")
  D.oval(hx, hy, 5.3, 4.3)

  -- Big luminous eyes + tiny fangs
  local ex, ey = hx + dir * 0.8, hy - 0.5
  local lx, rx = ex - 2.1, ex + 2.1
  if P.face == 1 then
    D.span(ey - 1, lx, lx, "0"); D.span(ey, lx - 1, lx - 1, "0"); D.span(ey, lx + 1, lx + 1, "0")
    D.span(ey - 1, rx, rx, "0"); D.span(ey, rx - 1, rx - 1, "0"); D.span(ey, rx + 1, rx + 1, "0")
  elseif P.face == 2 then
    D.oval(lx, ey, 1.4, 1.4, "0"); D.span(ey, lx, lx)
    D.oval(rx, ey, 1.4, 1.4, "0"); D.span(ey, rx, rx)
  elseif P.face == 6 then
    D.bits(lx - 1, ey - 1, 3, 3, 0x17A, "0"); D.bits(rx - 1, ey - 1, 3, 3, 0x17A, "0")
  elseif P.face == 7 then
    D.span(ey, lx - 1, lx + 1, "0"); D.span(ey, rx - 1, rx + 1, "0")
  else
    D.oval(lx, ey, 1.3, 1.4, "0"); D.span(ey, lx + dir * 0.4, lx + dir * 0.4)
    D.oval(rx, ey, 1.3, 1.4, "0"); D.span(ey, rx + dir * 0.4, rx + dir * 0.4)
  end
  D.span(hy + 1.9, ex - 1.3, ex - 1.3, "0"); D.span(hy + 1.9, ex + 1.3, ex + 1.3, "0")

  -- Signature quirk: playful glowing firefly tag (swoops in & bursts with celebration sparkles on catch!)
  local age = P.age or (fr % 48)
  if not opts.no_props or P.mood == "twirl" or P.mood == "chase" then
    local caught = P.mood == "twirl" or (P.mood == "chase" and age > 28)
    local dist = caught and 9 or (16 + sin(fr * 0.18) * 4)
    local ffx = mx(6, mn(cols - 6, bx + dir * dist))
    local ffy = mx(4, mn(ground - 6, by - 3 + cos(fr * 0.24) * (caught and 2 or 5)))
    D.oval(ffx, ffy, 1.0, 1.0)
    if caught or fr % 6 < 3 or P.face == 1 then
      local r = caught and 3.0 or 2.2
      D.span(ffy - r, ffx, ffx); D.span(ffy + r, ffx, ffx)
      D.span(ffy, ffx - r, ffx - r); D.span(ffy, ffx + r, ffx + r)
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
