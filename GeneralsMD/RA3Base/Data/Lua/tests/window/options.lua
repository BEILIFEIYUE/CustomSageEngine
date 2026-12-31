-- tests/window/options.lua -- CustomSageEngine (R7.7): the settings, to look at (-ra3ui tests/window/options): the screen shown
-- at once with the graphics tab, after 3 s the audio tab, after 6 s the general one; nothing is changed or saved. Then
-- the game ends. The log has "[ra3lua] options view: ..." lines.

local ui = require("ui")
local shell = require("shell.shell")
local options = require("shell.options")

local function report(what)
  local n, enabled = 0, 0
  for _, c in pairs(options.controls()) do
    n = n + 1
    if c.enabled then
      enabled = enabled + 1
    end
  end
  print(string.format("options view: %s: tab %s, %d controls (%d enabled)", what, tostring(options.panel()), n, enabled))
end

print("options view: shown " .. tostring(shell.start("options")))
ui.after(1000, function()
  report("graphics")
end)
ui.after(3000, function()
  options.tab("audio")
  report("audio")
end)
ui.after(6000, function()
  options.tab("general")
  report("general")
end)
ui.after(9000, function()
  game.cancelOptions()
  ui.quit()
end)
