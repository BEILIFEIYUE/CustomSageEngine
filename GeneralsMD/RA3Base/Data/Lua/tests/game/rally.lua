-- tests/game/rally.lua -- CustomSageEngine (R10.11): a production building's rally point with the real mouse (ui.input.win32, as
-- tests/game/mouse.lua clicks), as the scenario tools/ra3/scenarios/rally.txt sets it up (windowed, the frame rate
-- limited): the local player's barracks and power plant.
--   1. a left click on the barracks selects it;
--   2. a right click on open ground sets its rally point there (the user's issue 14: the game crashed);
--   3. a peacekeeper made there goes to it.
-- What it checks goes to scenario.expect.

local ui = require("ui")

local HOLD = 4			-- frames a button is held down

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

local function selected(id)
  for _, s in ipairs(game.selection()) do
    if s == id then
      return true
    end
  end
  return false
end

local rally = nil   -- where the rally point was set (the ground under the right click)

frames[1] = function()
  if not ui.screen("tacticalhud") then
    ui.show("tacticalhud", nil, require("hud.tactical"))
  end
end

frames[3] = function()
  local b = unit("rax")
  if b then
    game.lookAt(b.x, b.y)
  end
end

click(10, "the barracks", function()
  local b = unit("rax")
  if b then
    return game.toScreen(b.x, b.y, b.z + 20)
  end
end)

frames[20] = function()
  local b = unit("rax")
  scenario.expect(b ~= nil and selected(b.id), "a left click selects the barracks")
end

click(22, "open ground by the barracks", function()
  local b = unit("rax")
  if b then
    local x, y = game.toScreen(b.x + 220, b.y - 120, b.z)
    local at = x and game.pick(x, y)
    rally = at and at.x and { x = at.x, y = at.y } or nil
    return x, y
  end
end, true)

frames[60] = function()
  scenario.expect(unit("rax") ~= nil, "after the right click the game goes on (no crash), the barracks there")
  local b = unit("rax")
  if b then
    game.produce(b.id, "AlliedAntiInfantryInfantry")
  end
end

frames[700] = function()
  local best = nil
  for _, id in ipairs(game.objects { owner = game.localPlayer() }) do
    local o = game.object(id)
    if o and o.template == "AlliedAntiInfantryInfantry" and rally then
      local d = math.sqrt((o.x - rally.x) ^ 2 + (o.y - rally.y) ^ 2)
      best = best and math.min(best, d) or d
    end
  end
  scenario.log("the peacekeeper " .. (best and string.format("%.0f from the rally point", best) or "not there"))
  scenario.expect(best ~= nil and best < 80, "the peacekeeper made there goes to the rally point")
end

return frames
