-- tests/game/lookaim.lua -- CustomSageEngine (R10.15, the user's issue 19): the Cryo Satellite's radius cursor (game.aimCursor:
-- its PlayerPowerButtonTemplate's RadiusCursor Target_Allied_CryoShot3, RadiusCursorRadius 75) on the ground under the
-- mouse, over the Hammer tank h1 the scenario tools/ra3/scenarios/lookpowers.txt aims it at; the picture look_aim.

local ui = require("ui")

local frames = {}

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

frames[12] = function()
  local h = unit("h1")
  scenario.expect(game.aimCursor("RA3_SpecialPowerCryoSatelliteLvl1") == true,
    "the Cryo Satellite has a radius cursor")
  if h then
    local x, y = game.toScreen(h.x, h.y, h.z)
    if x then
      ui.input.win32("move", x, y)
    end
  end
end

frames[16] = function()
  game.snapshot("look_aim")
end

frames[18] = function()
  scenario.expect(game.aimCursor() == false, "the radius cursor taken away")
end

return frames
