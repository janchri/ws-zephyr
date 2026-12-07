-- Name: Kazoo
-- Hybrid skeletal/keyframe chaotic honking goose driven by firmware hub.rig + hub.draw.
local M, H = math, hub
local sin, cos, abs, fl, mx, mn, sq = M.sin, M.cos, M.abs, M.floor, M.max, M.min, M.sqrt
local D, R = H.draw, H.rig
local P = {x = 50, vx = 0, lift = 0, squash = 1, lean = 0, head = 0, arm_l = 0, arm_r = 0, extra = 0, stride = 0, facing = 1, face = 0, frame = 0, ai = false, mood = "idle"}
local CAPS = {
  idle = "Honk? Ready for chaos", calm = "Stealth goose mode...", sneak = "Stealth goose mode...",
  sleep = "Head tucked... zzz", snooze = "Head tucked... zzz",
  cheer = "HONK!! Party time!!", boogie = "Goose boogie!!", opera = "HOOOONK!! (opera)", headbang = "Rock and HONK!!",
  hurry = "HONK!! MOVE IT!!", strut = "Goose patrol!", alert = "SHRIEK!! HONK!!", shriek = "SHRIEK!! HONK!!",
  rain = "Puddle splash time!", glare = "Staring intensely...", fluff = "Maximum fluff!!",
}

