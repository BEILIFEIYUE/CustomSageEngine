-- tests/window/frontend.lua -- CustomSageEngine (R10.7): pictures of the front end to hold against Red Alert 3's own, in a
-- window:
--
--   customsageengine.exe ... -win -xres 2048 -yres 1152 -ra3ui tests/window/frontend     (VK8_DUMP_DIR: where they go)
--
-- the main menu (fe_menu), the campaign's heading opened (fe_campaign), the skirmish's setup (fe_skirmish) and the
-- settings, graphics tab (fe_options). Nothing is changed or saved; then it quits. The log has "[ra3lua] frontend: ..."
-- lines.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")

local function say(fmt, ...)
  print("frontend: " .. string.format(fmt, ...))
end

ui.after(4000, function()
  game.snapshot("fe_menu")
end)
ui.after(4500, function()
  local menu = mainmenu.menu()
  if menu then
    menu:open(2)
  end
  say("campaign heading %s", tostring(menu and menu:isOpen(2)))
end)
ui.after(6000, function()
  game.snapshot("fe_campaign")
  say("to the skirmish: %s", tostring(shell.go("skirmish")))
end)
ui.after(10000, function()
  game.snapshot("fe_skirmish")
  say("to the settings: %s", tostring(shell.go("options")))
end)
ui.after(14000, function()
  game.snapshot("fe_options")
end)
ui.after(15000, function()
  game.cancelOptions()
  ui.quit()
end)
