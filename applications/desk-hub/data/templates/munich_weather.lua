-- Name: Munich Weather
local U = "https://api.open-meteo.com/v1/forecast?latitude=48.137&longitude=11.575"
  .. "&daily=weather_code,sunshine_duration"
  .. "&hourly=weather_code,temperature_2m,precipitation_probability"
  .. "&timezone=auto&forecast_days=1"

local req, D, E = nil, nil, "WAIT"  -- pending HTTP request / parsed day / status
local t, rf = 0, 0                  -- ticks (500 ms each) / ticks since refresh

local function get()
  local err
  req, err = hub.http.get(U)
  if not req then E = err or "OFFLINE" end
end

local function read(body)
  local d = hub.http.json_decode(body)
  if not (d and d.daily) then E = "ERR"; return end
  local x = d.daily
  local v = {}
  for i, k in ipairs({"time", "weather_code", "sunshine_duration"}) do
    if not x[k] or x[k][1] == nil then E = "ERR"; return end
    v[i] = x[k][1]
  end
  local h = d.hourly
  if not (h and h.time and h.weather_code and h.temperature_2m
      and h.precipitation_probability) then E = "ERR"; return end
  local Q = {}
  for _, H in ipairs({"08:00", "14:00", "22:00"}) do
    for j, T in ipairs(h.time) do
      if T == v[1] .. "T" .. H and h.weather_code[j]
          and h.temperature_2m[j] and h.precipitation_probability[j] then
        Q[#Q + 1] = {h.weather_code[j], h.temperature_2m[j],
                     h.precipitation_probability[j]}
        break
      end
    end
  end
  if #Q < 3 then E = "ERR"; return end
  D = {dt = v[1], cd = v[2], sn = v[3], off = d.utc_offset_seconds or 3600, p = Q}
  E = nil
end

-- WMO weather code -> icon class
local function M(cd)
  if cd >= 71 and cd <= 77 or cd == 85 or cd == 86 then return "snow" end
  if cd >= 51 and cd <= 67 or cd >= 80 and cd <= 82 or cd >= 95 then return "rain" end
  if cd <= 1 then return "sun" end
  return "cloud"
end

