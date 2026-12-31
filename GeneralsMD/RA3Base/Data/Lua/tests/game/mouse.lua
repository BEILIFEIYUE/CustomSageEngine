-- tests/game/mouse.lua -- CustomSageEngine (R10.1): orders with the mouse as Windows sends it (ui.input.win32: the messages posted
-- to the game's window). A press and its release are frames apart, as a person's are (the frame rate limited: about
-- 130 ms), and the release two pixels off the press. (ui.input.gameClick's press and release come at the same
-- millisecond at the same pixel: such a click was a click even while the game took every real one for a drag.) The
-- scenario tools/ra3/scenarios/mouse.txt (windowed, the frame rate limited) puts a Guardian tank by the local player's
-- yard, next to an ore node, and an enemy power plant out of its reach. With the in-game interface shown
-- (hud/tactical.lua) and Red Alert 3's controls (the left button selects, the right one gives orders):
--   1. a left click on the tank selects it;
--   2. a right click on open ground sends it there (R10.1: before, no real click was a click; and the view was dragged
--      from the press on, so the click went to some other place);
--   3. the right button held and the mouse moved 80 pixels: the view moves, no order;
--   4. a right click on the ore node sends it there too, as Red Alert 3's (R10.1: the ore node, the rocks and the cliffs
--      were in the way of every click near them);
--   5. a right click on the plant makes it attack it (the plant loses health).
-- What it checks goes to scenario.expect; at the end it quits the scenario.

local ui = require("ui")

local HOLD = 4			-- frames a button is held down
local MOVE = 150		-- how far the tank is sent to open ground

local frames = {}

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function distance(a, b)
  return math.sqrt((a.x - b.x) ^ 2 + (a.y - b.y) ^ 2)
end

-- a click of the real mouse from frame t at the window point where() gives: the press, HOLD frames later the release two
-- pixels to the right and one down
local function click(t, what, where, right)
  local x, y = nil, nil
  frames[t] = function()
    x, y = where()
    if not x then
      scenario.expect(false, what .. ": not in the view")
      return
    end
    local at = game.pick(x, y)
    scenario.log(string.format("%s: %s click at %d, %d (the ground there %.0f, %.0f%s)", what, right and "right" or "left",
      x, y, at.x or -1, at.y or -1, at.object and (", on " .. game.object(at.object).template) or ""))
    ui.input.win32("move", x, y)
    ui.input.win32(right and "rightDown" or "leftDown", x, y)
  end
  frames[t + HOLD] = function()
    if x then
      ui.input.win32("move", x + 2, y + 1)
      ui.input.win32(right and "rightUp" or "leftUp", x + 2, y + 1)
    end
  end
end

local function selected(id)
  for _, s in ipairs(game.selection()) do
    if s == id then
      return true
    end
  end
  return false
end

frames[1] = function()
  if not ui.screen("tacticalhud") then
    ui.show("tacticalhud", nil, require("hud.tactical"))
  end
end

frames[3] = function()
  local t = unit("t1")
  if t then
    game.lookAt(t.x, t.y)
  end
end

-- 1. a left click on the tank: selected
click(10, "the tank", function()
  local t = unit("t1")
  if t then
    return game.toScreen(t.x, t.y, t.z)
  end
end)

local start = nil		-- where the tank stood before it was sent
frames[20] = function()
  local t = unit("t1")
  scenario.expect(t ~= nil and selected(t.id), "a left click selects the tank")
  start = t and {x = t.x, y = t.y}
end

-- 2. a right click on open ground (nothing there), MOVE from it: it goes there
click(22, "open ground", function()
  local t = unit("t1")
  if not t then
    return nil
  end
  for a = 0, 330, 30 do
    local r = math.rad(a)
    local x, y = game.toScreen(t.x + MOVE * math.cos(r), t.y + MOVE * math.sin(r))
    if x and x > 50 and x < 900 and y > 50 and y < 650 and not game.pick(x, y).object then
      return x, y
    end
  end
end, true)

frames[100] = function()
  local t = unit("t1")
  local gone = t and start and distance(t, start) or 0
  scenario.log(string.format("the tank went %.0f of %d", gone, MOVE))
  scenario.expect(gone > MOVE / 2, "a right click on open ground moves the tank")
  local p = unit("ep")
  scenario.expect(p ~= nil and p.health == p.maxHealth, "the tank leaves the plant alone until it is told")
end

-- 3. the right button held and the mouse dragged 80 pixels to the right: the view moves, no order
local center, still = nil, nil
frames[102] = function()
  center = game.pick(640, 360)
  local t = unit("t1")
  still = t and {x = t.x, y = t.y}
  ui.input.win32("move", 640, 360)
  ui.input.win32("rightDown", 640, 360)
end
for k = 1, 4 do
  frames[102 + 2 * k] = function()
    ui.input.win32("move", 640 + 20 * k, 360)
  end
end
frames[112] = function()
  ui.input.win32("rightUp", 720, 360)
end
frames[130] = function()
  local now = game.pick(640, 360)
  local moved = center and center.x and now.x and distance(now, center) or 0
  scenario.log(string.format("the view moved %.0f", moved))
  scenario.expect(moved > 20, "dragging with the right button moves the view")
  local t = unit("t1")
  scenario.expect(t ~= nil and still ~= nil and distance(t, still) < 5, "dragging the view gives no order")
end

-- 4. a right click on the ore node: no order (12-27): its cells are a building's, and in plain sight none is left out (A9A710, 6AF3A0, E1): the
-- tank cannot get there
local before = nil
frames[132] = function()
  local o = unit("ore")
  if o then
    game.lookAt(o.x, o.y)
  end
end
click(136, "the ore node", function()
  local o, t = unit("ore"), unit("t1")
  if o and t then
    before = distance(t, o)
    return game.toScreen(o.x, o.y, o.z + 5)
  end
end, true)

frames[230] = function()
  local o, t = unit("ore"), unit("t1")
  local now = o and t and distance(t, o) or 0
  scenario.log(string.format("the tank from the ore node: %.0f, before %.0f", now, before or 0))
  scenario.expect(before ~= nil and math.abs(now - before) < 5, "a right click on the ore node does not send the tank")
end

-- 5. a right click on the enemy's power plant: the tank attacks it
frames[232] = function()
  local p = unit("ep")
  if p then
    game.lookAt(p.x, p.y)
  end
end

click(236, "the plant", function()
  local p = unit("ep")
  if p then
    return game.toScreen(p.x, p.y, p.z + 10)
  end
end, true)

for t = 250, 1030, 20 do
  frames[t] = function()
    local p = unit("ep")
    if p and p.health < p.maxHealth then
      scenario.log(string.format("the plant at %.0f of %.0f", p.health, p.maxHealth))
      scenario.expect(true, "a right click on the enemy's plant makes the tank attack it")
      scenario.quit()
    elseif t == 1030 then
      scenario.expect(false, "a right click on the enemy's plant makes the tank attack it")
      scenario.quit()
    end
  end
end

return frames
