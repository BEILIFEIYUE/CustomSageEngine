-- tests/window/smoke.lua -- CustomSageEngine (R7.4): the interface in a window, from start to a clean end:
--
--   customsageengine.exe ... -win -xres 1280 -yres 720 -ra3ui tests/window/smoke
--
-- shows the standard button with the game's "Credits" string on it, clicks it with the script's own mouse after 2 s
-- (it goes to its down state and plays the click sound), then quits after 4 s. The log has "[ra3lua] smoke: ...".
-- (-ra3luatest runs only the scripts directly in Data/Lua/tests: this one is for windowed runs.)

local ui = require("ui")

local screen = assert(ui.show("std_mousebutton"))
local button = assert(screen:attach("buttonContentSymbol", "button"))
button.x = 120
button.y = 100
local label = button:find("labelMC.labelTF")
label.text = ui.string("$ST_CREDITS_MENU") or "Credits"

local clicks = 0
button:on("enter", function() button:gotoAndStop("roll over") end)
button:on("leave", function() button:gotoAndStop("default") end)
button:on("click", function()
  clicks = clicks + 1
  ui.sound("GuiShellStandardButtonClick")
  button:gotoAndPlay("_downState")
end)

ui.after(2000, function()
  local x0, y0, x1, y1 = button:bounds()
  local used = ui.input.click((x0 + x1) / 2, (y0 + y1) / 2)
  print(string.format("smoke: clicked at %.0f,%.0f (taken %s), clicks %d, frame %d", (x0 + x1) / 2, (y0 + y1) / 2,
    tostring(used), clicks, button.frame))
end)

ui.after(4000, function()
  print(string.format("smoke: done, clicks %d, frame %d, label \"%s\"", clicks, button.frame, label.text))
  ui.quit()
end)
