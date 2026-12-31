-- tests/game/battle.lua -- CustomSageEngine (R7.8 (4)): the in-game interface during the frame rate's test
-- (tools/ra3/scenarios/battle12.txt, windowed): the interface shown as in a game (hud/tactical.lua: the command bar, the
-- radar, the power meter, the selection panel), the local player's tanks selected with a box (the view goes to them
-- for it, then back to the middle; the selection panel shows them), so that its drawing is measured with the rest.
-- Nothing is checked; the scenario ends the game.

local ui = require("ui")

local frames = {}

frames[1] = function()
  if not ui.screen("tacticalhud") then
    ui.show("tacticalhud", nil, require("hud.tactical"))
  end
end

-- the local player's tanks (the squad p1t, 10 of them), selected with a box around them, as the player does (they
-- stand still until frame 30)
local function tanks()
  local list = {}
  for k = 1, 10 do
    local id = scenario.unit("p1t#" .. k)
    local o = id and game.object(id)
    if o then
      list[#list + 1] = o
    end
  end
  return list
end

frames[3] = function()
  local t = tanks()
  if t[1] then
    game.lookAt(t[1].x, t[1].y)
  end
end

frames[10] = function()
  local x0, y0, x1, y1 = 1e9, 1e9, -1e9, -1e9
  for _, o in ipairs(tanks()) do
    local sx, sy = game.toScreen(o.x, o.y, o.z)
    if sx then
      x0, y0, x1, y1 = math.min(x0, sx), math.min(y0, sy), math.max(x1, sx), math.max(y1, sy)
    end
  end
  if x0 < x1 then
    ui.input.gameDrag(x0 - 40, y0 - 50, x1 + 40, y1 + 30)
  end
end

frames[20] = function()
  scenario.log(string.format("%d tanks selected", #game.selection()))
  ui.input.move(10, 10)
  game.lookAt(3100, 2650)
end

return frames
