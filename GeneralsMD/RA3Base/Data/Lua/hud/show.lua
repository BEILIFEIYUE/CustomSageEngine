-- hud/show.lua -- CustomSageEngine (R7.6): shows the in-game interface (-ra3ui hud/show), while it is being built.
local ui = require("ui")
local shown, why = ui.show("tacticalhud", nil, require("hud.tactical"))
if not shown then
  print("hud/show: " .. tostring(why))
end
