-- Name: Bandit
-- Cheeky desk raccoon with fixed trash-bin home, smooth dive/peek transitions & genuine moods.
local M, H = math, hub
local sin, cos, abs, fl, mx, mn, sq, pi = M.sin, M.cos, M.abs, M.floor, M.max, M.min, M.sqrt, M.pi
local D, R = H.draw, H.rig
local P = {
  x = 50, vx = 0, lift = 0, vy = 0, squash = 1, lean = 0, head = 0,
  arm_l = 0, arm_r = 0, extra = 0, stride = 0, facing = 1, face = 0,
  frame = 0, age = 0, dur = 48, ai = false, mood = "idle", choreo = "none",
}
local CAPS = {
  idle = "Totally innocent...", calm = "Keeping watch quietly...",
  sleep = "Curled in bin... zzz", snooze = "Curled in bin... zzz",
  cheer = "Shiny loot found!!", helmet = "Behold! Sir Trash!",
  hurry = "Scatter!! Move it!!", panic = "RUN!! DON'T MISS IT!!",
  alert = "Caught red-pawed!!", caught = "I was just tidying!",
  rain = "Washing my snacks...", wash = "Wait... where'd it go?!",
  slink = "Nothing suspicious...", peek = "Psst... got snacks?",
  dive = "*CLATTER* *CLANG*", sad = "Aww... rough one...",
  behind = "Nooo... my snacks...", loss = "Tough break, pal...",
  worried = "Checking nervously...",
}

R.reset(0)
if R.set_acts then R.set_acts({
  idle = {"slink", "dive", "helmet", "wash", "peek"},
  cheer = {"helmet", "dive", "peek"},
  sad = {"slink", "peek", "caught"}, worried = {"slink", "peek", "caught"},
  panic = {"caught", "slink", "peek"}, hurry = {"caught", "slink", "peek"},
  quiet = {"peek", "slink", "snooze"}, night = {"peek", "slink", "snooze"},
  rain = {"wash", "slink", "peek"},
}) end

local bin_x, bin_t, no_props_ctx = 24, 0, false
local BIN_CTX = {focus_x = 24}
local function rd(n) return fl(n + 0.5) end
local function clamp(v, a, b) return v < a and a or v > b and b or v end
local function lerp(a, b, t) return a + (b - a) * t end

local function is_sad()
  return P.face == 8 or P.mood == "sad" or P.mood == "behind" or P.mood == "loss" or P.mood == "sulk"
end

local function step(e, ctx)
  if e ~= "tick" then return end
  no_props_ctx = ctx and ctx.no_props or false
  if ctx and ctx.avoid_x and abs(bin_x - ctx.avoid_x) < 26 then
    bin_x = ctx.avoid_x < 48 and 72 or 24
  end
  local want_bin = (not no_props_ctx) and (P.mood == "sleep" or P.mood == "snooze" or P.mood == "peek" or P.mood == "dive")
  if want_bin and not (ctx and ctx.focus_x) then
    BIN_CTX.focus_x = bin_x
    BIN_CTX.avoid_x = ctx and ctx.avoid_x or nil
    BIN_CTX.look_x = ctx and ctx.look_x or nil
    BIN_CTX.ambient = ctx and ctx.ambient or nil
    R.step(P, BIN_CTX)
  else
    R.step(P, ctx)
  end

  local target_in = (not no_props_ctx) and (P.mood == "sleep" or P.mood == "snooze" or P.mood == "peek") and abs(P.x - bin_x) < 5.5
  bin_t = clamp(bin_t + ((target_in and 1 or 0) - bin_t) * 0.25, 0, 1)
end

