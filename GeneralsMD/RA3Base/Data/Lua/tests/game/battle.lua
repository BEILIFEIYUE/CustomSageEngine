-- tests/game/battle.lua -- OpenCNC (R7.8 (4)): the in-game interface during the frame rate's test
-- (tools/ra3/scenarios/battle12.txt, windowed): the interface shown as in a game (hud/tactical.lua: the command bar, the
-- radar, the power meter, the selection panel), the local player's tanks selected (the selection panel shows them), so
-- that its drawing is measured with the rest. Nothing is checked; the scenario ends the game.

local ui = require("ui")

local frames = {}

frames[1] = function()
  if not ui.screen("tacticalhud") then
    ui.show("tacticalhud", nil, require("hud.tactical"))
  end
end

-- the local player's tanks (the squad p1t, 10 of them), as a box around them selects them
frames[45] = function()
  local ids = {}
  for k = 1, 10 do
    local id = scenario.unit("p1t#" .. k)
    if id then
      ids[#ids + 1] = id
    end
  end
  game.select(ids)
  scenario.log(string.format("%d tanks selected", #ids))
end

return frames
