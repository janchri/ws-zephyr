-- Name: Sprout
-- Optimistic potted desk plant with fixed pot anchor, smooth pot hop-in & wilted sad mood.
local M, H = math, hub
local sin, cos, abs, fl, mx, mn, sq = M.sin, M.cos, M.abs, M.floor, M.max, M.min, M.sqrt
local D, R = H.draw, H.rig
local P = {
  x = 50, vx = 0, lift = 0, vy = 0, squash = 1, lean = 0, head = 0,
  arm_l = 0, arm_r = 0, extra = 0, stride = 0, facing = 1, face = 0,
  frame = 0, age = 0, dur = 48, ai = false, mood = "idle", choreo = "none",
}
local pot_x, pot_t, no_props_ctx = 30, 0, false
local POT_CTX = {focus_x = 30}
local pollen, plants, pollen_burst = {}, {}, false
local CAPS = {
  idle = "Freedom!!", calm = "Just a normal plant.", innocent = "Just a normal plant.",
  sleep = "Photosynthesizing... zzz", snooze = "Photosynthesizing... zzz",
  cheer = "Look! I bloomed!", bloom = "Look! I bloomed!", pollen = "Achoo!! Pollen!",
  wave = "Hey! Hydrate!", hurry = "Desk zoomies!!", panic = "HURRY!! ROOT-RUN!!",
  zoomies = "Desk zoomies!!", drum = "Pot solo! *bonk*", alert = "Act natural!!",
  sneak = "Tip-toeing away...",
  rain = "Free shower!", sad = "Wilting a little... *sigh*",
  behind = "Leaves drooping... come on!", loss = "Need sunshine...",
  worried = "Fidgeting leaves...",
}

R.reset(0)
if R.set_acts then R.set_acts({
  idle = {"zoomies", "bloom", "sneak", "zoomies", "pollen", "drum", "innocent"},
  open = {"zoomies", "bloom", "sneak", "pollen", "drum", "innocent", "rain", "wave", "snooze"},
  cheer = {"bloom", "drum", "wave", "pollen"},
  sad = {"innocent", "wave"}, worried = {"innocent", "wave"},
  panic = {"zoomies", "pollen"}, hurry = {"zoomies", "pollen"},
  quiet = {"innocent", "snooze"}, night = {"innocent", "snooze"},
  rain = {"rain", "bloom"},
}) end

local function rd(n) return fl(n + 0.5) end
local function clamp(v, a, b) return v < a and a or v > b and b or v end
local function is_sad()
  return P.face == 8 or P.mood == "sad" or P.mood == "behind" or P.mood == "loss" or P.mood == "sulk"
end

