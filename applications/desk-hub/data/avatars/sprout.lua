-- Name: Sprout
-- Hybrid skeletal/keyframe desk plant that leaps right OUT of its terracotta pot when you look away!
local M, H = math, hub
local sin, cos, abs, fl, mx, mn, sq = M.sin, M.cos, M.abs, M.floor, M.max, M.min, M.sqrt
local D, R = H.draw, H.rig
local P = {x = 50, vx = 0, lift = 0, squash = 1, lean = 0, head = 0, arm_l = 0, arm_r = 0, extra = 0, stride = 0, facing = 1, face = 0, frame = 0, age = 0, dur = 48, ai = false, mood = "idle"}
local pot_x = 30
local POT_CTX = {focus_x = 30}
local CAPS = {
  idle = "Freedom!!", calm = "Just a normal plant.", innocent = "Just a normal plant.",
  sleep = "Photosynthesizing...", snooze = "Photosynthesizing...",
  cheer = "Look! I bloomed!", bloom = "Look! I bloomed!", pollen = "Achoo!! Pollen!", wave = "Hey! Hydrate!",
  hurry = "Desk zoomies!!", zoomies = "Desk zoomies!!", drum = "Pot solo! *bonk*", alert = "Act natural!!", rain = "Free shower!",
}

R.reset(0)
if R.set_acts then R.set_acts({"innocent", "zoomies", "drum", "bloom", "pollen"}) end

local function rd(n) return fl(n + 0.5) end

local function step(e, ctx)
  if e ~= "tick" then return end
  -- When calm/sleeping/innocent (and no AI clip), hop back to our terracotta pot!
  local want_pot = (P.mood == "sleep" or P.mood == "snooze" or P.mood == "calm" or P.mood == "innocent") and not P.ai
  if want_pot then
    -- Keep pot clear of avoid_x if present (e.g. Transit bus!)
    local px = pot_x
    if ctx and ctx.avoid_x and abs(px - ctx.avoid_x) < 24 then
      px = (ctx.avoid_x < 46) and 70 or 26
    end
    pot_x = px
    POT_CTX.focus_x = pot_x
    POT_CTX.avoid_x = ctx and ctx.avoid_x or nil
    R.step(P, POT_CTX)
  else
    if ctx and ctx.avoid_x and abs(pot_x - ctx.avoid_x) < 22 then
      pot_x = (ctx.avoid_x < 46) and 72 or 24
    end
    R.step(P, ctx)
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

