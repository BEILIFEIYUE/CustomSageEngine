-- tests/game/counters.lua -- the scripts' countdowns and counters on the interface (hud.tutorial: main.timerSurface), as
-- tools/ra3/scenarios/script_counters.txt runs it, windowed: that the surface is there and draws them; with VK8_DUMP_DIR
-- set a picture, script_counters.bmp.
local ui = require("ui")
local frames = {}

frames[1] = function()
  if not ui.screen("tacticalhud") then
    ui.show("tacticalhud", nil, require("hud.tactical"))
  end
end

frames[60] = function()
  local screen = ui.screen("tacticalhud")
  local surface = screen and screen:find("main.timerSurface")
  scenario.expect(surface ~= nil and surface.surface == "counters", "counters: the surface")
end

frames[70] = function()
  game.snapshot("script_counters")
end

return frames