local function step(e, ctx)
  if e ~= "tick" then return end
  no_props_ctx = ctx and ctx.no_props or false
  if ctx and ctx.avoid_x and abs(pot_x - ctx.avoid_x) < 24 then
    pot_x = (ctx.avoid_x < 46) and 72 or 26
  end
  local want_pot = (P.mood == "sleep" or P.mood == "snooze" or P.mood == "calm" or P.mood == "innocent")
  local want_drum = (not no_props_ctx) and P.mood == "drum"
  if (want_pot and not no_props_ctx and not P.ai) or (want_drum and not P.ai) then
    POT_CTX.focus_x = want_drum and clamp(pot_x + 12, 20, 76) or pot_x
    POT_CTX.avoid_x = ctx and ctx.avoid_x or nil
    POT_CTX.look_x = ctx and ctx.look_x or nil
    POT_CTX.ambient = ctx and ctx.ambient or nil
    R.step(P, POT_CTX)
  else
    R.step(P, ctx)
  end
  local target_in = want_pot and (no_props_ctx or abs(P.x - pot_x) < 5.0) and P.lift < 1.5
  pot_t = clamp(pot_t + ((target_in and 1 or 0) - pot_t) * 0.25, 0, 1)

  -- Sneeze out drifting pollen motes that land and sprout mini-plants on the ground.
  local age = P.age or 0
  if P.mood ~= "pollen" or age < 16 then
    pollen_burst = false
  elseif not pollen_burst then
    pollen_burst = true
    local dir = P.facing >= 0 and 1 or -1
    local sx, sh = P.x + dir * 2, 16 + P.lift
    for i, sp in ipairs({{-1.3, 1.4}, {-0.6, 2.0}, {0.3, 2.3}, {1.0, 1.9}, {1.6, 1.4}}) do
      if #pollen < 8 then
        pollen[#pollen + 1] = {
          x = sx, h = sh, vx = sp[1] * dir, vh = sp[2],
          ph = P.frame * 0.3 + i * 1.4, flower = (i % 2 == 1),
        }
      end
    end
  end

  local avoid_x = ctx and ctx.avoid_x
  for i = #pollen, 1, -1 do
    local m = pollen[i]
    m.x = clamp(m.x + m.vx + sin(P.frame * 0.35 + m.ph) * 0.28, 7, 93)
    m.vx = m.vx * 0.94
    m.vh = mx(-0.62, m.vh - 0.14)
    m.h = m.h + m.vh
    if m.h <= 0 then
      table.remove(pollen, i)
      local clear = (no_props_ctx or abs(m.x - pot_x) >= 8) and (not avoid_x or abs(m.x - avoid_x) >= 10)
      if clear then
        for _, pl in ipairs(plants) do
          if abs(pl.x - m.x) < 5 then clear = false; break end
        end
      end
      if clear then
        if #plants >= 6 then table.remove(plants, 1) end
        plants[#plants + 1] = {
          x = m.x, age = 0, max_h = 4 + (P.frame + i) % 3,
          flower = m.flower, ph = m.ph,
        }
      end
    end
  end

  for i = #plants, 1, -1 do
    local pl = plants[i]
    pl.age = pl.age + 1
    if pl.age > 240 then table.remove(plants, i) end
  end
end

local function draw_pot(px, ground, shake)
  local pot_h, pot_w = 8.4, 6.2
  local x = px + shake
  local pot_top = ground - 1 - pot_h
  for y = rd(pot_top + 2), rd(ground - 1) do
    local u = (y - pot_top) / pot_h
    local hw = pot_w * (1.0 - u * 0.26)
    D.span(y, x - hw, x + hw)
    if y > pot_top + 2 and y < ground - 1 then
      D.span(y, x - hw + 1.2, x + hw - 1.2, "0")
    end
  end
  D.rect(x - pot_w - 1.0, pot_top, x + pot_w + 1.0, pot_top + 2.2)
  return pot_top
end

local function draw_sprout_head(bx, sy_base, dir, face, fr, bloom, lean, head, extra, arm_l, arm_r, on_pot, sad_droop, no_sky)
  local stem_h = sad_droop and 4.5 or mx(4.5, (on_pot and 8.5 or 6.5) + head * 1.1)
  local sx = bx + lean * 3.8 + extra * 1.2
  local sy = mx(no_sky and 11.5 or 3.5, sy_base - stem_h)
  stem_h = mx(2.0, sy_base - sy)
  D.line(bx, sy_base, sx, sy, 0.85)

  local function leaf(side, val)
    local my = sy_base - stem_h * 0.45
    local mx0 = bx + (sx - bx) * 0.45
    local lx1 = mx0 + side * (5.2 + abs(val) * 1.5)
    local ly1 = my + (sad_droop and 3.0 or (-0.8 - val * 4.5))
    D.line(mx0, my, lx1, ly1, 0.5)
    D.oval((mx0 + lx1) * 0.5 + side * 1.1, (my + ly1) * 0.5, 3.0, 1.6)
    D.span((my + ly1) * 0.5, mx0 + side * 1.1, lx1 - side * 1.1, "0")
  end
  leaf(-1, arm_l)
  leaf(1, arm_r)

  if sad_droop then
    -- Wilted drooping twin leaves
    D.oval(sx - 3.2, sy + 1.6, 2.8, 1.5)
    D.oval(sx + 3.2, sy + 1.6, 2.8, 1.5)
    D.span(sy + 1.6, sx - 4.0, sx - 1.8, "0")
    D.span(sy + 1.6, sx + 1.8, sx + 4.0, "0")
  elseif bloom then
    for i = 0, 4 do
      local a = i * 1.2566 + fr * 0.08
      D.oval(sx + cos(a) * 3.0, sy + sin(a) * 2.7, 1.7, 1.7)
    end
    D.oval(sx, sy, 1.8, 1.8, "0")
    D.oval(sx, sy, 0.8, 0.8)
    if fr % 4 < 2 then
      D.span(sy - 5, sx - 5, sx - 5); D.span(sy - 6, sx + 4, sx + 4); D.span(sy - 3, sx + 6, sx + 6)
    end
  else
    D.oval(sx - 3.0, sy - 1.0, 3.0, 1.7)
    D.oval(sx + 3.0, sy - 1.0, 3.0, 1.7)
    D.span(sy - 1.0, sx - 4.0, sx - 1.5, "0")
    D.span(sy - 1.0, sx + 1.5, sx + 4.0, "0")
  end