local function draw_sprout_head(bx, sy_base, dir, face, fr, bloom, lean, head, extra, arm_l, arm_r, on_pot)
  -- Swaying leafy stem + waving leaf-arms + blooming flower / twin leaves
  local stem_h = mx(4.5, (on_pot and 8.5 or 6.5) + head * 1.1)
  local sx = bx + lean * 3.8 + extra * 1.4
  local sy = sy_base - stem_h
  D.line(bx, sy_base, sx, sy, 0.85)

  local function leaf(side, val)
    local my = sy_base - stem_h * 0.45
    local mx0 = bx + (sx - bx) * 0.45
    local lx1 = mx0 + side * (5.2 + abs(val) * 1.6)
    local ly1 = my - 0.8 - val * 4.5
    D.line(mx0, my, lx1, ly1, 0.5)
    D.oval((mx0 + lx1) * 0.5 + side * 1.1, (my + ly1) * 0.5, 3.0, 1.6)
    D.span((my + ly1) * 0.5, mx0 + side * 1.1, lx1 - side * 1.1, "0")
  end
  leaf(-1, arm_l)
  leaf(1, arm_r)

  if bloom then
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
    if face == 4 then D.bits(cx + 7, cy - 11 - (fr // 4) % 4, 3, 3, 0x1D7) end
  elseif face == 6 then
    D.bits(lx - 1, ey - 1, 3, 3, 0x17A, ink); D.bits(rx - 1, ey - 1, 3, 3, 0x17A, ink)
  else
    D.rect(lx - 0.4, ey - 0.8, lx + 0.4, ey + 0.8, ink)
    D.rect(rx - 0.4, ey - 0.8, rx + 0.4, ey + 0.8, ink)
    D.span(ey + 1.8, ex - 1, ex + 1, ink)
  end
end

local function draw_rig(opts)
  opts = opts or {}
  local cols = opts.cols or 100
  local ground = opts.ground or 37
  local fr, cx, lift = P.frame, P.x, P.lift
  local sqv = mx(0.72, mn(1.26, P.squash))
  local dir = P.facing >= 0 and 1 or -1
  local want_pot = (P.mood == "sleep" or P.mood == "snooze" or P.mood == "calm" or P.mood == "innocent") and not P.ai
  local in_pot = want_pot and abs(cx - pot_x) < 5 and lift < 1.2
  local bloom = P.mood == "bloom" or P.mood == "pollen" or P.face == 1 or P.face == 6 or P.extra > 0.55

  if not opts.no_floor then D.span(ground, 1, cols) end

  -- Always draw the terracotta pot (sits empty on the desk whenever Sprout escapes!)
  local shake = (not in_pot and abs(cx - pot_x) < 12) and sin(fr * 1.4) * 1.0 or 0
  if in_pot then
    local pot_top = draw_pot(cx, ground, 0)
    draw_face(cx, pot_top + 4.8, dir, P.face, fr, false)
    draw_sprout_head(cx, pot_top, dir, P.face, fr, bloom, P.lean, P.head, P.extra, P.arm_l, P.arm_r, true)
    return
  end

  -- Empty terracotta pot left behind on the floor (bonks & vibrates during "drum" pot solo!)
  if not opts.no_props then
    local dsh = (P.mood == "drum" and fr % 4 < 2) and 1.2 or shake
    local pt = draw_pot(pot_x, ground, dsh)
    D.span(pt - 0.5, pot_x - 3, pot_x + 3, "0") -- hollow empty pot rim opening!
    if P.mood == "drum" and fr % 6 < 3 then
      D.line(pot_x - 5, pt - 3, pot_x - 8, pt - 6); D.line(pot_x + 5, pt - 3, pot_x + 8, pt - 6)
    end
  end
  -- 2-beat Pollen sneeze: deep wind-up before huge pollen burst!
  local age = P.age or (fr % 48)
  if P.mood == "pollen" and age >= 16 then
    for i = 0, 5 do
      local ang = i * 1.05 + fr * 0.15
      local pr = 4 + (age - 16) * 0.45
      D.span(ground - 16 + sin(ang) * pr * 0.6, cx + cos(ang) * pr, cx + cos(ang) * pr)
    end
  end

  -- Shadow when Sprout leaps through the air!
  if lift > 1.0 then
    D.span(ground - 1, cx - mx(2, rd(5 - lift * 0.25)), cx + mx(2, rd(5 - lift * 0.25)))
  end

  -- ESCAPED SPROUT: bouncy little radish/bulb seedling running free on tiny legs!
  local foot_y = ground - 1 - lift
  local bw = 5.4 / sq(sqv)
  local bh = 5.6 * sqv
  local bx = cx + P.lean * 2.2
  local by = foot_y - 3.6 - bh * 0.5

  -- Fast scurrying little root legs!
  local st = sin(P.stride * 1.3) * (abs(P.vx) > 0.1 and 3.0 or 0.5)
  D.line(bx - 1.8, by + bh * 0.45, bx - 2.4 + st, foot_y, 0.65)
  D.line(bx + 1.8, by + bh * 0.45, bx + 2.4 - st, foot_y, 0.65)
  D.span(foot_y, bx - 3.2 + st, bx - 1.4 + st); D.span(foot_y, bx + 1.4 - st, bx + 3.2 - st)

  -- Round cheeky white-outlined seedling bulb body + expressive face!
  D.oval(bx, by, bw, bh)
  D.oval(bx, by, bw - 1.2, bh - 1.2, "0")
  draw_face(bx, by, dir, P.face, fr, false)

  -- Leafy stem + waving leaf arms + blooming flower crown right atop the running bulb!
  draw_sprout_head(bx, by - bh * 0.85, dir, P.face, fr, bloom, P.lean, P.head, P.extra, P.arm_l, P.arm_r, false)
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
