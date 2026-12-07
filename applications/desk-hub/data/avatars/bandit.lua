-- Name: Bandit
-- Hybrid skeletal/keyframe desk raccoon driven by firmware hub.rig + hub.draw.
local M, H = math, hub
local sin, cos, abs, fl, mx, mn, sq = M.sin, M.cos, M.abs, M.floor, M.max, M.min, M.sqrt
local D, R = H.draw, H.rig
local P = {x = 50, vx = 0, lift = 0, squash = 1, lean = 0, head = 0, arm_l = 0, arm_r = 0, extra = 0, stride = 0, facing = 1, face = 0, frame = 0, age = 0, dur = 48, ai = false, mood = "idle"}
local CAPS = {
  idle = "Totally innocent...", calm = "Peeking from bin...", sleep = "Hiding in bin... zzz", snooze = "Hiding in bin... zzz",
  cheer = "Shiny loot found!", helmet = "Behold! Sir Trash!", hurry = "Scatter!! Run!!",
  alert = "Caught red-pawed!!", caught = "I was just tidying!", rain = "Washing my snacks", wash = "Wait... where'd it go?!",
  slink = "Nothing suspicious...", peek = "Got any snacks?", dive = "*CLATTER* *CLANG*",
}

R.reset(0)
if R.set_acts then R.set_acts({"slink", "dive", "helmet", "wash", "peek"}) end

local function rd(n) return fl(n + 0.5) end

local function step(e, ctx)
  if e ~= "tick" then return end
  R.step(P, ctx)
end

local function draw_raccoon_head(hx, hy, dir, face, fr)
  -- Pointy triangular raccoon ears (distinct from round bear ears!)
  D.tri(hx - 6.8, hy - 1.4, hx - 5.6, hy - 8.2, hx - 1.6, hy - 3.6)
  D.tri(hx + 6.8, hy - 1.4, hx + 5.6, hy - 8.2, hx + 1.6, hy - 3.6)
  D.tri(hx - 5.6, hy - 2.6, hx - 5.1, hy - 6.4, hx - 2.8, hy - 3.8, "0")
  D.tri(hx + 5.6, hy - 2.6, hx + 5.1, hy - 6.4, hx + 2.8, hy - 3.8, "0")

  -- Wide triangular/diamond raccoon head with crisp white face & pointed snout
  D.oval(hx, hy, 7.6, 4.3)
  D.tri(hx - 5.2, hy + 1.5, hx + 5.2, hy + 1.5, hx + dir * 1.2, hy + 6.0)
  D.oval(hx, hy + 0.2, 6.4, 3.3, "0")
  D.tri(hx - 4.0, hy + 1.6, hx + 4.0, hy + 1.6, hx + dir * 1.2, hy + 4.9, "0")

  -- Iconic split raccoon bandit mask (two angled dark eye patches + crisp white nose bridge!)
  local ex, ey = hx + dir * 0.6, hy - 0.3
  local lx, rx = ex - 2.9, ex + 2.9
  D.oval(lx, ey, 2.4, 2.0)
  D.oval(rx, ey, 2.4, 2.0)
  D.rect(ex - 0.5, hy - 3.2, ex + 0.5, hy + 2.2, "0") -- crisp white forehead & snout bridge
  D.span(hy - 3.4, hx - 2.5, hx + 2.5) -- dark forehead tuft
  -- Pointed black button nose + cheek whiskers
  D.oval(hx + dir * 1.2, hy + 3.6, 1.3, 1.0)
  D.span(hy + 1.8, hx - 9.0, hx - 6.8); D.span(hy + 1.8, hx + 6.8, hx + 9.0)

  -- Expressive bright eyes gleaming inside the dark bandit mask patches
  if face == 1 then -- happy ^ ^
    D.span(ey - 0.8, lx, lx, "0"); D.span(ey + 0.2, lx - 1, lx - 1, "0"); D.span(ey + 0.2, lx + 1, lx + 1, "0")
    D.span(ey - 0.8, rx, rx, "0"); D.span(ey + 0.2, rx - 1, rx - 1, "0"); D.span(ey + 0.2, rx + 1, rx + 1, "0")
  elseif face == 2 then -- shock O O
    D.oval(lx, ey, 1.2, 1.2, "0"); D.span(ey, lx, lx)
    D.oval(rx, ey, 1.2, 1.2, "0"); D.span(ey, rx, rx)
  elseif face == 3 then -- sly/smug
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
  else -- sleek bright eyes inside dark bandit mask
    D.span(ey, lx - 0.5, lx + 0.5, "0"); D.span(ey - 1, lx, lx, "0")
    D.span(ey, rx - 0.5, rx + 0.5, "0"); D.span(ey - 1, rx, rx, "0")
  end
