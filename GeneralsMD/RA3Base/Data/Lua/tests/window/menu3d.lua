-- tests/window/menu3d.lua -- CustomSageEngine (R7.7): the main menu's room in 3D, as its script places it, to look at
-- (-ra3ui tests/window/menu3d): the floor, the city's wall, the statue, the hammer and sickle, the menu.

local ui = require("ui")

local screen = ui.show("feg_m_mainmenu3d", nil, {})
local function place(name, x, y, z, xrot, yrot)
  local o = screen:child(name)
  if not o then
    print("menu3d: no " .. name)
    return
  end
  o.visible = true
  o.x, o.y = x, y
  o.z = z or 0
  o.xrotation = xrot or 0
  o.yrotation = yrot or 0
end
for _, name in ipairs({ "creditMC", "comLinkPrompt", "newProfileMC", "buttonGuard", "newLoadContinueMenuUI" }) do
  local o = screen:child(name)
  if o then
    o.visible = false
  end
end
place("wallMC", 1450, 1040, 60, 0, 328)
place("floorMC", 900, 610, 0, 90, 358)
place("libertyMC", 738, 90, -230, 0, 23)
place("hammerMC", 1050, 570, 420, 352, 37)
place("mainMenuUI", 280, 160, 0, 0, 328)
