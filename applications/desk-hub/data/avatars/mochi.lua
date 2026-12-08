-- Name: Mochi
-- Hybrid skeletal/keyframe desk cat with smooth loaf transitions, genuine moods & safe props.
local M, H = math, hub
local sin, cos, abs, fl, mx, mn, sq = M.sin, M.cos, M.abs, M.floor, M.max, M.min, M.sqrt
local D, R = H.draw, H.rig
local P = {
  x = 50, vx = 0, lift = 0, vy = 0, squash = 1, lean = 0, head = 0,
  arm_l = 0, arm_r = 0, extra = 0, stride = 0, facing = 1, face = 0,
  frame = 0, age = 0, dur = 48, ai = false, mood = "idle", choreo = "none",
}
local CAPS = {
  idle = "Purring on desk", calm = "Cozy cat loaf...", sleep = "Catnap... zzz",
  snooze = "Catnap... zzz", loaf = "Cozy cat loaf...", cheer = "Making biscuits!",
  knead = "Making biscuits!", hurry = "3AM zoomies!!", panic = "MEOW!! HURRY!!",
  zoomies = "3AM zoomies!!", alert = "Whoa!! Puffed tail!", tail = "Staring pointedly...",
  rain = "Too wet outside...", prowl = "Inspecting desk...", stretch = "Biiig stretch!",
  sad = "Airplane ears... *sigh*", behind = "Sad kitty flop...", loss = "Need chin scratches...",
  worried = "Twitchy tail...",
}

R.reset(0)
if R.set_acts then R.set_acts({
  idle = {"prowl", "zoomies", "knead", "tail", "loaf"},
  open = {"prowl", "stretch", "zoomies", "tail", "knead", "loaf"},
  cheer = {"knead", "zoomies", "stretch"},
  sad = {"loaf", "tail"}, worried = {"loaf", "tail"}, rain = {"loaf", "tail"},
  panic = {"zoomies", "tail", "prowl"}, hurry = {"zoomies", "tail", "prowl"},
  quiet = {"loaf", "stretch", "prowl"}, night = {"loaf", "stretch", "prowl"},
}) end

local loaf_t = 0
local function rd(n) return fl(n + 0.5) end
local function clamp(v, a, b) return v < a and a or v > b and b or v end
local function lerp(a, b, t) return a + (b - a) * t end
local function is_sad()
  return P.face == 8 or P.mood == "sad" or P.mood == "behind" or P.mood == "loss" or P.mood == "sulk"
end

local function step(e, ctx)
  if e ~= "tick" then return end
  R.step(P, ctx)
  local want_loaf = (P.face == 4 or P.mood == "loaf" or P.mood == "sleep" or P.mood == "snooze") and 1 or 0
  loaf_t = clamp(loaf_t + (want_loaf - loaf_t) * 0.25, 0, 1)
end

