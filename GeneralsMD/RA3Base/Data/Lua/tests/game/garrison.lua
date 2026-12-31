-- tests/game/garrison.lua -- CustomSageEngine (R10.11): a civilian house garrisoned with the real mouse (ui.input.win32, as
-- tests/game/mouse.lua clicks), as the scenario tools/ra3/scenarios/garrisonmouse.txt sets it up (windowed, the frame
-- rate limited): a peacekeeper by the map's bungalow.
--   1. a left click on the peacekeeper selects it;
--   2. a right click on the house: it gets in (the user's issue 15: the game crashed), the house is the local
--      player's;
--   3. a left click on the house selects it.
-- What it checks goes to scenario.expect.

local ui = require("ui")

local HOLD = 4

local frames = {}

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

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

frames[1] = function()
  if not ui.screen("tacticalhud") then
    ui.show("tacticalhud", nil, require("hud.tactical"))
  end
end

frames[12] = function()
  local p = unit("p1")
  if p then
    game.lookAt(p.x + 75, p.y)
  end
end

click(20, "the peacekeeper", function()
  local p = unit("p1")
  if p then
    return game.toScreen(p.x, p.y, p.z + 8)
  end
end)

frames[30] = function()
  local p = unit("p1")
  local sel = false
  for _, s in ipairs(game.selection()) do
    sel = sel or (p and s == p.id)
  end
  scenario.expect(sel, "a left click selects the peacekeeper")
end

click(32, "the house", function()
  local h = unit("hs")
  if h then
    return game.toScreen(h.x, h.y, h.z + 25)
  end
end, true)

frames[300] = function()
  local h = unit("hs")
  scenario.log("the house: " .. tostring(h and h.contained) .. " inside, owner " .. tostring(h and h.owner))
  scenario.expect(h ~= nil and h.contained == 1 and h.owner == game.localPlayer(),
                  "a right click on the house: the peacekeeper gets in, the house is the local player's")
end

-- 3. the house selected (its contents drawn by Drawable::drawContained: what crashed)
click(310, "the garrisoned house", function()
  local h = unit("hs")
  if h then
    return game.toScreen(h.x, h.y, h.z + 25)
  end
end)

frames[340] = function()
  local h = unit("hs")
  local sel = false
  for _, s in ipairs(game.selection()) do
    sel = sel or (h and s == h.id)
  end
  scenario.expect(sel, "a left click selects the garrisoned house (the game goes on)")
end

return frames