local function view()
  if not D then
    return {{text = "MUNICH WEATHER\n" .. E, x = 8, y = 6}}
  end
  local hr = (hub.clock().hour + D.off // 3600) % 24   -- local hour
  local nt = hr >= 22 or hr < 6                        -- night
  local pm = hr >= 19 and hr < 22                      -- evening
  local wx = M(D.cd)
  local rr = math.min(60, (hub.height - 28) // 4)      -- grid rows (4 px/cell)
  local ls = {}
  for i = 1, rr do ls[i] = string.rep("0", 100) end

  -- Stamp a shape into the pixel grid at (x, y).
  -- Shape rows are "0"/"1" strings, or "A<w><hex>" = width <w> + hex bitmask.
  -- s doubles each cell (2x pixel size). The x==37 special case lets the big
  -- face overlap itself row-wise (every 4th row drawn twice).
  local function P(x, y, sh, s)
    s = s or 1
    for i, p in ipairs(sh) do
      if p:byte(1) > 64 then
        local n = tonumber(p:sub(2), 16)
        local w = p:byte(1) - 65
        p = ""
        for j = w - 1, 0, -1 do p = p .. (n >> j & 1) end
      end
      if s == 2 then p = p:gsub(".", "%0%0") end
      for j = 0, s - 1 + (x == 37 and i % 4 == 0 and 1 or 0) do
        local row = y + (i - 1) * s + j + (x == 37 and (i - 1) // 4 or 0)
        if row <= rr then
          ls[row] = ls[row]:sub(1, x - 1) .. p .. ls[row]:sub(x + #p)
        end
      end
    end
  end

  local ey = (nt or t % 24 == 0) and "V0" or "V14050"  -- face eyes (blink)
  local hp = t // 4 % 2                                -- blink/bob phase

  -- big sun/moon face with blinking eyes
  P(37, 6 - (not nt and not pm and hp or 0), {
    "V18030", "V3c078", "V7fffc", "Vffffe", "V1fffff", "V1c0007", "V1c070",
    ey, "V1c070", "V1c0007", "V2200", "V1c1f07", "Ve000e", "V7fffc", "V3fff8",
    "V38038", "V7803c",
  }, 2)
  P(18, 46, {string.rep("1", 70)})                     -- horizon line
  if nt then                                           -- moon + stars
    P(78, 4 + hp, {"11111", "00010", "00100", "01000", "11111"})
  elseif wx == "snow" then                             -- snowman
    P(8, 14 - hp, {"Lf8", "L1fc", "L88", "La8", "L88", "L70", "Lf8",
                   "L58d", "L3ae", "L88", "La8", "L70"}, 2)
    P(36, 45, {"j1ffffffffff", "jfffffffffe"})
  elseif wx == "rain" then                             -- cloud + falling drops
    P(23, 4 - hp, {"Ne0", "N3f8", "Nffe", "N1fff", "N40", "N40", "N40"}, 2)
    for i = 1, 5 do P(7 + i * 16, 8 + (t + i * 3) % 19, {"01", "10"}) end
  elseif D.sn > 36000 then                             -- very sunny (10 h sun)
    P(30, 3 - hp, {"T3fe0", "T7ff0", "T7ffff", "T1fffc"}, 2)
  elseif wx ~= "sun" then                              -- dull cloud
    P(75, 8 + hp, {"J78", "Jfc", "J1ff", "J1ff"}, 2)
  end
  if pm then                                           -- steaming cup, evening
    P(75, 31 + hp, {"10101", "00000", "11111", "10011", "11110"}, 2)
  end

  local icons = {                                      -- 3x3 forecast icons
    snow = {"10101", "01110", "10101"},
    rain = {"01110", "11111", "01010"},
    sun = {"01010", "11111", "01010"},
    cloud = {"01110", "11111", "11111"},
  }
  for i, p in ipairs(D.p) do
    P(5 + (i - 1) * 33, 54, i == 3 and p[1] <= 1 and {"011", "110", "011"}
      or icons[M(p[1])])
  end

  local W = {
    {type = "grid", x = 0, y = 28, cols = 100, rows = rr, scale = 4,
     cells = table.concat(ls)},
    {text = "MUNICH " .. D.dt .. (E and " !" or ""), x = 8, y = 6},
    {text = nt and "DREAMING OF TOMORROW"
      or hr < 9 and "RISE AND SHINE!"
      or pm and "TIME FOR A COZY CUP"
      or wx == "snow" and "SNOW MUCH FUN!"
      or wx == "rain" and "PUDDLE PATROL!"
      or D.sn > 36000 and "SUN HAT: ENGAGED!"
      or wx == "sun" and "HELLO, SUNSHINE!"
      or "CLOUD WATCHING CLUB",
     x = 185, y = 6, width = 207, align = "right"},
  }
  for i, p in ipairs(D.p) do
    local x = (i - 1) * 133
    W[#W + 1] = {text = ({"MORNING", "AFTERNOON", "NIGHT"})[i],
                 x = x, y = 216, width = 133, align = "center"}
    W[#W + 1] = {text = math.floor(p[2] + 0.5) .. "C  " .. p[3] .. "%",
                 x = x + 40, y = 238, width = 90, align = "center"}
  end
  return W
end

get()

return {
  interval = 500,
  render = function(e)
    t, rf = t + 1, rf + 1
    if req then
      local res, err = hub.http.poll(req)
      if res then
        req = nil
        if res.error or res.status ~= 200 then E = "OFFLINE"
        else read(res.body) end
      elseif err then
        req = nil
        E = "OFFLINE"
      end
    end
    if not req and (e == "select" or rf >= 1800) then  -- refresh: button or 15 min
      rf = 0
      get()
    end
    return view()
  end,
}
