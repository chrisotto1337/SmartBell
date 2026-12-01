-- Toothbrush timer: two minutes, each quarter of the mouth 30 seconds.
-- Zähneputz-Timer: zwei Minuten, jede Ecke 30 Sekunden.
local de = app.language == "de"
local started = nil
local elapsed = 0
local PARTS_DE = {"Oben links", "Oben rechts", "Unten rechts", "Unten links"}
local PARTS_EN = {"Top left", "Top right", "Bottom right", "Bottom left"}

local function draw()
  screen.clear("#062a3d")
  if not started then
    screen.text(de and "Zähne putzen" or "Brush teeth", 233, 190, {size = "title"})
    screen.text(de and "Tippen zum Starten" or "Tap to start", 233, 260, {color = "#8cc4d8"})
    return
  end
  local left = math.max(0, 120 - elapsed)
  if left == 0 then
    screen.text(de and "Super gemacht!" or "Well done!", 233, 233, {size = "title", color = "#5ee6d0"})
    return
  end
  -- progress ring made of 24 dots
  for i = 0, 23 do
    local a = i / 24 * 2 * math.pi
    local done = i < (elapsed / 120) * 24
    screen.circle(233 + math.floor(math.sin(a) * 190), 233 - math.floor(math.cos(a) * 190), 10,
      done and "#5ee6d0" or "#0c3c55")
  end
  local part = math.min(4, elapsed // 30 + 1)
  screen.text((de and PARTS_DE or PARTS_EN)[part], 233, 180, {size = "title"})
  screen.text(string.format("%d:%02d", left // 60, left % 60), 233, 270, {size = "big", color = "#e0f7ff"})
end

function on_start() draw() end

function on_tap()
  if not started or elapsed >= 120 then
    started = clock.now()
    elapsed = 0
    draw()
  end
end

function on_tick()
  if started then
    local t = clock.now()
    local now = t.hour * 3600 + t.minute * 60 + t.second
    local begin = started.hour * 3600 + started.minute * 60 + started.second
    elapsed = (now - begin) % 86400
    draw()
  end
end