local function draw_face(hx, hy, dir, face, fr)
  local ex, ey = hx + dir * 1.1, hy - 0.3
  local lx, rx = ex - 2.3, ex + 2.3
  if face == 1 then -- happy ^ ^
    D.span(ey - 1, lx, lx, "0"); D.span(ey, lx - 1, lx - 1, "0"); D.span(ey, lx + 1, lx + 1, "0")
    D.span(ey - 1, rx, rx, "0"); D.span(ey, rx - 1, rx - 1, "0"); D.span(ey, rx + 1, rx + 1, "0")
    D.span(hy + 2, ex - 1, ex + 1, "0")
  elseif face == 2 then -- shock O O
    D.oval(lx, ey, 1.4, 1.4, "0"); D.span(ey, lx, lx)
    D.oval(rx, ey, 1.4, 1.4, "0"); D.span(ey, rx, rx)
    D.oval(ex, hy + 2.1, 1.1, 1.0, "0")
  elseif face == 3 then -- smug
    D.span(ey, lx - 1, lx + 1, "0"); D.span(ey + 1, lx, lx, "0")
    D.span(ey, rx - 1, rx + 1, "0"); D.span(ey + 1, rx, rx, "0")
    D.span(hy + 2, ex - 1, ex + 1, "0")
  elseif face == 4 then -- sleep - - + Z
    D.span(ey, lx - 1, lx + 1, "0"); D.span(ey, rx - 1, rx + 1, "0")
    D.span(hy + 2, ex, ex, "0")
    D.bits(hx + 7, mx(2, hy - 8 - (fr // 4) % 4), 3, 3, 0x1D7)
  elseif face == 5 then -- dizzy X X
    D.line(lx - 1, ey - 1, lx + 1, ey + 1, 0, "0"); D.line(lx - 1, ey + 1, lx + 1, ey - 1, 0, "0")
    D.line(rx - 1, ey - 1, rx + 1, ey + 1, 0, "0"); D.line(rx - 1, ey + 1, rx + 1, ey - 1, 0, "0")
  elseif face == 6 then -- love hearts
    D.bits(lx - 1, ey - 1, 3, 3, 0x17A, "0"); D.bits(rx - 1, ey - 1, 3, 3, 0x17A, "0")
    D.span(hy + 2, ex - 1, ex + 1, "0")
  elseif face == 7 then -- blink
    D.span(ey, lx - 1, lx + 1, "0"); D.span(ey, rx - 1, rx + 1, "0")
  elseif face == 8 then -- sad droopy cat eyes
    D.line(lx - 1.1, ey + 0.5, lx + 1.0, ey - 0.5, 0, "0")
    D.line(rx - 1.0, ey - 0.5, rx + 1.1, ey + 0.5, 0, "0")
    D.span(hy + 2.5, ex - 1, ex + 1, "0")
  else
    D.rect(lx - 0.6, ey - 1, lx + 0.6, ey + 1, "0"); D.span(ey, lx + dir * 0.4, lx + dir * 0.4)
    D.rect(rx - 0.6, ey - 1, rx + 0.6, ey + 1, "0"); D.span(ey, rx + dir * 0.4, rx + dir * 0.4)
    D.span(hy + 1.8, ex - 0.5, ex + 0.5, "0")
  end
  D.span(hy + 1, hx - 9, hx - 6.5); D.span(hy + 2.5, hx - 8.5, hx - 6.5)
  D.span(hy + 1, hx + 6.5, hx + 9); D.span(hy + 2.5, hx + 6.5, hx + 8.5)
end

local function draw_rig(opts)
  opts = opts or {}
  local cols = opts.cols or 100
  local ground = opts.ground or 37
  local fr, cx, lift = P.frame, P.x, P.lift
  local sqv = clamp(P.squash, 0.68, 1.28)
  local dir = P.facing >= 0 and 1 or -1
  local sad_droop = is_sad()
  local loaf = loaf_t > 0.5

  if not opts.no_floor then
    D.span(ground, 1, cols)
    if not opts.no_props then
      local yx = 14 + sin(fr * 0.08) * 2
      D.oval(yx, ground - 2.5, 2.3, 2.2)
      D.span(ground - 2.5, yx - 1, yx + 1, "0")
    end
  end
  if lift > 1.2 then
    D.span(ground - 1, cx - mx(2, rd(6 - lift * 0.3)), cx + mx(2, rd(6 - lift * 0.3)))
  end

  local foot_y = ground - 1 - lift
  local bw = lerp(7.0, 8.8, loaf_t) / sq(sqv)
  local bh = lerp(6.2, 5.2, loaf_t) * sqv
  local bx = cx + P.lean * 2.2
  local by = foot_y - lerp(5.2, 3.4, loaf_t)

  -- Tail: droops low when sad, puffs up on alert, swishes gracefully otherwise
  local tx0, ty0 = bx - dir * (bw - 1), by + 1
  local wag = sad_droop and -2.5 or (P.extra * 4.5 + sin(fr * 0.22) * 1.5)
  local tx1 = tx0 - dir * 4.5
  local ty1 = ty0 + (sad_droop and 2.5 or (-4.5 + wag * 0.3))
  local tx2 = tx1 - dir * (1.8 - wag * 0.35)
  local ty2 = ty1 + (sad_droop and 1.0 or (-5.2 - abs(P.extra) * 2.2))
  local thick = P.face == 2 and 1.3 or 0.85
  D.line(tx0, ty0, tx1, ty1, thick)
  D.line(tx1, ty1, tx2, ty2, thick)
  D.oval(tx2, ty2, thick + 0.3, thick + 0.3)

  D.oval(bx, by, bw, bh)
  D.oval(bx + dir * 2.0, by + 1.2, 2.2, 2.0, "0")

  if not loaf then
    local st = sad_droop and 0 or sin(P.stride) * (abs(P.vx) > 0.1 and 2.5 or 0.3)
    D.oval(bx - 4.0 + st, foot_y - 1.2, 1.8, 1.4)
    D.oval(bx + 4.0 - st, foot_y - 1.2, 1.8, 1.4)
    local lpy = foot_y - 1.4 - (sad_droop and 0 or mx(0, P.arm_l) * 5.0)
    local rpy = foot_y - 1.4 - (sad_droop and 0 or mx(0, P.arm_r) * 5.0)
    D.line(bx - 2.8, by + 2, bx - 4.2 - P.arm_l * 1.2, lpy, 0.9)
    D.line(bx + 2.8, by + 2, bx + 4.2 + P.arm_r * 1.2, rpy, 0.9)
    D.oval(bx - 4.2 - P.arm_l * 1.2, lpy, 1.5, 1.3)
    D.oval(bx + 4.2 + P.arm_r * 1.2, rpy, 1.5, 1.3)
  else
    D.oval(bx + dir * 4.5, foot_y - 0.8, 2.0, 1.0)
  end

  local age = P.age or (fr % 48)
  if not opts.no_props then
    if P.mood == "alert" or P.mood == "tail" then
      local cux = clamp(bx - dir * 13, 8, cols - 8)
      D.oval(cux, ground - 2.2, 4.2, 1.8)
      D.span(ground - 2.6, cux - 2, cux - 2, "0"); D.span(ground - 1.8, cux + 1, cux + 1, "0")
    elseif P.mood == "hurry" or P.mood == "zoomies" or P.mood == "prowl" then
      local dist = (age < 24) and (15 - age * 0.35) or 5
      local lx = clamp(bx + dir * (dist + sin(fr * 0.45) * 3), 6, cols - 6)
      if fr % 4 < 3 then D.oval(lx, ground - 2.0, 1.1, 1.1); D.span(ground - 4.0, lx, lx) end
    elseif P.mood == "knead" then
      local mx0 = clamp(bx + dir * (10 + (age > 22 and 4 or 0)), 8, cols - 10)
      if age <= 24 then
        D.rect(mx0 - 2, ground - 6, mx0 + 2, ground - 1); D.rect(mx0 - 1, ground - 5, mx0 + 1, ground - 2, "0")
        D.span(ground - 4, mx0 + 3, mx0 + 3); D.span(ground - 3, mx0 + 3, mx0 + 3)
      else
        D.rect(mx0 - 3, ground - 4, mx0 + 2, ground - 1); D.rect(mx0 - 2, ground - 3, mx0 + 1, ground - 2, "0")
      end
      if fr % 8 < 5 then D.bits(bx + dir * 7, mx(2, by - 11 - (fr // 2) % 4), 3, 3, 0x17A) end
    end
  end

  -- Cat head + airplane/droopy ears when sad!
  local hx = bx + dir * 3.0 + P.lean * 2.5
  local hy = mx(9, by - bh * 0.72 - 3.0 - P.head * 0.75)
  local es = sad_droop and 3.0 or 0
  local eh = sad_droop and 4.4 or 9.0
  D.tri(hx - 6.0, hy - 2.0, hx - 5.2 - es, hy - eh, hx - 1.2, hy - 4.2)
  D.tri(hx + 6.0, hy - 2.0, hx + 5.2 + es, hy - eh, hx + 1.2, hy - 4.2)
  D.tri(hx - 5.0, hy - 3.5, hx - 4.6 - es * 0.7, hy - (eh - 2.0), hx - 2.4, hy - 4.6, "0")
  D.tri(hx + 5.0, hy - 3.5, hx + 4.6 + es * 0.7, hy - (eh - 2.0), hx + 2.4, hy - 4.6, "0")
  D.oval(hx, hy, 6.2, 5.1)
  draw_face(hx, hy, dir, sad_droop and 8 or P.face, fr)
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
  name = "Mochi",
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
      {text = "MOCHI", x = 8, y = 2},
      {text = cap(), x = 110, y = 2, width = H.width - 118, align = "right"},
    }
  end,
}
