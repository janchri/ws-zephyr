-- Living Home dashboard: hosts any apps/cards from /data/apps/ plus the active companion.
-- Usage: return hub.module.load("dashboard").app({cards = "desk,transit,game_of_life"})
-- Cards ({draw, state}) share the companion and header; standalone apps ({render}) run full-screen.
-- With a single card, Left/Right switches the companion instead of the page.
local dashboard = {}

function dashboard.app(opts)
  opts = opts or {}
  local M, H = math, hub
  local sin, fl, mx, mn = M.sin, M.floor, M.max, M.min
  local fmt = string.format
  local D, RG = H.draw, H.rig
  local AI = H.module and H.module.load("ai") or {}
  local CFG = (H.config and H.config()) or {}
  local DEV = (H.device and H.device()) or {}

  local function check_online()
    local d = (H.device and H.device()) or DEV
    return d.wifi_enabled ~= false and not d.ap_mode
  end
  local ONLINE = check_online()
  local HTTP_WAIT = DEV.preview and 1 or 8
  local SETUP_HINT = DEV.setup_hint or "Check Wi-Fi"
  local raw_rot = tonumber(CFG.auto_rotate)
  if raw_rot == nil then raw_rot = 30 end
  local ROTATE_SEC = raw_rot <= 0 and 0 or mx(30, raw_rot)
  local ROTATE_TICKS = ROTATE_SEC * 10
  local AI_WINDOW_SEC = (not solo and ROTATE_SEC > 0 and ROTATE_SEC < 60) and ROTATE_SEC or 60
  local AI_INTERVAL = AI_WINDOW_SEC * 10
  local AI_BEATS = mn(10, mx(4, fl(AI_WINDOW_SEC / 6 + 0.5)))
  local ROWS = mn(52, (H.height - 114) // 4)
  local GROUND = ROWS - 2
  local solo = opts.solo == true

  -- Legacy config aliases (old hub.cfg names -> current file IDs in /data/apps/).
  local ALIASES = {
    clock = "desk", weather = "desk", match = "bundesliga", matchday = "bundesliga",
    conway = "game_of_life", tamagotchi = "pocket_pet",
  }
  local CUE_MAP = {idle = "open", calm = "quiet", chase = "night", sleep = "night"}
  local ACT_OWN_POSE = {hang = true, sleep = true, snooze = true, innocent = true, charge = true, peek = true}

  local pet_names = H.avatar.list and H.avatar.list() or {}
  local pet_idx = 1
  for i, n in ipairs(pet_names) do
    if n == (H.avatar.current and H.avatar.current()) then pet_idx = i end
  end
  if solo and #pet_names == 0 then
    return {
      interval = 1000,
      render = function()
        return {
          {text = "NO COMPANIONS FOUND", x = 16, y = 40, scale = 3},
          {text = "Provision /data/avatars/\nwith companion Lua files.", x = 16, y = 100, scale = 2},
          {text = "Hold Left+Right to return", x = 16, y = 220, scale = 1},
        }
      end,
    }
  end

  local cards = {}
  local function add_entry(name)
    local mod = H.module.load(name, true)
    if type(mod) == "table" and (type(mod.draw) == "function" or type(mod.render) == "function") then
      mod._name = name
      cards[#cards + 1] = mod
    end
  end
  if opts.card then
    cards = {opts.card}
  elseif not solo then
    local seen = {}
    for tok in (opts.cards or CFG.cards or ""):gmatch("[^,%s]+") do
      local name = ALIASES[tok] or tok
      if not seen[name] then
        seen[name] = true
        add_entry(name)
      end
    end
    if #cards == 0 and H.module.list then
      for _, name in ipairs(H.module.list()) do
        if name ~= "standby" then
          add_entry(name)
          if #cards > 0 then break end
        end
      end
    end
  end

  local pet = H.avatar.load() or {}
  local calm = solo and H.avatar.calm and H.avatar.calm() or false
  local page_idx = 1
  local ticks, page_ticks, hold_ticks, pet_timer = 0, 0, 0, 0
  local ai_cool, ai_guard, ai_beats, ai_idx, ai_t, ai_beat_dur, last_tag = 15, 0, nil, 0, 0, 50, ""
  local http_req, http_card, retry_url, retry_card = nil, nil, nil, nil
  local widgets = {}

  local function rd(n) return fl(n + 0.5) end
  local function add_text(text, x, y, scale, width, align)
    widgets[#widgets + 1] = {text = text, x = x, y = y, scale = scale, width = width, align = align}
  end
  local function add_rect(x, y, w, h, inverse)
    widgets[#widgets + 1] = {type = "rect", x = x, y = y, width = w, height = h, inverse = inverse}
  end
  local function add_frame(x, y, w, h, b)
    add_rect(x, y, w, h)
    add_rect(x + b, y + b, w - b * 2, h - b * 2, 1)
  end

  local shared_ctx = {
    ticks = 0,
    online = ONLINE,
    setup_hint = SETUP_HINT,
    ground = GROUND,
    rows = ROWS,
    active = true,
    nocturnal = false,
    pet_x = function() return (pet.anchor and pet.anchor().x) or 50 end,
    ai_event = function(kind) if AI.event then AI.event(kind) end end,
    trigger_pet = function() pet_timer = 18; if AI.event then AI.event("pet") end end,
    hold = function(t) hold_ticks = t end,
    cancel_http = function() http_card, retry_url, retry_card = nil, nil, nil end,
    sync = nil, -- bound below
    add_text = add_text,
    add_rect = add_rect,
    add_frame = add_frame,
  }

  local function get_ctx(card_idx)
    shared_ctx.ticks = ticks
    shared_ctx.online = ONLINE
    shared_ctx.active = (card_idx == page_idx)
    shared_ctx.nocturnal = pet.nocturnal == true
    return shared_ctx
  end

  local function card_urgent(card)
    return pet_timer > 0 or (card.urgent and card.urgent()) or false
  end

  local function eval_state(want_ai)
    local card = cards[page_idx]
    if not (card and card.state) then
      return card and (card._name or "app") or "empty", "idle", nil, nil, nil, nil, 92, true
    end
    local st = card.state(want_ai, get_ctx(page_idx))
    local tag = st.tag or card.id
    local mood = st.mood or "idle"
    local cap = st.caption
    if pet_timer > 0 then
      mood, cap = "cheer", "<3 Happy"
    elseif not ONLINE and card.needs_net then
      mood, cap = "idle", SETUP_HINT
    end
    local detail = nil
    if want_ai then
      local cur_name = card._name or card.app_name or card.id
      local prop_s = st.prop and ("prop=" .. st.prop .. ";") or ""
      detail = fmt("app=%s;tag=%s;cue=%s;%s%s", cur_name, tag, CUE_MAP[mood] or mood, prop_s, st.ext or "")
    end
    return tag, mood, cap, detail, st.focus_x, st.avoid_x, st.look_x or 92, st.ambient == true
  end

  local function play_beat(bt)
    local mood, cap, choreo, focus_x = bt.act or bt.mood, bt.caption, bt.choreo, bt.focus_x
    if pet.set_mood then pet.set_mood(mood, cap) end
    if bt.kf and #bt.kf >= 2 and RG and RG.play_clip then
      RG.play_clip(bt)
    elseif choreo and not ACT_OWN_POSE[mood] and RG and RG.play_choreo then
      RG.play_choreo(choreo, focus_x or 50, cap)
    end
  end

  local function sync_mood()
    if not pet.set_mood then return end
    if solo then
      pet.set_mood(calm and "calm" or "lively")
      return
    end
    if not ai_beats or pet_timer > 0 then
      local _, mood, cap = eval_state(false)
      pet.set_mood(mood, cap)
    end
  end

  local function reset_ai(reask)
    ai_beats, ai_idx, ai_t = nil, 0, 0
    if reask then ai_cool = mx(ai_guard, 8) end
    sync_mood()
  end

  shared_ctx.sync = sync_mood

  local function make_live_ctx(card_idx)
    return get_ctx(card_idx)
  end

  local function switch_page(delta, manual)
    for _ = 1, #cards do
      page_idx = (page_idx - 1 + delta) % #cards + 1
      local card = cards[page_idx]
      if manual or not card.want_auto or card.want_auto() then break end
    end
    page_ticks = 0
    if manual then hold_ticks = 300 end
    reset_ai(true)
  end

  local function switch_pet(delta)
    if #pet_names < 2 then return end
    pet_idx = (pet_idx - 1 + delta) % #pet_names + 1
    pet = H.avatar.load(pet_names[pet_idx]) or {}
    if solo and H.avatar.set_active then H.avatar.set_active(pet_names[pet_idx]) end
    reset_ai(true)
  end

  local function step_ai(cur_app, detail, http_busy)
    if not (AI.enabled and AI.enabled() and ticks >= 20) then return end
    local b = AI.poll()
    if b == "rate_limit" then
      ai_guard = 1200
      ai_cool = 1200
      if H.log then H.log("ai rate limited (429), backing off 120s") end
    elseif type(b) == "table" and b.caption then
      if solo or not b.app or b.app == cur_app then
        local list = (type(b.beats) == "table" and #b.beats >= 1) and b.beats or {b}
        ai_beats, ai_idx = list, 1
        ai_beat_dur = #list <= 3 and mx(52, mn(80, fl(AI_INTERVAL / #list))) or 36
        ai_t = ai_beat_dur
        if H.log then
          H.log(fmt("ai queued %d beats (card=%s):", #list, tostring(b.app or "solo")))
          for i, bt in ipairs(list) do
            H.log(fmt("  beat %d/%d: mood=%s act=%s choreo=%s x=%s cap=%q%s",
              i, #list, tostring(bt.mood), tostring(bt.act or "-"),
              tostring(bt.choreo or "-"), tostring(bt.focus_x or "-"),
              tostring(bt.caption or ""), bt.kf and (" kf=" .. #bt.kf) or ""))
          end
        end
        play_beat(list[1])
      end
    elseif not http_req and not retry_url and not http_busy and ai_cool <= 0 and detail and AI.request(detail, AI_BEATS) then
      if H.log then H.log(fmt("ai ask (%d beats): %s", AI_BEATS, detail)) end
      ai_cool = AI_INTERVAL
      ai_guard = 100
    end
  end

  local function poll_services(want_ai)
    local tag, _, _, detail, focus_x, avoid_x, look_x, ambient = eval_state(want_ai)
    if tag ~= last_tag then last_tag = tag end

    local http_busy = false
    local http = ONLINE and ticks >= HTTP_WAIT and H.http
    if http and http.get then
      if http_req then
        local r = http.poll(http_req)
        if r then
          local target_idx = http_card
          http_req, http_card, http_busy = nil, nil, true
          if r.status == 200 and r.body and target_idx and cards[target_idx] then
            local decoded = http.json_decode(r.body, true)
            if type(decoded) == "table" and cards[target_idx].on_http then
              cards[target_idx].on_http(decoded, make_live_ctx(target_idx))
            end
          elseif target_idx and cards[target_idx] and cards[target_idx].on_http_error then
            cards[target_idx].on_http_error(r, make_live_ctx(target_idx))
          end
        end
      elseif not (AI.busy and AI.busy()) then
        if retry_url then
          local id = http.get(retry_url)
          if id then
            http_req, http_card = id, retry_card
            retry_url, retry_card = nil, nil
          end
        else
          for step = 0, #cards - 1 do
            local i = (page_idx - 1 + step) % #cards + 1
            local card = cards[i]
            if card.poll_http then
              local url = card.poll_http(get_ctx(i))
              if url then
                local id = http.get(url)
                if id then http_req, http_card = id, i else retry_url, retry_card = url, i end
                break
              end
            end
          end
        end
      end
    end

    local cur = cards[page_idx]
    step_ai(cur and (cur._name or cur.app_name or cur.id), detail, http_busy)

    return focus_x, avoid_x, look_x, ambient
  end

  sync_mood()

  local app = {interval = 100}

  app.set_mood = function(m, txt)
    if m == "calm" or m == "lively" then
      if pet.set_mood then pet.set_mood(m, txt) end
      return
    end
    if m == "pet" then
      pet_timer = 18
      reset_ai()
      return
    end
    for i, card in ipairs(cards) do
      if card._name == m or card.id == m then
        page_idx, page_ticks, hold_ticks = i, 0, 200
        reset_ai()
        return
      end
    end
    if m == "select" or m == "left" or m == "right" then
      app.render(m)
    end
  end

  local function tick_ai_beat()
    if not ai_beats then return end
    ai_t = ai_t - 1
    local left = RG and RG.clip_left and RG.clip_left() or 0
    if ai_t <= 0 and (left <= 1 or ai_t <= -40) then
      ai_idx = ai_idx + 1
      local nxt = ai_beats[ai_idx]
      if nxt then
        ai_t = ai_beat_dur
        play_beat(nxt)
      else
        reset_ai()
      end
    end
  end

  app.render = function(e)
    if solo then
      if e == "left" or e == "right" then
        switch_pet(e == "left" and -1 or 1)
      elseif e == "select" then
        calm = not calm
        if H.avatar.calm then H.avatar.calm(calm) end
        ai_beats, ai_idx, ai_t = nil, 0, 0
        if pet.set_mood then pet.set_mood(calm and "calm" or "lively", calm and "Calm mode" or "Lively mode") end
        if not calm and AI.event then AI.event("pet") end
      elseif e == "tick" then
        ticks = ticks + 1
        if ticks % 10 == 0 then ONLINE = check_online() end
        ai_cool = mx(0, ai_cool - 1)
        ai_guard = mx(0, ai_guard - 1)
        if AI.flush then AI.flush(false) end
        if not calm then
          tick_ai_beat()
          step_ai("solo", "app=solo;cue=open;mode=lively;stage=x18..76", false)
        end
      end
      app.interval = pet.interval or 100
      return pet.render and pet.render(e == "tick" and "tick" or "redraw") or {}
    end

    local card = cards[page_idx]
    if not card then
      return {
        {text = "NO APPS SELECTED", x = 16, y = 40, scale = 3},
        {text = "Enable apps in Living Home\non the Desk Hub website.", x = 16, y = 100, scale = 2},
      }
    end
    if (e == "left" or e == "right") and #cards == 1 then
      if card.render and not card.draw then
        return card.render(e) or {}
      end
      switch_pet(e == "left" and -1 or 1)
    elseif e == "left" or e == "right" then
      switch_page(e == "left" and -1 or 1, true)
    elseif e == "select" then
      if card.render and not card.draw then
        hold_ticks = 300
        return card.render("select") or {}
      end
      if card.on_select then card.on_select(make_live_ctx(page_idx)) end
      reset_ai()
    elseif e == "tick" then
      ticks = ticks + 1
      if ticks % 10 == 0 then ONLINE = check_online() end
      page_ticks = page_ticks + 1
      hold_ticks = mx(0, hold_ticks - 1)
      ai_cool = mx(0, ai_cool - 1)
      ai_guard = mx(0, ai_guard - 1)
      tick_ai_beat()
      if AI.flush then AI.flush(false) end

      if pet_timer > 0 then
        pet_timer = pet_timer - 1
        if pet_timer == 0 then sync_mood() end
      end

      for i, c in ipairs(cards) do
        if c.tick then c.tick(make_live_ctx(i)) end
      end

      local hold_auto = (card.hold_auto and card.hold_auto()) or card_urgent(card)
      if ROTATE_TICKS > 0 and hold_ticks == 0 and not hold_auto and page_ticks >= ROTATE_TICKS then
        switch_page(1, false)
      end

      local focus_x, avoid_x, look_x, ambient = poll_services(ai_cool <= 0)
      card = cards[page_idx]
      if card.draw and pet.step then
        pet.step("tick", {
          embedded = true,
          no_props = card.no_props == true,
          no_sky = true,
          focus_x = focus_x,
          avoid_x = avoid_x,
          look_x = look_x,
          ambient = ambient and pet_timer == 0,
        })
      end
    end

    card = cards[page_idx]
    if card.render and not card.draw then
      app.interval = card.interval or 100
      return card.render("tick") or {}
    end
    app.interval = 100
    D.begin(100, ROWS)
    D.span(GROUND, 1, 100)
    widgets = {{type = "grid", x = 0, y = 96, cols = 100, rows = ROWS, scale = 4}}
    add_rect(8, 93, 384, 1)

    card.draw(make_live_ctx(page_idx))
    if not ONLINE and card.needs_net then
      add_text("SETUP WI-FI", 10, 10, 3)
      add_text(SETUP_HINT, 10, 46, 2)
    end

    if pet_timer > 0 or (card.has_hearts and card.has_hearts()) then
      local hx = (pet.anchor and pet.anchor().x) or 50
      local hy = mx(2, rd(GROUND - 25 - sin(ticks * 0.35) * 2))
      for j = 0, 24 do
        if ((0xAFFDC4 >> (24 - j)) & 1) == 1 then D.span(hy + j // 5, hx - 2 + j % 5) end
      end
    end

    if pet.draw_rig then
      pet.draw_rig({cols = 100, ground = GROUND, no_floor = true, no_sky = true, no_props = card.no_props == true})
    end
    if D.direct then widgets[1].draw_buf = true else widgets[1].cells = D.cells() end

    add_frame(338, 6, 54, 18, 1)
    add_text((card.pill and card.pill()) or (card._name or "APP"):sub(1, 5):upper(), 338, 7, 1, 54, "center")
    if #cards > 1 then
      for j = 1, #cards do
        local active = (j == page_idx)
        add_rect(390 - (#cards - j) * 8, 28, active and 6 or 3, active and 4 or 3)
      end
    end
    add_text((pet.caption and pet.caption()) or "", 8, H.height - 17, 1, 384, "center")
    return widgets
  end

  app.on_exit = function()
    if AI.flush then AI.flush(true) end
  end

  return app
end

return dashboard
