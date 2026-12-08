-- Companion AI director: builds prompts, parses 2-beat/keyframe replies, and persists life stats.
local H = hub
local fmt = string.format

local CUE_RULES = {
  open = {
    moods = "idle|calm|cheer|hurry|alert|sad|worried|rain|sleep",
    choreos = "hop_cheer|hover_swoop|loop_twirl|peek_shy|show_off|pace_worry|bask_calm",
    rule = "Tell a clear, funny 2-beat mini-story reacting directly to the open app.",
  },
  sad = {
    moods = "sad|worried|calm",
    choreos = "droop_sigh|pace_worry|peek_shy",
    rule = "Situation is DOWN/LOSING. Express genuine sadness, disappointment, or sympathy. NO celebration or joking cheer.",
  },
  worried = {
    moods = "worried|sad|calm|idle",
    choreos = "pace_worry|droop_sigh|peek_shy",
    rule = "Situation is TENSE/DELAYED. Express nervous anticipation, pacing, or dry sighing. NO party celebration.",
  },
  panic = {
    moods = "panic|hurry|alert",
    choreos = "dash_panic|startle_jump|hover_swoop",
    rule = "URGENT DEADLINE NOW! Urge the user loudly and urgently to move/act. NO sleeping or calm chilling.",
  },
  hurry = {
    moods = "hurry|panic|alert",
    choreos = "dash_panic|hover_swoop|startle_jump",
    rule = "TIME-SENSITIVE soon. Nudge the user briskly and energetically toward action.",
  },
  cheer = {
    moods = "cheer|hurry|idle",
    choreos = "hop_cheer|show_off|loop_twirl|hover_swoop",
    rule = "HAPPY WIN/MILESTONE! Celebrate genuinely in character, referencing the score, goal, pet, or sip.",
  },
  quiet = {
    moods = "calm|sleep",
    choreos = "bask_calm|peek_shy",
    rule = "FOCUS SESSION. Stay calm, supportive, and non-distracting. NO screaming or chaotic jumping.",
  },
  night = {
    moods = "sleep|calm|idle",
    choreos = "bask_calm|peek_shy|hover_swoop",
    rule = "LATE NIGHT. Be cozy/sleepy (or quietly active if nocturnal).",
  },
  rain = {
    moods = "rain|sad|calm",
    choreos = "droop_sigh|bask_calm|peek_shy",
    rule = "RAINY WEATHER outside. React specifically to the rain/temperature.",
  },
}

local CHOREO_ALIAS = {
  hop_cheer = "hop_cheer", hop = "hop_cheer",
  pace_worry = "pace_worry", pace = "pace_worry",
  droop_sigh = "droop_sigh", droop = "droop_sigh", sad = "droop_sigh",
  dash_panic = "dash_panic", dash = "dash_panic", panic = "dash_panic",
  startle_jump = "startle_jump", startle = "startle_jump", jump = "startle_jump",
  hover_swoop = "hover_swoop", swoop = "hover_swoop", roam = "hover_swoop",
  peek_shy = "peek_shy", sneak = "peek_shy", peek = "peek_shy",
  bask_calm = "bask_calm", chill = "bask_calm", calm = "bask_calm",
  show_off = "show_off", proud = "show_off", stretch = "show_off",
  loop_twirl = "loop_twirl", twirl = "loop_twirl",
}

local TARGET_X = {left = 26, center = 50, right = 68, prop = 74, away_prop = 24}

local function clamp(v, lo, hi) return v < lo and lo or v > hi and hi or v end
local function in_pipe(tok, list)
  if type(tok) ~= "string" or tok == "" or type(list) ~= "string" or list == "" then return false end
  return ("|" .. list .. "|"):find("|" .. tok .. "|", 1, true) ~= nil
end
local function first_pipe(list) return (list or ""):match("^([^|]+)") or "" end

local function json_esc(s)
  return (tostring(s or ""):gsub('[\\"\r\n\t%c]', function(c)
    if c == "\\" or c == '"' then return "\\" .. c end
    return " "
  end))
end

local function clean_ascii(s, limit)
  s = tostring(s or "")
  if H.text and H.text.ascii then s = H.text.ascii(s) end
  s = s:gsub("\194\160", " ")
       :gsub("\226\128[\152\153\156\157]", "'")
       :gsub("\226\128[\147\148]", "-")
       :gsub("\226\128\166", "...")
       :gsub("\226\128\188", "!!")
       :gsub("\226\129\137", "!?")
       :gsub('["\\]', "")
       :gsub("[^%g ]", "")
       :gsub("  +", " ")
       :gsub("^ ", "")
       :gsub(" $", "")
  limit = limit or 28
  if #s > limit then
    s = s:sub(1, limit)
    local cut = s:match("^(.*) [^ ]+$")
    if cut and #cut >= 8 then s = cut end
  end
  return s
