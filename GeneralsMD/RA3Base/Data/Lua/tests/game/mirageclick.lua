-- tests/game/mirageclick.lua -- CustomSageEngine (R10.14): a Mirage tank disguised as a tree, selected by its own player with
-- the real mouse (ui.input.win32, as tests/game/mouse.lua clicks), as the scenario tools/ra3/scenarios/mirageclick.txt
-- sets it up (windowed, the frame rate limited). The user's issue 25: once it was a tree a click did not select it.
--   1. before: nothing selected;
--   2. a left click on the tree it has become: it is selected (and stays disguised: the scenario's expect).
-- What it checks goes to scenario.expect.

local ui = require("ui")

local HOLD = 4

local frames = {}

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function selected(o)
  for _, s in ipairs(game.selection()) do
    if o and s == o.id then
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

frames[12] = function()
  local m = unit("mt")
  if m then
    game.lookAt(m.x + 60, m.y)
  end
end

local x, y = nil, nil
frames[100] = function()
  local m = unit("mt")
  scenario.expect(m ~= nil and not selected(m), "before the click: the Mirage tank is not selected")
  if m then
    x, y = game.toScreen(m.x, m.y, m.z + 10)
  end
  if not x then
    scenario.expect(false, "the Mirage tank is not in the view")
    return
  end
  local at = game.pick(x, y)
  scenario.log(string.format("the tree: a left click at %d, %d (picked there: %s)", x, y,
    at.object and game.object(at.object).template or "nothing"))
  ui.input.win32("move", x, y)
  ui.input.win32("leftDown", x, y)
end

frames[100 + HOLD] = function()
  if x then
    ui.input.win32("move", x + 2, y + 1)
    ui.input.win32("leftUp", x + 2, y + 1)
  end
end

frames[140] = function()
  local m = unit("mt")
  scenario.expect(selected(m), "a left click on the tree it has become selects the Mirage tank")
end

return frames
