-- hud/showpause.lua -- CustomSageEngine (R7.6): shows the in-game interface with its pause menu open (-ra3ui hud/showpause), for
-- pictures of it.
local ui = require("ui")
local shown, why = ui.show("tacticalhud", nil, require("hud.tactical"))
if not shown then
  print("hud/showpause: " .. tostring(why))
end
-- (once the game is on: the menu stops it)
local opened = false
ui.every(500, function()
  if not opened and game.inGame() and game.frame() > 30 then
    opened = require("hud.pausemenu").open()
  end
end)
