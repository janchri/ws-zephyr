-- Name: My Calendar
local offset = 0
local month_names = {"January", "February", "March", "April", "May", "June",
  "July", "August", "September", "October", "November", "December"}
local weekdays = {"Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"}
local function leap(year)
  return year % 4 == 0 and (year % 100 ~= 0 or year % 400 == 0)
end
local function month_data(year, month)
  local lengths = {31, leap(year) and 29 or 28, 31, 30, 31, 30,
    31, 31, 30, 31, 30, 31}
  local adjusted_year, adjusted_month = year, month
  if adjusted_month < 3 then adjusted_month, adjusted_year = adjusted_month + 12, adjusted_year - 1 end
  local weekday = (1 + math.floor(13 * (adjusted_month + 1) / 5) + adjusted_year
    + math.floor(adjusted_year / 4) - math.floor(adjusted_year / 100)
    + math.floor(adjusted_year / 400)) % 7
  return (weekday + 5) % 7, lengths[month]
end
local function update(event)
  if event == "left" then offset = math.max(-1200, offset - 1) end
  if event == "right" then offset = math.min(1200, offset + 1) end
end
local function view()
  local clock = hub.clock()
  local year, month = clock.year, clock.month + offset
  while month < 1 do month, year = month + 12, year - 1 end
  while month > 12 do month, year = month - 12, year + 1 end
  local first, days = month_data(year, month)
  local today = offset == 0 and clock.day or -1
  local view = {
    {text = clock.time .. " UTC", x = 15, y = 5, scale = 2},
    {text = month_names[month] .. " " .. year, x = 15, y = 32, scale = 2}
  }
  for column, name in ipairs(weekdays) do
    table.insert(view, {text = name, x = 18 + (column - 1) * 55, y = 67, width = 50})
  end
  for day = 1, days do
    local index = first + day - 1
    local label = tostring(day)
    if day == today then label = "[" .. label .. "]" end
    table.insert(view, {text = label, x = 18 + (index % 7) * 55,
      y = 94 + math.floor(index / 7) * 28, width = 52})
  end
  return view
end
return {
  interval = 1000,
  render = function(event)
    update(event)
    return view()
  end
}
