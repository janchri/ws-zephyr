-- Name: Desk Clock
return {
  interval = 1000,
  render = function(event)
    local clock = hub.clock()
    return {
      {text = "DESK CLOCK", x = 20, y = 20, scale = 2},
      {text = clock.time, x = 80, y = 110, scale = 3},
      {text = clock.date .. " UTC", x = 95, y = 155, scale = 2}
    }
  end
}