end

local function classify_cue(ctx)
  if type(ctx) ~= "string" then return "open" end
  local explicit = ctx:match("cue=([a-z]+)")
  if explicit and CUE_RULES[explicit] then return explicit end
  if ctx:find("behind", 1, true) or ctx:find("loss", 1, true) or ctx:find("losing", 1, true) then return "sad" end
  if ctx:find("DUE", 1, true) or ctx:find("BREAK", 1, true) or ctx:find("1m", 1, true) or ctx:find("0m", 1, true) then return "panic" end
  if ctx:find("delay", 1, true) or ctx:find("worried", 1, true) then return "worried" end
  if ctx:find("focus", 1, true) then return "quiet" end
  return "open"
end

-- ---------- Persistent daily life stats (bond / energy / curiosity) ----------
local life, life_loaded, last_interact_min = nil, false, nil
local history, hist_i = {"", "", ""}, 0

local function now_min_and_day()
  if H.clock then
    local c = H.clock()
    if c and c.year and c.year >= 2020 then
      local d = (H.time and H.time.days) and H.time.days(c.year, c.month, c.day)
                or (c.year * 372 + c.month * 31 + c.day)
      return d * 1440 + (c.hour or 0) * 60 + (c.minute or 0), d, c.hour or 12
    end
  end
  return 0, 0, 12
end

local function default_life(day)
  return {day = day, pets = 0, cups = 0, focus = 0, goals = 0, rushes = 0,
          bond = 55, energy = 75, curiosity = 60, last = "woke_up"}
end

local function save_life()
  if not (life and H.memory and H.memory.write_life) then return end
  local txt = fmt("day=%d\npets=%d\ncups=%d\nfocus=%d\ngoals=%d\nrushes=%d\nbond=%d\nenergy=%d\ncuriosity=%d\nlast=%s\n",
    life.day, life.pets, life.cups, life.focus, life.goals, life.rushes,
    life.bond, life.energy, life.curiosity, life.last)
  H.memory.write_life(txt)
end

local function ensure_life()
  local m, day, hour = now_min_and_day()
  if not life_loaded then
    life_loaded = true
    life = default_life(day)
    last_interact_min = m
    local raw = H.memory and H.memory.read_life and H.memory.read_life()
    if type(raw) == "string" then
      for k, v in raw:gmatch("([a-z_]+)=([^\r\n]+)") do
        if k == "last" then life.last = v:sub(1, 23)
        elseif life[k] ~= nil then life[k] = tonumber(v) or life[k] end
      end
      life.bond = clamp(life.bond, 15, 100)
      life.energy = clamp(life.energy, 15, 100)
      life.curiosity = clamp(life.curiosity, 15, 100)
    end
  end
  if day > 0 and life.day ~= day then
    local carry = clamp(life.bond - 5, 35, 95)
    life = default_life(day)
    life.bond = carry
    save_life()
  end
  return m, hour
end

