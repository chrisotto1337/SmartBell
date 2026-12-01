-- Sleep countdown: how long until the alarm rings, with a sheep for every hour.
-- Schlaf-Countdown: Wie lange bis zum Wecker, ein Schaf pro Stunde.
local de = app.language == "de"

local function sheep(x, y)
  screen.circle(x, y, 22, "#eef1fb")
  screen.circle(x + 20, y - 8, 11, "#2b1a00")
  screen.line(x - 10, y + 18, x - 10, y + 32, "#2b1a00", 4)
  screen.line(x + 10, y + 18, x + 10, y + 32, "#2b1a00", 4)
end

function on_tick()
  screen.clear("#141a3a")
  local minutes = clock.next_alarm()
  if not minutes then
    screen.text(de and "Kein Wecker gestellt" or "No alarm set", 233, 233, {size = "title"})
    return
  end
  local h, m = minutes // 60, minutes % 60
  screen.text(de and "Noch" or "Still", 233, 110, {color = "#9aa3c7"})
  screen.text(string.format("%d:%02d", h, m), 233, 190, {size = "big", color = "#ffb547"})
  screen.text(de and "zum Schlafen" or "to sleep", 233, 260, {color = "#9aa3c7"})
  local count = math.min(h, 5)
  local start = 233 - (count - 1) * 32
  for i = 0, count - 1 do sheep(start + i * 64, 340) end
end
