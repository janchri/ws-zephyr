-- Name: Standby
-- Editable low-power standby screen backed by hub.standby().
-- Default: Wi-Fi off, static sleeping companion, local clock & date updated every 1 min.
local H = hub
local cfg = (H.config and H.config()) or {}
local tz = cfg.tz or "CET"
local show_avatar = cfg.standby_avatar ~= false
local show_clock = cfg.standby_clock ~= false
local show_battery = cfg.standby_battery ~= false
local wifi_on = cfg.standby_wifi_off == false
local update_sec = tonumber(cfg.standby_update_sec)
if update_sec == nil then update_sec = 60 end

local pet = nil
local static_grid = nil
local sleep_caption = "Press any button to wake"

if show_avatar and H.avatar and H.avatar.load then
  local names = H.avatar.list and H.avatar.list() or {}
  if #names > 0 then
    pet = H.avatar.load()
    if pet then
      if pet.set_mood then pet.set_mood("sleep") end
      if pet.step then
        for _ = 1, 24 do pet.step("tick", {no_sky = true}) end
      end
      local rows = math.min(44, (H.height - 114) // 4)
      if pet.draw then
        static_grid = pet.draw({x = 0, y = 96, cols = 100, rows = rows, scale = 4, no_sky = true})
      end
      if pet.caption then
        local cap = pet.caption()
        if cap and cap ~= "" then sleep_caption = cap end
      end
    end
  end
end

local function battery_text()
  if not show_battery or not H.device then return nil end
  local dev = H.device()
  if not dev or not dev.battery_available or not dev.battery_mv then return nil end
  local mv = dev.battery_mv
  local v = mv // 1000
  local cv = (mv % 1000) // 10
  if dev.battery_pct and dev.battery_pct >= 0 then
    return string.format("BAT %d.%02dV (%d%%)", v, cv, dev.battery_pct)
  end
  return string.format("BAT %d.%02dV", v, cv)
end

local function next_sleep_ms(now)
  if update_sec <= 0 then return 0 end
  if update_sec == 60 then
    local rem = 60 - ((now.second or 0) % 60)
    if rem <= 0 then rem = 60 end
    return rem * 1000
  end
  return update_sec * 1000
end

return {
  interval = 60000,
  render = function()
    local now = H.time.local_time(tz)
    if H.standby then
      H.standby({wifi = wifi_on, sleep_ms = next_sleep_ms(now)})
    end

    local bat = battery_text()
    local widgets = {}

    if static_grid then
      widgets[#widgets + 1] = static_grid
      widgets[#widgets + 1] = {type = "rect", x = 10, y = 92, width = 380, height = 1}
      if show_clock then
        widgets[#widgets + 1] = {text = now.hhmm, x = 12, y = 6, scale = 4, width = 200}
        widgets[#widgets + 1] = {text = now.date, x = 14, y = 54, scale = 2, width = 210}
      else
        widgets[#widgets + 1] = {text = "STANDBY", x = 14, y = 24, scale = 3, width = 240}
      end
      widgets[#widgets + 1] = {type = "rect", x = 314, y = 10, width = 76, height = 20}
      widgets[#widgets + 1] = {type = "rect", x = 315, y = 11, width = 74, height = 18, inverse = 1}
      widgets[#widgets + 1] = {text = "STANDBY", x = 314, y = 12, scale = 1, width = 76, align = "center"}
      if bat then
        widgets[#widgets + 1] = {text = bat, x = 220, y = 56, scale = 1, width = 170, align = "right"}
      end
      widgets[#widgets + 1] = {
        text = sleep_caption,
        x = 8,
        y = H.height - 17,
        scale = 1,
        width = 384,
        align = "center",
      }
      return widgets
    end

    if show_clock then
      widgets[#widgets + 1] = {text = "STANDBY", x = 0, y = 26, scale = 2, width = 400, align = "center"}
      widgets[#widgets + 1] = {text = now.hhmm, x = 0, y = 80, scale = 4, width = 400, align = "center"}
      widgets[#widgets + 1] = {text = now.date, x = 0, y = 138, scale = 2, width = 400, align = "center"}
      if bat then
        widgets[#widgets + 1] = {text = bat, x = 0, y = 180, scale = 2, width = 400, align = "center"}
      end
    else
      widgets[#widgets + 1] = {text = "STANDBY", x = 0, y = 96, scale = 3, width = 400, align = "center"}
      if bat then
        widgets[#widgets + 1] = {text = bat, x = 0, y = 148, scale = 2, width = 400, align = "center"}
      end
    end
    widgets[#widgets + 1] = {
      text = "Press any button to wake",
      x = 0,
      y = H.height - 26,
      scale = 1,
      width = 400,
      align = "center",
    }
    return widgets
  end,
}