local function life_snapshot()
  local m, hour = ensure_life()
  local idle = math.max(0, m - (last_interact_min or m))
  local bond = clamp(life.bond - idle // 30, 20, 100)
  local cur = clamp(life.curiosity + idle // 3, 25, 95)
  local eng = (hour >= 21 or hour < 5) and clamp(life.energy - 25, 15, 100) or life.energy
  return fmt("bond=%d energy=%d curiosity=%d pets=%d cups=%d focus=%d idle=%dm last=%s",
    bond, eng, cur, life.pets, life.cups, life.focus, idle, life.last)
end

local function record_event(kind)
  if type(kind) ~= "string" or kind == "" then return end
  local m = ensure_life()
  last_interact_min = m
  if kind == "pet" then
    life.pets = life.pets + 1
    life.bond = clamp(life.bond + 6, 15, 100)
    life.energy = clamp(life.energy + 3, 15, 100)
    life.curiosity = clamp(life.curiosity - 10, 20, 95)
    life.last = "petted"
  elseif kind == "sip" then
    life.cups = life.cups + 1
    life.bond = clamp(life.bond + 4, 15, 100)
    life.energy = clamp(life.energy + 8, 15, 100)
    life.last = "sipped_water"
  elseif kind == "focus" then
    life.focus = life.focus + 1
    life.bond = clamp(life.bond + 7, 15, 100)
    life.energy = clamp(life.energy - 5, 20, 100)
    life.curiosity = clamp(life.curiosity + 12, 20, 95)
    life.last = "finished_focus"
  elseif kind == "break" then
    life.energy = clamp(life.energy + 10, 15, 100)
    life.curiosity = clamp(life.curiosity + 8, 20, 95)
    life.last = "break_time"
  elseif kind == "goal" then
    life.goals = life.goals + 1
    life.bond = clamp(life.bond + 5, 15, 100)
    life.energy = clamp(life.energy + 10, 15, 100)
    life.last = "goal_scored"
  elseif kind == "rush" then
    life.rushes = life.rushes + 1
    life.energy = clamp(life.energy + 5, 15, 100)
    life.last = "transit_rush"
  else
    life.last = kind:sub(1, 23)
  end
  save_life()
end

-- ---------- Prompt building & response parsing ----------
local function parse_hub_cues(ctx)
  local cards_allow = type(ctx) == "string" and ctx:match("cards=([^;%s]+)") or nil
  local card_cues = {}
  if type(ctx) == "string" then
    local hub_s = ctx:match("hub=%[(.-)%]")
    if hub_s then
      for cname, ccue in hub_s:gmatch("([%w_%-]+)%(([%a]+)%)") do
        if CUE_RULES[ccue] then card_cues[cname] = ccue end
      end
    end
  end
  return cards_allow, card_cues
end

local function build_request(model, cue, cue_acts, mem, ctx, life_str, hist_str)
  local r = CUE_RULES[cue] or CUE_RULES.open
  local acts = (cue_acts and cue_acts ~= "") and cue_acts or "idle"
  local cards_allow = parse_hub_cues(ctx)
  local multi = cards_allow and cards_allow:find("|", 1, true) ~= nil
  local extra = (model and model:find("gpt-oss", 1, true)) and '"reasoning_effort":"low",' or ""
  local sys
  if multi then
    local all_acts = (H.rig and H.rig.get_cue_acts and H.rig.get_cue_acts("open")) or acts
    if all_acts == "" then all_acts = acts end
    sys = fmt(
      'You direct a living 1-bit pixel desk pet and its Living Home cards on stage x=18..76 (right props near x=92). '
      .. 'Follow memory.md strictly: %s Reply ONLY compact JSON (no markdown): '
      .. '{"beats":[{"card":"%s","mood":"idle|calm|cheer|hurry|alert|sad|worried|rain|sleep|panic",'
      .. '"act":"%s","choreo":"hop_cheer|hover_swoop|loop_twirl|peek_shy|show_off|pace_worry|droop_sigh|dash_panic|startle_jump|bask_calm",'
      .. '"target":"center|left|right|prop|away_prop","caption":"<=26 ASCII chars"},...]}. '
      .. 'Write 10 varied beats (~5-6s each, covering the next 60s) as one cohesive mini-story across the cards in hub=[...]: '
      .. 'group 2-4 consecutive beats per card before switching; match each beat mood/act/choreo/caption to that card cue & live status. '
      .. 'Optional "kf":[{t,x,lift,squash,lean,head,arm_l,arm_r,extra,face}] on a beat for custom keyframes. '
      .. 'Captions <=26 ASCII chars, no emojis, mention card details directly, never repeat Avoid.',
      mem or "", cards_allow, all_acts)
  else
    sys = fmt(
      'You direct a living 1-bit pixel desk pet on stage x=18..76 (right props near x=92). '
      .. 'Follow memory.md strictly: %s Story rule: %s Reply ONLY compact JSON (no markdown): '
      .. '{"beats":[{"mood":"%s","act":"%s","choreo":"%s","target":"center|left|right|prop|away_prop",'
      .. '"emote":"none|heart|spark|music|question|alert|zzz|sweat","caption":"<=26 ASCII chars"},...]}. '
      .. 'Write 10 varied beats (~5-6s each, covering the next 60s) as an evolving mini-story reacting to Desk: '
      .. 'vary acts, choreos, targets, and captions across beats. '
      .. 'Optional "kf":[{t,x,lift,squash,lean,head,arm_l,arm_r,extra,face}] on a beat for custom keyframes. '
      .. 'Captions <=26 ASCII chars, no emojis, mention Desk details directly, never repeat Avoid.',
      mem or "", r.rule, r.moods, acts, r.choreos)
  end
  local usr = fmt("Desk: %s. Life: %s. Avoid: %s", ctx or "", life_str or "", hist_str or "")
  return fmt(
    '{"model":"%s",%s"temperature":0.9,"max_tokens":1800,"messages":['
    .. '{"role":"system","content":"%s"},{"role":"user","content":"%s"}]}',
    json_esc(model or "gpt-4.1-nano"), extra, json_esc(sys), json_esc(usr))
end

local function norm_choreo(raw, allowed)
  local canon = CHOREO_ALIAS[raw or ""]
  if canon and in_pipe(canon, allowed) then return canon end
  return first_pipe(allowed)
end

local function next_pipe(cur, list)
  if type(list) ~= "string" or list == "" then return cur end
  local first, take = nil, false
  for tok in list:gmatch("[^|]+") do
    if not first then first = tok end
    if take then return tok end
    if tok == cur then take = true end
  end
  return first or cur
end

local function parse_beat(d, r, a_allow, all_acts, fallback_cap, prev_choreo)
  if type(d) ~= "table" then return nil end
  local mood = in_pipe(d.mood, r.moods) and d.mood or first_pipe(r.moods)
  local act = (all_acts and in_pipe(d.act, all_acts) and (a_allow == "" or in_pipe(d.act, a_allow)))
              and d.act or (a_allow ~= "" and first_pipe(a_allow) or nil)
  local choreo = norm_choreo(d.choreo, r.choreos)
  if prev_choreo and choreo == prev_choreo then
    choreo = next_pipe(choreo, r.choreos)
  end
  local fx = tonumber(d.x) or tonumber(d.focus_x)
  fx = (fx and fx >= 18 and fx <= 82) and math.floor(fx + 0.5) or TARGET_X[d.target] or nil
  local cap = clean_ascii(d.caption, 28)
  if cap == "" then cap = fallback_cap or "" end
  if cap == "" then return nil end
  local b = {
    mood = mood, act = act, choreo = choreo, target = d.target,
    emote = d.emote or "none", focus_x = fx, caption = cap,
  }
  if type(d.kf) == "table" and #d.kf >= 2 then
    b.kf = d.kf
    b.prop_mode = d.prop_mode
    b.prop = d.prop
  end
  return b
end

local function parse_response(resp_json, ctx, cue_acts, all_acts)
  if not (H.http and H.http.json_decode) then return nil end
  local env = H.http.json_decode(resp_json, true)
  local content = type(env) == "table" and type(env.choices) == "table"
    and type(env.choices[1]) == "table" and type(env.choices[1].message) == "table"
    and env.choices[1].message.content
  if type(content) ~= "string" or content == "" then return nil end

  local cue = classify_cue(ctx)
  local r = CUE_RULES[cue] or CUE_RULES.open
  local tag = type(ctx) == "string" and ctx:match("tag=([^;%s]+)") or nil
  local app_id = type(ctx) == "string" and ctx:match("app=([^;%s]+)") or nil
  local cards_allow, card_cues = parse_hub_cues(ctx)
  local multi = cards_allow and cards_allow:find("|", 1, true) ~= nil
  local a_allow = (cue_acts and cue_acts ~= "") and cue_acts or ""

  local body = content:match("%b{}")
  local d = body and H.http.json_decode(body, true) or nil
  if type(d) ~= "table" then
    local cap = clean_ascii(content, 28)
    if cap == "" then return nil end
    local b1 = {
      mood = first_pipe(r.moods),
      act = a_allow ~= "" and first_pipe(a_allow) or nil,
      choreo = first_pipe(r.choreos),
      caption = cap,
      card = multi and first_pipe(cards_allow) or app_id,
    }
    return {
      mood = b1.mood, act = b1.act, choreo = b1.choreo, caption = b1.caption,
      tag = tag, app = app_id, multi = multi, beats = {b1},
    }
  end

  local beats = {}
  if type(d.beats) == "table" and #d.beats >= 1 then
    local cur_card = multi and first_pipe(cards_allow) or app_id
    for i = 1, math.min(10, #d.beats) do
      local item = d.beats[i]
      local prev = beats[#beats]
      local bc = cur_card
      if multi and type(item) == "table" and type(item.card) == "string" and in_pipe(item.card, cards_allow) then
        bc = item.card
        cur_card = bc
      end
      local bcue = (multi and bc and card_cues[bc]) or cue
      local br = CUE_RULES[bcue] or r
      local ba = (multi and H.rig and H.rig.get_cue_acts and H.rig.get_cue_acts(bcue)) or a_allow
      if ba == "" then ba = a_allow end
      local b = parse_beat(item, br, ba, all_acts, i == 1 and "Check this out!" or nil, prev and prev.choreo)
      if b then
        b.card = bc
        beats[#beats + 1] = b
      end
    end
  end
  if #beats == 0 then
    local ncap = clean_ascii(d.next_caption, 28)
    local b1 = parse_beat(d, r, a_allow, all_acts, ncap ~= "" and ncap or (d.act or "Check this out!"))
    if b1 then
      b1.card = multi and first_pipe(cards_allow) or app_id
      beats[1] = b1
      if ncap ~= "" and clean_ascii(d.caption, 28) ~= "" then
        local b2 = parse_beat({
          mood = d.next_mood, act = d.next_act, choreo = d.next_choreo,
          target = d.next_target, x = d.next_x, emote = d.next_emote, caption = d.next_caption,
        }, r, a_allow, all_acts)
        if b2 then
          b2.card = b1.card
          beats[2] = b2
        end
      end
    end
  end
  if #beats == 0 then return nil end

  local b1, b2 = beats[1], beats[2]
  local res = {
    mood = b1.mood, act = b1.act, choreo = b1.choreo, target = b1.target,
    emote = b1.emote, focus_x = b1.focus_x, caption = b1.caption,
    kf = b1.kf, prop_mode = b1.prop_mode, prop = b1.prop,
    tag = tag, app = app_id, multi = multi, beats = beats,
  }
  if b2 then
    res.next_mood, res.next_act, res.next_choreo = b2.mood, b2.act, b2.choreo
    res.next_x, res.next_caption = b2.focus_x, b2.caption
  end
  return res
end

-- ---------- Async driver (shared by dashboard & solo companion) ----------
local pending = nil

local function enabled()
  local cfg = H.config and H.config() or {}
  local dev = H.device and H.device() or {}
  return cfg.ai_enabled == true and dev.wifi_enabled ~= false and not dev.ap_mode
end

local function request(ctx_or_name, maybe_ctx)
  if pending or not enabled() or not (H.http and H.http.post_ai) then return false end
  local name = maybe_ctx and ctx_or_name or (H.avatar and H.avatar.current and H.avatar.current()) or "mochi"
  local ctx = maybe_ctx or ctx_or_name or "card=clock"
  local cfg = H.config and H.config() or {}
  local model = (cfg.ai_model and cfg.ai_model ~= "") and cfg.ai_model
                or (cfg.ai_provider == "groq" and "openai/gpt-oss-120b" or "gpt-4.1-nano")
  local cue = classify_cue(ctx)
  local cue_acts = (H.rig and H.rig.get_cue_acts) and H.rig.get_cue_acts(cue) or ""
  local all_acts = (H.rig and H.rig.get_cue_acts) and H.rig.get_cue_acts("open") or ""
  local mem = (H.memory and H.memory.read and H.memory.read(name)) or ("# " .. name)
  local hist = history[1] .. " | " .. history[2] .. " | " .. history[3]
  local body = build_request(model, cue, cue_acts, mem, ctx, life_snapshot(), hist)
  local id = H.http.post_ai(body)
  if not id then return false end
  pending = {id = id, ctx = ctx, cue_acts = cue_acts, all_acts = all_acts}
  return true
end

local function poll()
  if not (pending and H.http and H.http.poll) then return nil end
  local r = H.http.poll(pending.id)
  if not r then return nil end
  local p = pending
  pending = nil
  if r.status == 429 then return "rate_limit" end
  if r.status and r.status >= 200 and r.status < 300 and type(r.body) == "string" then
    local beat = parse_response(r.body, p.ctx, p.cue_acts, p.all_acts)
    if beat then
      for i = 1, math.min(2, #(beat.beats or {})) do
        hist_i = hist_i % 3 + 1
        history[hist_i] = beat.beats[i].caption
      end
      ensure_life()
      life.curiosity = clamp(life.curiosity - 8, 30, 95)
      return beat
    end
  end
  return false
end

return {
  enabled = enabled,
  busy = function() return pending ~= nil end,
  request = request,
  poll = poll,
  event = record_event,
  life_snapshot = life_snapshot,
  classify_cue = classify_cue,
  build_request = build_request,
  parse_response = parse_response,
  clean_ascii = clean_ascii,
}