R.reset(0)
if R.set_acts then R.set_acts({"opera", "boogie", "shriek", "glare", "headbang"}) end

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

  if not opts.no_floor then D.span(ground, 1, cols) end
  if lift > 1.2 then
    D.span(ground - 1, cx - mx(2, rd(6 - lift * 0.3)), cx + mx(2, rd(6 - lift * 0.3)))
  end

  local foot_y = ground - 1 - lift
  local bw = 7.6 / sq(sqv)
  local bh = 4.5 * sqv
  local bx = cx + P.lean * 2.2
  local by = foot_y - 5.8

  -- Webbed waddling goose feet
  local st = sin(P.stride) * (abs(P.vx) > 0.1 and 2.5 or 0.3)
  D.line(bx - 1.5, by + 3.0, bx - 2.0 + st, foot_y - 0.5, 0.55)
  D.line(bx + 1.5, by + 3.0, bx + 2.0 - st, foot_y - 0.5, 0.55)
  D.span(foot_y, bx - 3.5 + st, bx + 0.5 + st)
  D.span(foot_y, bx - 0.5 - st, bx + 3.5 - st)

  -- Plump feathered goose body + upturned tail feathers
  D.oval(bx, by, bw, bh)
  D.oval(bx, by + 0.4, bw - 1.5, bh - 1.3, "0") -- crisp white goose plumage!
  D.tri(bx - dir * (bw - 1), by - 1, bx - dir * (bw + 4.0), by - 3.5 - P.extra * 1.8, bx - dir * (bw - 2), by + 1.5)

  -- Flapping goose wings driven by arm_l / arm_r
  local function wing(side, val)
    local sx, sy = bx + side * 2.5, by - 1.0
    local wy = sy - 1.5 - val * 6.5
    local wx = sx + side * (6.5 + abs(val) * 2.0)
    D.tri(sx, sy, wx, wy, sx + side * 3.5, sy + 2.0 - val * 2.5)
    D.line(sx, sy, wx, wy, 0.6)
  end
  wing(-1, P.arm_l)
  wing(1, P.arm_r)

  -- Iconic stretchy S-curved goose neck driven by P.head + P.lean!
  local nx0, ny0 = bx + dir * (bw - 2.2), by - 1.2
  local neck_h = mx(4.0, 6.2 + P.head * 0.85)
  local hx = nx0 + dir * (2.5 + P.lean * 4.0)
  local hy = ny0 - neck_h
  local mx1 = (nx0 + hx) * 0.5 - dir * 1.5
  local my1 = (ny0 + hy) * 0.5
  D.line(nx0, ny0, mx1, my1, 1.9)
  D.line(mx1, my1, hx, hy, 1.8)
  D.line(nx0, ny0, mx1, my1, 0.7, "0")
  D.line(mx1, my1, hx, hy, 0.6, "0")

  -- Goose/cockatoo head + iconic punk cockatoo mohawk crest + wide honking beak!
  D.oval(hx, hy, 3.6, 3.2)
  D.oval(hx, hy, 2.3, 2.0, "0")
  -- Dramatic 5-feather spiky punk cockatoo crest fanning out with P.extra / excitement!
  local fan = 0.65 + abs(P.extra) * 0.65 + (P.face == 2 and 0.35 or 0)
  D.line(hx - dir * 1.2, hy - 2.8, hx - dir * 5.0, hy - 2.8 - 3.2 * fan, 0.4)
  D.line(hx - dir * 0.5, hy - 3.0, hx - dir * 3.4, hy - 3.0 - 4.4 * fan, 0.45)
  D.line(hx, hy - 3.2, hx - dir * 0.8, hy - 3.2 - 5.0 * fan, 0.45)
  D.line(hx + dir * 0.8, hy - 3.0, hx + dir * 1.8, hy - 3.0 - 4.0 * fan, 0.45)
  D.line(hx + dir * 1.4, hy - 2.6, hx + dir * 3.2, hy - 2.6 - 2.8 * fan, 0.4)
  local honk = P.face ~= 4 and (P.face == 2 or P.face == 1 or P.extra > 0.55 or P.mood == "shriek" or P.mood == "opera" or P.mood == "boogie")
  local bx0 = hx + dir * 3.0
  -- Headbang flying crest-feather sparks + wide open singing/shrieking beak!
  if P.mood == "headbang" and fr % 4 < 2 then
    D.span(mx(2, hy - 8), hx - 6, hx - 5); D.span(mx(2, hy - 7), hx + 5, hx + 6)
  end
  if honk then
    -- Wide open honking/singing cockatoo beak!
    D.tri(bx0, hy - 0.8, bx0 + dir * 5.2, hy - 2.4, bx0, hy + 0.4)
    D.tri(bx0, hy + 0.5, bx0 + dir * 4.8, hy + 2.8, bx0, hy + 1.5)
    if P.mood == "opera" or P.mood == "boogie" or P.face == 1 then
      -- Floating musical eighth-notes drifting from opera singing!
      local nx = bx0 + dir * (7.5 + (fr % 6))
      local ny = mx(3, hy - 2.5 - (fr % 5) * 0.8)
      D.oval(nx, ny + 2.5, 1.1, 0.9); D.line(nx + 1.0, ny + 2.5, nx + 1.0, ny - 2.0, 0.3); D.span(ny - 2.0, nx + 1.0, nx + 3.0)
    elseif fr % 4 < 2 then
      local sx = bx0 + dir * 6.5
      D.line(sx, hy - 2.5, sx + dir * 2.5, hy - 4.0)
      D.line(sx, hy, sx + dir * 3.0, hy)
      D.line(sx, hy + 2.5, sx + dir * 2.5, hy + 4.0)
    end
  else
    D.tri(bx0, hy - 0.8, bx0 + dir * 5.0, hy + 0.4, bx0, hy + 1.4)
  end

  -- Cheeky goose eye
  local ex, ey = hx + dir * 1.0, hy - 0.5
  if P.face == 4 or P.face == 7 then
    D.span(ey, ex - 1, ex + 1)
    if P.face == 4 then D.bits(hx + 6, hy - 6 - (fr // 4) % 4, 3, 3, 0x1D7) end
  elseif P.face == 3 or P.mood == "glare" then
    D.span(ey - 0.8, ex - 1.2, ex + 1.2); D.span(ey + 0.2, ex, ex)
  else
    D.oval(ex, ey, 0.9, 0.9)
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
  name = "Kazoo",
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
      {text = "KAZOO", x = 8, y = 2},
      {text = cap(), x = 110, y = 2, width = H.width - 118, align = "right"},
    }
  end,
}