end

local function draw_face(cx, cy, dir, face, fr, invert)
  local ink = invert and "0" or "1"
  local ex, ey = cx + dir * 0.8, cy
  local lx, rx = ex - 2.0, ex + 2.0
  if face == 1 then
    D.span(ey - 0.8, lx, lx, ink); D.span(ey + 0.2, lx - 0.8, lx - 0.8, ink); D.span(ey + 0.2, lx + 0.8, lx + 0.8, ink)
    D.span(ey - 0.8, rx, rx, ink); D.span(ey + 0.2, rx - 0.8, rx - 0.8, ink); D.span(ey + 0.2, rx + 0.8, rx + 0.8, ink)
    D.span(ey + 2.0, ex - 1.4, ex + 1.4, ink)
  elseif face == 2 then
    D.oval(lx, ey, 1.0, 1.0, ink); D.oval(rx, ey, 1.0, 1.0, ink); D.oval(ex, ey + 2.0, 0.9, 0.9, ink)
  elseif face == 4 or face == 7 then
    D.span(ey, lx - 1, lx + 1, ink); D.span(ey, rx - 1, rx + 1, ink)
    if face == 4 then D.bits(cx + 7, mx(2, cy - 11 - (fr // 4) % 4), 3, 3, 0x1D7) end
  elseif face == 6 then
    D.bits(lx - 1, ey - 1, 3, 3, 0x17A, ink); D.bits(rx - 1, ey - 1, 3, 3, 0x17A, ink)
  elseif face == 8 then
    D.line(lx - 0.9, ey + 0.4, lx + 0.8, ey - 0.4, 0, ink)
    D.line(rx - 0.8, ey - 0.4, rx + 0.9, ey + 0.4, 0, ink)
    D.span(ey + 2.2, ex - 1.0, ex + 1.0, ink)
  else
    D.rect(lx - 0.4, ey - 0.8, lx + 0.4, ey + 0.8, ink)
    D.rect(rx - 0.4, ey - 0.8, rx + 0.4, ey + 0.8, ink)
    D.span(ey + 1.8, ex - 1, ex + 1, ink)
  end
end

local function draw_garden(ground, fr)
  for _, m in ipairs(pollen) do
    local y = ground - 1 - m.h
    D.span(y, m.x, m.x)
    if m.vh > 0.3 and fr % 2 == 0 then D.span(y - 1, m.x + 1, m.x + 1) end
  end
  for _, pl in ipairs(plants) do
    local g = pl.age < 16 and (pl.age / 16) or pl.age > 224 and ((240 - pl.age) / 16) or 1
    local h = rd(pl.max_h * clamp(g, 0, 1))
    local x = pl.x
    if h <= 0 then
      D.span(ground - 1, x, x)
    else
      local sw = h >= 3 and rd(sin(fr * 0.14 + pl.ph) * 0.7) or 0
      local tx, ty = x + sw, ground - 1 - h
      D.line(x, ground - 1, tx, ty, 0)
      if h >= 2 then
        D.span(ty + 1, tx - 2, tx - 1)
        D.span(ty + 1, tx + 1, tx + 2)
      end
      if pl.flower and h >= 4 then
        D.span(ty - 1, tx - 1, tx + 1)
        D.span(ty - 2, tx, tx)
        D.span(ty, tx, tx)
        D.span(ty - 1, tx, tx, "0")
      elseif h >= 3 then
        D.span(ty, tx - 2, tx - 1)
        D.span(ty, tx + 1, tx + 2)
      end
    end
  end
end

local function draw_rig(opts)
  opts = opts or {}
  local cols = opts.cols or 100
  local ground = opts.ground or 37
  local fr, cx, lift = P.frame, P.x, P.lift
  local sqv = clamp(P.squash, 0.72, 1.26)
  local dir = P.facing >= 0 and 1 or -1
  local sad_droop = is_sad()
  local show_pot = not opts.no_props
  local in_pot = pot_t > 0.55
  local bloom = (not sad_droop) and (P.mood == "bloom" or P.mood == "pollen" or P.face == 1 or P.face == 6)

  if not opts.no_floor then D.span(ground, 1, cols) end
  draw_garden(ground, fr)

  -- Pot stays anchored at pot_x when visible; on prop-free cards Sprout tucks into a cozy pot at cx.
  local shake = (show_pot and not in_pot and abs(cx - pot_x) < 12) and sin(fr * 1.4) * 1.0 or 0
  if in_pot then
    local px = show_pot and pot_x or cx
    local pot_top = draw_pot(px, ground, 0)
    draw_face(px, pot_top + 4.8, dir, sad_droop and 8 or P.face, fr, false)
    draw_sprout_head(px, pot_top, dir, P.face, fr, bloom, P.lean, P.head, P.extra, P.arm_l, P.arm_r, true, sad_droop, opts.no_sky)
    return
  end

  if show_pot then
    local dsh = (P.mood == "drum" and fr % 4 < 2) and 1.2 or shake
    local pt = draw_pot(pot_x, ground, dsh)
    D.span(pt - 0.5, pot_x - 3, pot_x + 3, "0")
    if P.mood == "drum" and fr % 6 < 3 then
      D.line(pot_x - 5, pt - 3, pot_x - 8, pt - 6); D.line(pot_x + 5, pt - 3, pot_x + 8, pt - 6)
    end
  end

  if lift > 1.0 then
    D.span(ground - 1, cx - mx(2, rd(5 - lift * 0.25)), cx + mx(2, rd(5 - lift * 0.25)))
  end

  local bob = (not sad_droop and lift < 0.5 and abs(P.vx) <= 0.1) and abs(sin(fr * 0.24)) * 1.1 or 0
  local sway = sad_droop and 0 or sin(fr * 0.24) * 0.22
  local foot_y = ground - 1 - lift
  local bw = 5.4 / sq(sqv)
  local bh = 5.6 * sqv
  local bx = cx + P.lean * 2.2
  local by = foot_y - 3.6 - bh * 0.5 - bob

  local st = sad_droop and 0 or sin(P.stride * 1.3) * (abs(P.vx) > 0.1 and 3.0 or 0.5)
  D.line(bx - 1.8, by + bh * 0.45, bx - 2.4 + st, foot_y, 0.65)
  D.line(bx + 1.8, by + bh * 0.45, bx + 2.4 - st, foot_y, 0.65)
  D.span(foot_y, bx - 3.2 + st, bx - 1.4 + st); D.span(foot_y, bx + 1.4 - st, bx + 3.2 - st)

  D.oval(bx, by, bw, bh)
  D.oval(bx, by, bw - 1.2, bh - 1.2, "0")
  draw_face(bx, by, dir, sad_droop and 8 or P.face, fr, false)
  draw_sprout_head(bx, by - bh * 0.85, dir, P.face, fr, bloom, P.lean + sway * 0.5, P.head, P.extra, P.arm_l + sway, P.arm_r - sway, false, sad_droop, opts.no_sky)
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
  name = "Sprout",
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
      {text = "SPROUT", x = 8, y = 2},
      {text = cap(), x = 110, y = 2, width = H.width - 118, align = "right"},
    }
  end,
}
