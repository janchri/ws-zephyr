-- Name: Ember
-- Hybrid skeletal/keyframe fire dragon with ribbed wings, dorsal spikes, fire sneeze & curled sleep.
local M, H = math, hub
local sin, cos, abs, fl, mx, mn, sq = M.sin, M.cos, M.abs, M.floor, M.max, M.min, M.sqrt
local D, R = H.draw, H.rig
local P = {x = 50, vx = 0, lift = 0, squash = 1, lean = 0, head = 0, arm_l = 0, arm_r = 0, extra = 0, stride = 0, facing = 1, face = 0, frame = 0, ai = false, mood = "idle"}
local CAPS = {
  idle = "Guarding the desk", calm = "Warm cozy scales", sleep = "Curled by tail flame",
  cheer = "Dragon jig!!", dance = "Dragon jig!!", fire = "One giant sneeze!!", purr = "Chin scratches...",
  hurry = "On the wing!!", fly = "Wing stretch!!", alert = "ACHOO!! Flame on!!",
  rain = "Ugh, damp scales...", sulk = "Singed my snack...", tall = "On tiptoes!",
}

R.reset(0)
if R.set_acts then R.set_acts({"idle", "fire", "fly", "dance", "sulk"}) end

local function rd(n) return fl(n + 0.5) end

local function step(e, ctx)
  if e ~= "tick" then return end
  R.step(P, ctx)
end

local function draw_flame(fx, fy, fr, big)
  local flh = (big and 3.6 or 2.4) + (fr % 3) * 0.7
  local rw = big and 2.1 or 1.5
  D.oval(fx, fy - 0.8, rw, rw)
  D.tri(fx - rw, fy - 1.2, fx + rw, fy - 1.2, fx + sin(fr * 0.7) * 1.1, fy - 1.5 - flh)
  if fr % 2 == 0 then D.oval(fx, fy - 0.8, rw * 0.45, rw * 0.5, "0") end
end

