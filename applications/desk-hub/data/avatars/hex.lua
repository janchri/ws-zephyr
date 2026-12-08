-- Name: Hex
-- Cheerful clumsy little witch with hat-pop, broomstick flight, orb & droopy-hat sad mood.
local M, H = math, hub
local sin, cos, abs, fl, mx, mn, sq = M.sin, M.cos, M.abs, M.floor, M.max, M.min, M.sqrt
local D, R = H.draw, H.rig
local P = {
  x = 50, vx = 0, lift = 0, vy = 0, squash = 1, lean = 0, head = 0,
  arm_l = 0, arm_r = 0, extra = 0, stride = 0, facing = 1, face = 0,
  frame = 0, age = 0, dur = 48, ai = false, mood = "idle", choreo = "none",
}
local CAPS = {
  idle = "Practicing desk spells", calm = "Pondering the orb...", orb = "Pondering the orb...",
  sleep = "Hat over eyes... zzz", snooze = "Hat over eyes... zzz",
  cheer = "Sparkle spell!!", firework = "Boom!! Totally meant that",
  hurry = "Summoning broomstick!", panic = "BROOMSTICK!! MOVE IT!!",
  levitate = "Look! No gravity!", strut = "Spellcaster on duty",
  alert = "Oops!! Miscast!!", hatdrop = "Whoa! Lost my hat!",
  rain = "Who cast rain?!", storm = "Storm spell misfire!", bow = "Ta-da!!",
  sad = "Spell fizzled... *sigh*", behind = "Need a comeback charm...",
  loss = "Wand out of mana...", worried = "Checking potion notes...",
}