local function draw_raccoon_head(hx, hy, dir, face, fr, sad_droop)
  local ear_s = sad_droop and 2.5 or 0
  local ear_h = sad_droop and 4.5 or 8.0
  D.tri(hx - 6.8, hy - 1.4, hx - 5.6 - ear_s, hy - ear_h, hx - 1.6, hy - 3.6)
  D.tri(hx + 6.8, hy - 1.4, hx + 5.6 + ear_s, hy - ear_h, hx + 1.6, hy - 3.6)
  D.tri(hx - 5.6, hy - 2.6, hx - 5.1 - ear_s * 0.7, hy - (ear_h - 1.8), hx - 2.8, hy - 3.8, "0")
  D.tri(hx + 5.6, hy - 2.6, hx + 5.1 + ear_s * 0.7, hy - (ear_h - 1.8), hx + 2.8, hy - 3.8, "0")

  D.oval(hx, hy, 7.6, 4.3)
  D.tri(hx - 5.2, hy + 1.5, hx + 5.2, hy + 1.5, hx + dir * 1.2, hy + 6.0)
  D.oval(hx, hy + 0.2, 6.4, 3.3, "0")
  D.tri(hx - 4.0, hy + 1.6, hx + 4.0, hy + 1.6, hx + dir * 1.2, hy + 4.9, "0")

  local ex, ey = hx + dir * 0.6, hy - 0.3
  local lx, rx = ex - 2.9, ex + 2.9
  D.oval(lx, ey, 2.4, 2.0)
  D.oval(rx, ey, 2.4, 2.0)
  D.rect(ex - 0.5, hy - 3.2, ex + 0.5, hy + 2.2, "0")
  D.span(hy - 3.4, hx - 2.5, hx + 2.5)
  D.oval(hx + dir * 1.2, hy + 3.6, 1.3, 1.0)
  D.span(hy + 1.8, hx - 9.0, hx - 6.8); D.span(hy + 1.8, hx + 6.8, hx + 9.0)

  if face == 1 then -- happy ^ ^
    D.span(ey - 0.8, lx, lx, "0"); D.span(ey + 0.2, lx - 1, lx - 1, "0"); D.span(ey + 0.2, lx + 1, lx + 1, "0")
    D.span(ey - 0.8, rx, rx, "0"); D.span(ey + 0.2, rx - 1, rx - 1, "0"); D.span(ey + 0.2, rx + 1, rx + 1, "0")
  elseif face == 2 then -- shock O O
    D.oval(lx, ey, 1.2, 1.2, "0"); D.span(ey, lx, lx)
    D.oval(rx, ey, 1.2, 1.2, "0"); D.span(ey, rx, rx)
  elseif face == 3 then -- smug
    D.span(ey, lx - 1, lx + 1, "0"); D.span(ey, rx - 1, rx + 1, "0")
  elseif face == 4 then -- sleep
    D.span(ey + 0.2, lx - 1, lx + 1, "0"); D.span(ey + 0.2, rx - 1, rx + 1, "0")
    D.bits(hx + 8, hy - 8 - (fr // 4) % 4, 3, 3, 0x1D7)
  elseif face == 5 then -- dizzy
    D.span(ey - 1, lx - 1, lx - 1, "0"); D.span(ey, lx, lx, "0"); D.span(ey + 1, lx + 1, lx + 1, "0")
    D.span(ey - 1, rx + 1, rx + 1, "0"); D.span(ey, rx, rx, "0"); D.span(ey + 1, rx - 1, rx - 1, "0")
  elseif face == 6 then -- love
    D.bits(lx - 1, ey - 1, 3, 3, 0x17A, "0"); D.bits(rx - 1, ey - 1, 3, 3, 0x17A, "0")
  elseif face == 7 then -- blink
    D.span(ey, lx - 1, lx + 1, "0"); D.span(ey, rx - 1, rx + 1, "0")
  elseif face == 8 then -- sad droopy eyes inside mask
    D.line(lx - 1.1, ey + 0.5, lx + 1.0, ey - 0.5, 0, "0")
    D.line(rx - 1.0, ey - 0.5, rx + 1.1, ey + 0.5, 0, "0")
    D.span(hy + 2.7, hx + dir * 0.6 - 1.2, hx + dir * 0.6 + 1.2)
  else
    D.span(ey, lx - 0.5, lx + 0.5, "0"); D.span(ey - 1, lx, lx, "0")
    D.span(ey, rx - 0.5, rx + 0.5, "0"); D.span(ey - 1, rx, rx, "0")
  end
end

local function draw_lid(cx, y, tilt)
  D.line(cx - 8.5, y + tilt, cx + 8.5, y - tilt, 0.8)
  D.line(cx - 6.0, y - 1.4 + tilt * 0.7, cx + 6.0, y - 1.4 - tilt * 0.7, 0.5)
  D.rect(cx - 2.2, y - 4.0, cx + 2.2, y - 2.0)
  D.span(y - 2.8, cx - 1.0, cx + 1.0, "0")
end

local function draw_bin_body(bx, ground, shake)
  local bin_top = ground - 13
  D.rect(bx - 7.5 + shake, bin_top, bx + 7.5 + shake, ground - 1)
  D.rect(bx - 6.2 + shake, bin_top + 2, bx + 6.2 + shake, ground - 2, "0")
  for _, rx in ipairs({-4, -1, 2, 5}) do
    D.line(bx + rx - 0.5 + shake, bin_top + 2, bx + rx - 0.5 + shake, ground - 2, 0.2)
  end
  D.rect(bx - 8.2 + shake, bin_top - 0.8, bx + 8.2 + shake, bin_top + 1.0)
  return bin_top
end

local function draw_striped_tail(tx0, ty0, dir, wag)
  local tx1, ty1 = tx0 - dir * 8.5, ty0 - 2.2 - wag * 0.5
  D.line(tx0, ty0, tx1, ty1, 2.3)
  for i = 1, 3 do
    local u = i * 0.24
    local rx = tx0 + (tx1 - tx0) * u
    local ry = ty0 + (ty1 - ty0) * u
    D.line(rx, ry - 1.2, rx, ry + 1.2, 0, "0")
  end
end

local function draw_rig(opts)
  opts = opts or {}
  local cols = opts.cols or 100
  local ground = opts.ground or 37
  local fr, cx, lift = P.frame, P.x, P.lift
  local age = P.age or (fr % 48)
  local sqv = clamp(P.squash, 0.68, 1.26)
  local dir = P.facing >= 0 and 1 or -1
  local sad_droop = is_sad()
  local show_bin = not opts.no_props

  if not opts.no_floor then D.span(ground, 1, cols) end

  -- Fixed-position trash bin (never slides across the stage!)
  if show_bin and P.mood == "dive" then
    local bx = bin_x
    local bin_top = ground - 13
    if age < 10 then
      -- Phase 1: Leap gracefully in an arc toward the fixed bin!
      local u = age / 10
      local px = lerp(cx, bx, u)
      local py = ground - 6 - sin(u * pi) * 10
      draw_striped_tail(px - dir * 5, py + 1, dir, 3)
      D.oval(px, py, 6.0, 4.5)
      draw_raccoon_head(px + dir * 4, py - 3, dir, 1, fr, false)
      draw_bin_body(bx, ground, 0)
      draw_lid(bx + 6, ground - 2, -1.8)
    elseif age < 30 then
      -- Phase 2: Headfirst inside fixed bin, kicking hind paws & wagging striped tail!
      local shake = sin(fr * 1.6) * 1.2
      local kick = sin(fr * 1.2) * 2.4
      D.line(bx - 2.5 + shake, bin_top + 1, bx - 4.0 + shake, bin_top - 5.5 + kick, 1.0)
      D.line(bx + 2.5 + shake, bin_top + 1, bx + 4.0 + shake, bin_top - 5.5 - kick, 1.0)
      draw_striped_tail(bx + shake, bin_top - 1, -dir, sin(fr * 0.85) * 4.5)
      if fr % 4 < 2 then D.span(bin_top - 9, bx - 8, bx - 6); D.span(bin_top - 8, bx + 6, bx + 8) end
      draw_bin_body(bx, ground, shake)
    else
      -- Phase 3: Smoothly push up out of bin wearing the lid!
      local rise = mn(1.0, (age - 30) / 7)
      local hy = lerp(bin_top + 2.0, bin_top - 4.4, rise)
      draw_raccoon_head(bx, hy, dir, 1, fr, false)
      draw_lid(bx + dir * 0.6, hy - 4.6, dir * 1.5)
      draw_bin_body(bx, ground, 0)
    end
    return
  end

  if show_bin and bin_t > 0.2 then
    -- Smoothly tucked inside fixed trash bin at bin_x (never sliding!)
    local bx = bin_x
    local bin_top = ground - 13
    local depth_y = (P.mood == "peek") and (3.2 + sin(fr * 0.25) * 1.1) or (1.2 + sin(fr * 0.12) * 0.5)
    local hy = lerp(bin_top - 7.0, bin_top - 1.5 - depth_y, bin_t)
    draw_striped_tail(bx - dir * 7.5, ground - 4, dir, sin(fr * 0.18) * 1.8)
    draw_raccoon_head(bx, hy, dir, P.mood == "peek" and 0 or 4, fr, false)
    draw_bin_body(bx, ground, 0)
    D.oval(bx - 4.5, bin_top - 0.5, 1.4, 1.1)
    D.oval(bx + 4.5, bin_top - 0.5, 1.4, 1.1)
    draw_lid(bx + dir * 0.5, hy - 4.8, dir * 1.2)
    return
  end

  -- Background bin sits calmly at bin_x whenever Bandit is walking outside in prop scenes
  if show_bin then
    draw_bin_body(bin_x, ground, 0)
    draw_lid(bin_x, ground - 14.2, 0.2)
  end

  -- Prop-free curled tail sleep when opts.no_props (Matchday / Transit)
  if opts.no_props and (P.face == 4 or P.mood == "sleep" or P.mood == "snooze") then
    local bx, by = cx, ground - 4.6
    D.oval(bx, by, 8.2, 4.4)
    draw_striped_tail(bx - dir * 6.0, by + 1.5, -dir, sin(fr * 0.12) * 0.8)
    draw_raccoon_head(bx + dir * 3.8, by - 0.5, dir, 4, fr, false)
    return
  end

  if lift > 1.2 then
    D.span(ground - 1, cx - mx(2, rd(6 - lift * 0.3)), cx + mx(2, rd(6 - lift * 0.3)))
  end

  local foot_y = ground - 1 - lift
  local bh = (sad_droop and 5.8 or 6.8) * sqv
  local bw = (sad_droop and 6.8 or 6.2) / sq(sqv)
  local bx = cx + P.lean * 2.4
  local by = foot_y - (sad_droop and 4.6 or 5.6)

  if sad_droop then
    -- Sad huddle: holding tail forward softly, slumped posture
    draw_striped_tail(bx - dir * (bw - 1.5), by + 2.5, -dir, -2.5)
  else
    draw_striped_tail(bx - dir * (bw - 1), by + 2.0, dir, P.extra * 3.5 + sin(fr * 0.2) * 1.2)
  end

  local st = sad_droop and 0 or sin(P.stride) * (abs(P.vx) > 0.1 and 2.5 or 0.3)
  D.line(bx - 2.8, by + 3.0, cx - 3.2 + st, foot_y, 1.0)
  D.line(bx + 2.8, by + 3.0, cx + 3.2 - st, foot_y, 1.0)

  D.oval(bx, by, bw, bh)
  D.oval(bx + dir * 1.2, by + 0.8, bw * 0.52, bh * 0.56, "0")

  local function paw(side, val)
    local sx, sy = bx + side * (bw - 1.0), by - 1.5
    local ang = sad_droop and -1.1 or (-0.5 + val * 1.35)
    local px, py = sx + side * cos(ang) * 5.0, sy - sin(ang) * 5.0
    D.line(sx, sy, px, py, 0.85)
    D.oval(px, py, 1.4, 1.2)
    return px, py
  end
  local lpx, lpy = paw(-1, P.arm_l)
  local rpx, rpy = paw(1, P.arm_r)

  -- Signature quirks cleanly isolated by semantic mood (no cotton candy when sad!)
  local face_ov = sad_droop and 8 or P.face
  if P.mood == "wash" or P.mood == "rain" then
    local phase = mn(1.0, age / 34)
    local sx, sy = dir > 0 and rpx or lpx, dir > 0 and rpy or lpy
    D.line(sx, sy, sx + dir * 2.5, sy - 4.0, 0.35)
    if phase < 0.68 then
      local cr = mx(0.8, 3.2 * (1.0 - phase / 0.68))
      D.oval(sx + dir * 2.5, sy - 4.8, cr, cr * 0.85)
      D.oval(sx + dir * 2.5, sy - 4.8, mx(0, cr - 1.0), mx(0, cr * 0.85 - 1.0), "0")
      if fr % 4 < 2 then D.span(sy - 1, sx + dir * 4, sx + dir * 5) end
    else
      face_ov = 2
      D.bits(sx + dir * 2, sy - 10, 4, 5, 0xE1C04)
    end
  elseif (P.mood == "slink" or P.mood == "cheer") and not sad_droop then
    local sx, sy = dir > 0 and lpx or rpx, dir > 0 and lpy or rpy
    D.oval(sx - dir * 1.8, sy - 2.6, 3.0, 2.8)
    D.oval(sx - dir * 1.8, sy - 2.6, 1.8, 1.6, "0")
    D.span(sy - 2.6, sx - dir * 1.8, sx - dir * 1.8)
  end

  local hx = bx + dir * 1.4 + P.lean * 2.0
  local hy = by - bh * 0.78 - (sad_droop and 2.0 or 3.2) - P.head * 0.70
  draw_raccoon_head(hx, hy, dir, face_ov, fr, sad_droop)

  if P.mood == "helmet" then
    draw_lid(hx, hy - 5.2, dir * 1.5)
  elseif P.mood == "panic" or P.mood == "alert" or P.mood == "hurry" then
    if fr % 4 < 3 then
      local ax = hx + dir * 8
      D.line(ax, hy - 8, ax, hy - 4, 0.5)
      D.span(hy - 2, ax, ax)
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
  name = "Bandit",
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
      {text = "BANDIT", x = 8, y = 2},
      {text = cap(), x = 110, y = 2, width = H.width - 118, align = "right"},
    }
  end,
}