local function draw_rig(opts)
  opts = opts or {}
  local cols = opts.cols or 100
  local ground = opts.ground or 37
  local fr, cx, lift = P.frame, P.x, P.lift
  local sqv = mx(0.70, mn(1.28, P.squash))
  local dir = P.facing >= 0 and 1 or -1
  local asleep = (P.face == 4 or P.mood == "sleep") and not P.ai

  if not opts.no_floor then D.span(ground, 1, cols) end

  if asleep then
    -- Curled cozy dragon ball with folded wing, snout tucked & warm nightlight tail flame!
    local bx, by = cx, ground - 4.8
    D.oval(bx, by, 8.8, 4.6)
    D.line(bx - 4, by - 1.5, bx + 3, by + 1.5, 0.25, "0") -- folded wing edge
    D.oval(bx + dir * 5.2, by + 0.4, 4.2, 3.2) -- tucked head
    D.tri(bx + dir * 3.0, by - 2.2, bx + dir * 0.8, by - 5.5, bx + dir * 4.5, by - 2.6) -- horn
    D.span(by + 0.2, bx + dir * 5.0, bx + dir * 7.0, "0") -- closed sleeping eye
    -- Tail wrapped forward with soft flickering nightlight flame!
    local tx, ty = bx - dir * 9.5, ground - 2.2
    D.line(bx - dir * 7.0, by + 1.8, tx, ty, 1.1)
    draw_flame(tx, ty - 0.8, fr, false)
    D.bits(bx + 8, by - 7 - (fr // 4) % 4, 3, 3, 0x1D7)
    return
  end

  if lift > 1.2 then
    D.span(ground - 1, cx - mx(2, rd(6 - lift * 0.3)), cx + mx(2, rd(6 - lift * 0.3)))
  end

  local foot_y = ground - 1 - lift
  local bh = 6.8 * sqv
  local bw = 5.6 / sq(sqv)
  local bx = cx + P.lean * 2.4
  local by = foot_y - 5.6

  -- Sculpted ribbed dragon wings driven by arm_l / arm_r + automatic flap in flight
  local flap = lift > 1.5 and sin(fr * 0.85) * 0.65 or 0
  local function wing(side, val)
    local v = mx(-1, mn(1, val + flap))
    local sx, sy = bx + side * (bw - 1.0), by - 2.0
    local wr_x, wr_y = sx + side * 5.2, sy - 3.2 - v * 5.0
    local tip_x, tip_y = sx + side * (10.5 - abs(v) * 1.5), sy - 1.8 - v * 7.2
    local bot_x, bot_y = sx + side * 5.5, sy + 3.0 - v * 2.2
    D.tri(sx, sy, wr_x, wr_y, bot_x, bot_y)
    D.tri(wr_x, wr_y, tip_x, tip_y, bot_x, bot_y)
    D.line(wr_x, wr_y + 0.6, bot_x, bot_y - 0.4, 0, "0") -- white wing rib
    D.oval(sx + side * 3.8, bot_y + 1.0, 1.6, 1.2, "0") -- scallop
  end
  wing(-1, P.arm_l)
  wing(1, P.arm_r)

  -- Spiny curving dragon tail + multi-layer flame tip
  local tx0, ty0 = bx - dir * (bw - 1), by + 2.4
  local tx1, ty1 = tx0 - dir * 5.5, ty0 + 0.6 - P.extra * 2.2
  local tx2, ty2 = tx1 - dir * 4.2, ty1 - 3.2 - P.extra * 2.8
  D.line(tx0, ty0, tx1, ty1, 1.4)
  D.line(tx1, ty1, tx2, ty2, 0.85)
  D.span(ty1 - 1.6, tx1, tx1) -- tail spine
  if P.mood == "rain" or P.mood == "sulk" then
    -- Damp sputtering ember + little steam puff
    D.oval(tx2, ty2 - 0.5, 1.1, 1.1)
    if fr % 6 < 3 then D.span(ty2 - 3, tx2, tx2) end
  else
    draw_flame(tx2, ty2 - 0.5, fr, P.mood == "fire" or P.face == 1)
  end

  -- Clawed dragon legs + feet
  local st = sin(P.stride) * (abs(P.vx) > 0.1 and 2.3 or 0.2)
  D.rect(bx - 3.8 + st, foot_y - 2.6, bx - 1.2 + st, foot_y)
  D.rect(bx + 1.2 - st, foot_y - 2.6, bx + 3.8 - st, foot_y)
  D.span(foot_y, bx - 4.5 + st, bx - 4.0 + st); D.span(foot_y, bx + 4.0 - st, bx + 4.5 - st)

  -- Chunky dragon torso + dorsal back spikes + ribbed belly scales
  D.oval(bx, by, bw, bh)
  for i = -1, 1 do
    D.span(by + i * 2.0 + 0.5, bx + dir * 1.1 - 2.3, bx + dir * 1.1 + 2.3, "0")
    D.tri(bx - dir * (bw - 0.2), by + i * 2.4 - 1.2, bx - dir * (bw + 2.0), by + i * 2.4, bx - dir * (bw - 0.2), by + i * 2.4 + 1.0)
  end

  -- Sculpted horned dragon head + snout + nostrils
  local hx = bx + dir * 2.3 + P.lean * 2.0
  local hy = by - bh * 0.72 - 3.4 - P.head * 0.8
  D.tri(hx - dir * 2.5, hy - 3.2, hx - dir * 6.4, hy - 8.6, hx - dir * 0.2, hy - 4.0)
  D.tri(hx - dir * 0.2, hy - 3.5, hx - dir * 3.0, hy - 9.0, hx + dir * 2.0, hy - 4.0)
  D.oval(hx, hy, 5.2, 4.4)
  D.oval(hx + dir * 4.2, hy + 0.8, 3.3, 2.4)
  D.span(hy + 0.2, hx + dir * 6.2, hx + dir * 6.2, "0") -- tiny nostril

  -- Expressive dragon eye
  local ex, ey = hx + dir * 1.8, hy - 0.8
  if P.face == 7 then
    D.span(ey, ex - 1, ex + 1, "0")
  elseif P.face == 1 or P.face == 6 then
    D.span(ey - 1, ex, ex, "0"); D.span(ey, ex - 1, ex - 1, "0"); D.span(ey, ex + 1, ex + 1, "0")
  elseif P.face == 2 then
    D.oval(ex, ey, 1.5, 1.5, "0"); D.span(ey, ex, ex)
  else
    D.rect(ex - 1.0, ey - 1.0, ex + 1.0, ey + 1.0, "0")
    D.span(ey, ex + dir * 0.5, ex + dir * 0.5)
  end

  -- Multi-beat dragon fire sneeze: deep puff inhale (age<14) -> huge flame blast + dual smoke rings!
  local age = P.age or (fr % 48)
  if P.mood == "fire" or P.face == 1 or P.face == 2 or P.extra > 0.72 then
    if P.mood == "fire" and age < 14 then
      -- Puffed-up inhale cheeks before the sneeze!
      D.oval(hx + dir * 2.5, hy + 1.2, 2.8, 2.2)
    else
      local fx = hx + dir * 8.2
      local fy = hy + 0.8
      local p1 = 2.0 + (fr % 4) * 1.1
      D.oval(fx + dir * p1, fy, 2.5, 1.9)
      if fr % 2 == 0 then D.oval(fx + dir * p1, fy, 1.1, 0.8, "0") end
      local rx = fx + dir * (p1 + 4.8)
      local ry = fy - 1.4 - (fr % 4) * 0.7
      D.oval(rx, ry, 2.2, 2.2); D.oval(rx, ry, 1.1, 1.1, "0")
      if age > 22 then
        local r2x = fx + dir * (p1 + 9.2)
        D.oval(r2x, ry - 2.2, 1.8, 1.8); D.oval(r2x, ry - 2.2, 0.9, 0.9, "0")
      end
    end
  elseif P.mood == "rain" or P.mood == "sulk" then
    local sy = hy - 5.5 - (fr % 5)
    D.span(sy, hx + dir * 1.5, hx + dir * 1.5)
    D.span(sy - 2, hx + dir * 2.5, hx + dir * 2.5)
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
  name = "Ember",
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
      {text = "EMBER", x = 8, y = 2},
      {text = cap(), x = 110, y = 2, width = H.width - 118, align = "right"},
    }
  end,
}