end

local function draw_lid(cx, y, tilt)
  -- Classic metal trash-can lid with arched top handle
  D.line(cx - 8.5, y + tilt, cx + 8.5, y - tilt, 0.8)
  D.line(cx - 6.0, y - 1.4 + tilt * 0.7, cx + 6.0, y - 1.4 - tilt * 0.7, 0.5)
  D.rect(cx - 2.2, y - 4.0, cx + 2.2, y - 2.0)
  D.span(y - 2.8, cx - 1.0, cx + 1.0, "0")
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
  local sqv = mx(0.68, mn(1.26, P.squash))
  local dir = P.facing >= 0 and 1 or -1

  if not opts.no_floor then D.span(ground, 1, cols) end

  local age = P.age or (fr % 48)
  -- 3-beat Dumpster Dive gag: kicks hind legs + striped tail out of shaking bin, then pops up with lid!
  if P.mood == "dive" and not P.ai then
    local bx = cx
    local bin_top = ground - 13
    local shake = (age < 30) and sin(fr * 1.8) * 1.4 or 0
    if age < 30 then
      -- Headfirst inside the bin: kicking hind paws + wildly wagging striped tail sticking out top!
      local kick = sin(fr * 1.3) * 2.5
      D.line(bx - 2.5 + shake, bin_top + 1, bx - 4.0 + shake, bin_top - 5.5 + kick, 1.0)
      D.line(bx + 2.5 + shake, bin_top + 1, bx + 4.0 + shake, bin_top - 5.5 - kick, 1.0)
      draw_striped_tail(bx + shake, bin_top - 1, -dir, sin(fr * 0.9) * 5.0)
      if fr % 4 < 2 then D.span(bin_top - 9, bx - 8, bx - 6); D.span(bin_top - 8, bx + 6, bx + 8) end
    else
      -- Pops up triumphantly wearing the tilted trash-can lid!
      local hy = bin_top - 4.2
      draw_raccoon_head(bx, hy, dir, 1, fr)
      draw_lid(bx + dir * 0.6, hy - 4.6, dir * 1.6)
    end
    D.rect(bx - 7.5 + shake, bin_top, bx + 7.5 + shake, ground - 1)
    D.rect(bx - 6.2 + shake, bin_top + 2, bx + 6.2 + shake, ground - 2, "0")
    for _, rx in ipairs({-4, -1, 2, 5}) do
      D.line(bx + rx - 0.5 + shake, bin_top + 2, bx + rx - 0.5 + shake, ground - 2, 0.2)
    end
    D.rect(bx - 8.2 + shake, bin_top - 0.8, bx + 8.2 + shake, bin_top + 1.0)
    return
  end

  local in_bin = (P.face == 4 or P.mood == "sleep" or P.mood == "snooze" or P.mood == "peek") and not P.ai
  if in_bin then
    -- Bandit tucked inside a corrugated metal trash bin, peeking out under the lid!
    local bx = cx
    local bin_top = ground - 13
    local peek = (P.mood == "peek") and (3.2 + sin(fr * 0.25) * 1.2) or (1.2 + sin(fr * 0.12) * 0.5)
    -- Striped tail sticking out the side of the bin!
    draw_striped_tail(bx - dir * 7.5, ground - 4, dir, sin(fr * 0.18) * 2.0)
    -- Raccoon head peeking above the bin rim
    local hy = bin_top - 1.5 - peek
    draw_raccoon_head(bx, hy, dir, P.mood == "peek" and 0 or 4, fr)
    -- Corrugated metal trash bin body (tapered slightly, vertical ribs, crisp rim)
    D.rect(bx - 7.5, bin_top, bx + 7.5, ground - 1)
    D.rect(bx - 6.2, bin_top + 2, bx + 6.2, ground - 2, "0")
    for _, rx in ipairs({-4, -1, 2, 5}) do
      D.line(bx + rx - 0.5, bin_top + 2, bx + rx - 0.5, ground - 2, 0.2)
    end
    D.rect(bx - 8.2, bin_top - 0.8, bx + 8.2, bin_top + 1.0) -- bin rim
    -- Tiny paws gripping the bin rim
    D.oval(bx - 4.5, bin_top - 0.5, 1.4, 1.1)
    D.oval(bx + 4.5, bin_top - 0.5, 1.4, 1.1)
    -- Metal trash-can lid perched atop Bandit's head (slightly tilted)
    draw_lid(bx + dir * 0.5, hy - 4.8, dir * 1.2)
    return
  end

  if lift > 1.2 then
    D.span(ground - 1, cx - mx(2, rd(6 - lift * 0.3)), cx + mx(2, rd(6 - lift * 0.3)))
  end

  local foot_y = ground - 1 - lift
  local bh = 6.8 * sqv
  local bw = 6.2 / sq(sqv)
  local bx = cx + P.lean * 2.4
  local by = foot_y - 5.6

  -- Iconic striped bushy raccoon tail
  draw_striped_tail(bx - dir * (bw - 1), by + 2.0, dir, P.extra * 3.5 + sin(fr * 0.2) * 1.2)

  -- Legs
  local st = sin(P.stride) * (abs(P.vx) > 0.1 and 2.5 or 0.3)
  D.line(bx - 2.8, by + 3.5, cx - 3.2 + st, foot_y, 1.0)
  D.line(bx + 2.8, by + 3.5, cx + 3.2 - st, foot_y, 1.0)

  -- Plump torso + light belly patch
  D.oval(bx, by, bw, bh)
  D.oval(bx + dir * 1.2, by + 0.8, bw * 0.52, bh * 0.56, "0")

  -- Grabby bandit paws driven by arm_l / arm_r
  local function paw(side, val)
    local sx, sy = bx + side * (bw - 1.0), by - 1.5
    local ang = -0.5 + val * 1.35
    local px, py = sx + side * cos(ang) * 5.2, sy - sin(ang) * 5.2
    D.line(sx, sy, px, py, 0.85)
    D.oval(px, py, 1.4, 1.2)
    return px, py
  end
  local lpx, lpy = paw(-1, P.arm_l)
  local rpx, rpy = paw(1, P.arm_r)

  -- Signature quirks: 3-beat cotton-candy wash tragedy (shrinks -> vanishes -> shocked ?) OR shiny loot sack!
  local face_ov = P.face
  if P.mood == "wash" or P.mood == "rain" then
    local phase = mn(1.0, age / 34)
    local sx, sy = dir > 0 and rpx or lpx, dir > 0 and rpy or lpy
    D.line(sx, sy, sx + dir * 2.5, sy - 4.0, 0.35) -- candy stick
    if phase < 0.68 then
      local cr = mx(0.8, 3.2 * (1.0 - phase / 0.68))
      D.oval(sx + dir * 2.5, sy - 4.8, cr, cr * 0.85)
      D.oval(sx + dir * 2.5, sy - 4.8, mx(0, cr - 1.0), mx(0, cr * 0.85 - 1.0), "0")
      if fr % 4 < 2 then D.span(sy - 1, sx + dir * 4, sx + dir * 5) end -- water splash
    else
      face_ov = 2 -- shocked face staring at empty stick!
      D.bits(sx + dir * 2, sy - 10, 4, 5, 0xE1C04) -- tiny '?'
    end
  elseif P.mood == "slink" or P.mood == "hurry" or P.mood == "cheer" then
    local sx, sy = dir > 0 and lpx or rpx, dir > 0 and lpy or rpy
    D.oval(sx - dir * 1.8, sy - 2.6, 3.0, 2.8)
    D.oval(sx - dir * 1.8, sy - 2.6, 1.8, 1.6, "0")
    D.span(sy - 2.6, sx - dir * 1.8, sx - dir * 1.8) -- shiny loot glint inside sack
  end

  -- Pointy-eared masked raccoon head
  local hx = bx + dir * 1.4 + P.lean * 2.0
  local hy = by - bh * 0.78 - 3.2 - P.head * 0.75
  draw_raccoon_head(hx, hy, dir, face_ov, fr)

  -- Trash-can lid helmet during signature "helmet" act!
  if P.mood == "helmet" then
    draw_lid(hx, hy - 5.2, dir * 1.5)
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