R.reset(0)
if R.set_acts then R.set_acts({
  idle = {"firework", "storm", "hatdrop", "orb", "levitate", "bow"},
  open = {"strut", "levitate", "storm", "hatdrop", "firework", "orb", "bow", "snooze"},
  cheer = {"firework", "bow", "levitate", "strut"},
  sad = {"hatdrop", "orb"}, worried = {"hatdrop", "orb"},
  panic = {"levitate", "hatdrop"}, hurry = {"levitate", "hatdrop"},
  quiet = {"orb", "snooze"}, night = {"orb", "snooze"},
  rain = {"storm", "orb"},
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
  local age = P.age or (fr % 48)
  local sqv = clamp(P.squash, 0.70, 1.26)
  local dir = P.facing >= 0 and 1 or -1
  local sad_droop = is_sad()
  local min_sky = opts.no_sky and 11 or 3

  if not opts.no_floor then D.span(ground, 1, cols) end
  if lift > 1.2 then
    D.span(ground - 1, cx - mx(2, rd(6 - lift * 0.3)), cx + mx(2, rd(6 - lift * 0.3)))
  end

  local foot_y = ground - 1 - lift
  local bh = 8.2 * sqv
  local bw = 6.2 / sq(sqv)
  local bx = cx + P.lean * 2.4
  local by = foot_y - 6.0

  if lift > 1.8 then
    D.line(bx - dir * 10, foot_y + 1, bx + dir * 9, foot_y + 0.2, 0.5)
    D.tri(bx - dir * 9, foot_y + 1, bx - dir * 14, foot_y - 1.5, bx - dir * 14, foot_y + 3.2)
  else
    local st = sad_droop and 0 or sin(P.stride) * (abs(P.vx) > 0.1 and 2.3 or 0.2)
    D.rect(bx - 3.2 + st, foot_y - 1.6, bx - 0.8 + st, foot_y)
    D.rect(bx + 0.8 - st, foot_y - 1.6, bx + 3.2 - st, foot_y)
  end

  D.tri(bx, by - bh * 0.65, bx - bw - 1.5, foot_y - 1.5, bx + bw + 1.5, foot_y - 1.5)
  D.rect(bx - 2.0, by - bh * 0.45, bx + 2.0, by - bh * 0.32, "0")
  D.span(foot_y - 3, bx - 3, bx - 3, "0"); D.span(foot_y - 3, bx + 3, bx + 3, "0")

  local sy = by - bh * 0.35
  local al = sad_droop and -0.85 or P.arm_l
  local ar = sad_droop and -0.85 or P.arm_r
  local lax = bx - bw * 0.7 - cos(-0.4 + al * 1.2) * 4.5
  local lay = sy - sin(-0.4 + al * 1.2) * 4.5
  D.line(bx - 2.5, sy, lax, lay, 0.8)
  local rax = bx + bw * 0.7 + cos(-0.4 + ar * 1.2) * 4.5
  local ray = sy - sin(-0.4 + ar * 1.2) * 4.5
  D.line(bx + 2.5, sy, rax, ray, 0.8)

  if P.mood == "orb" then
    local ox, oy = bx + dir * 7.5, sy + 1.0
    D.oval(ox, oy, 3.0, 3.0); D.oval(ox, oy, 1.9, 1.9, "0")
    if fr % 4 < 2 then D.span(oy - 0.5, ox - 0.5, ox + 0.5) end
  else
    local wx = rax + dir * 4.5
    local wy = mn(ground - 2, ray + (sad_droop and 3.5 or (-3.5 - ar * 2.0)))
    D.line(rax, ray, wx, wy, 0.35)
    if (not sad_droop) and (abs(P.extra) > 0.35 or P.face == 1 or P.mood == "panic") then
      local sp = (fr % 4 < 2) and 2.5 or 1.6
      D.span(wy, wx - sp, wx + sp); D.line(wx, wy - sp, wx, wy + sp)
    else
      D.oval(wx, wy, 0.8, 0.8)
    end
  end

  local hx = bx + P.lean * 2.6
  local hy = mx(min_sky + 7, by - bh * 0.65 - 3.2 - P.head * 0.7)
  D.oval(hx, hy, 4.6, 4.0)
  D.oval(hx, hy + 0.3, 3.5, 3.0, "0")
  local ex, ey = hx + dir * 0.6, hy + 0.2
  local lx, rx = ex - 1.5, ex + 1.5
  local face = sad_droop and 8 or P.face
  if face == 4 or face == 7 then
    D.span(ey, lx - 0.7, lx + 0.7); D.span(ey, rx - 0.7, rx + 0.7)
    if face == 4 then D.bits(hx + 7, mx(min_sky, hy - 10 - (fr // 4) % 4), 3, 3, 0x1D7) end
  elseif face == 1 or face == 6 then
    D.span(ey - 0.8, lx, lx); D.span(ey + 0.2, lx - 0.8, lx - 0.8); D.span(ey + 0.2, lx + 0.8, lx + 0.8)
    D.span(ey - 0.8, rx, rx); D.span(ey + 0.2, rx - 0.8, rx - 0.8); D.span(ey + 0.2, rx + 0.8, rx + 0.8)
    D.span(hy + 2.0, ex - 1, ex + 1)
  elseif face == 2 then
    D.oval(lx, ey, 1.0, 1.0); D.oval(rx, ey, 1.0, 1.0); D.oval(ex, hy + 2.0, 0.9, 0.9)
  elseif face == 8 then
    D.line(lx - 0.8, ey + 0.4, lx + 0.7, ey - 0.4, 0)
    D.line(rx - 0.7, ey - 0.4, rx + 0.8, ey + 0.4, 0)
    D.span(hy + 2.2, ex - 0.8, ex + 0.8)
  else
    D.rect(lx - 0.4, ey - 0.7, lx + 0.4, ey + 0.7)
    D.rect(rx - 0.4, ey - 0.7, rx + 0.4, ey + 0.7)
    D.span(hy + 2.0, ex - 0.8, ex + 0.8)
  end

  -- Oversized pointed witch hat: pops high on hatdrop, droops floppy tip over eyes when sad!
  local hpop = (P.mood == "hatdrop" and (2.0 + sin(mn(1, age / 24) * 3.1416) * 4.5) or 0) + mx(0, P.head) * 0.45
  local brim_y = hy - (sad_droop and 1.2 or 2.6) - hpop
  local tip_x = hx + (sad_droop and -dir * 6.5 or (-dir * 2.5 + P.extra * 4.5 - P.vx * 0.8))
  local tip_y = mx(min_sky, brim_y - (sad_droop and 4.2 or 7.8))
  D.oval(hx, brim_y, 9.2, 1.8)
  D.tri(hx - 5.2, brim_y, hx + 5.2, brim_y, tip_x, tip_y)
  D.span(brim_y - 1.5, hx - 3.8, hx + 3.8, "0")

  if P.mood == "firework" or (P.mood == "cheer" and age < 32) then
    local fx = clamp(bx + dir * 13, 8, cols - 8)
    if age < 16 then
      local ry = mx(min_sky + 1, hy - age * 0.5)
      D.oval(fx, ry, 1.1, 1.1); D.span(ry + 2, fx, fx)
    else
      local rad = mn(5.0, 2.0 + (age - 16) * 0.25)
      local fy = mx(min_sky + 5, hy - 6)
      D.span(fy, fx - rad, fx + rad); D.line(fx, fy - rad, fx, fy + rad)
      D.span(fy - rad * 0.7, fx - rad * 0.7, fx - rad * 0.7); D.span(fy - rad * 0.7, fx + rad * 0.7, fx + rad * 0.7)
      D.span(fy + rad * 0.7, fx - rad * 0.7, fx - rad * 0.7); D.span(fy + rad * 0.7, fx + rad * 0.7, fx + rad * 0.7)
    end
  elseif P.mood == "storm" or P.mood == "rain" then
    local cy = mx(min_sky + 2, brim_y - 7)
    D.oval(hx - 3, cy, 3.2, 1.8); D.oval(hx + 3, cy, 3.2, 1.8); D.oval(hx, cy - 1.2, 3.8, 2.0)
    if age > 10 and fr % 6 < 3 then
      D.line(hx, cy + 2, hx - 1.8, cy + 4.5); D.line(hx - 1.8, cy + 4.5, hx + 1.2, cy + 6.8)
    else
      D.span(cy + 3 + (fr % 3), hx - 2, hx - 2); D.span(cy + 4 + ((fr + 1) % 3), hx + 2, hx + 2)
    end
  end
  if P.mood == "hatdrop" or P.face == 2 then
    D.line(hx - 1, hy - 3.5, hx - 2.5, mx(min_sky, hy - 5.5))
    D.line(hx + 1, hy - 3.5, hx + 2.5, mx(min_sky, hy - 5.5))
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
  name = "Hex",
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
      {text = "HEX", x = 8, y = 2},
      {text = cap(), x = 110, y = 2, width = H.width - 118, align = "right"},
    }
  end,
}
