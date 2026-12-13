-- Dice: tap to roll. / Würfel: tippen zum Würfeln.
local de = app.language == "de"
local value = nil

local DOTS = {
  [1] = {{0, 0}},
  [2] = {{-1, -1}, {1, 1}},
  [3] = {{-1, -1}, {0, 0}, {1, 1}},
  [4] = {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}},
  [5] = {{-1, -1}, {1, -1}, {0, 0}, {-1, 1}, {1, 1}},
  [6] = {{-1, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {1, 1}},
}

local function draw()
  screen.clear("#1e2652")
  if not value then
    screen.text(de and "Tippen zum Würfeln" or "Tap to roll", 233, 233, {size = "title"})
    return
  end
  screen.rect(133, 133, 200, 200, "#eef1fb", 32)
  for _, d in ipairs(DOTS[value]) do
    screen.circle(233 + d[1] * 56, 233 + d[2] * 56, 20, "#141a3a")
  end
  screen.text(de and "Nochmal tippen" or "Tap again", 233, 380, {size = "small", color = "#9aa3c7"})
end

function on_start() draw() end

function on_tap(x, y)
  value = math.random(1, 6)
  draw()
end
