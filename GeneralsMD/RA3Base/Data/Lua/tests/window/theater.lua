-- tests/window/theater.lua -- CustomSageEngine (R7.8 (3)): the replays' screen to look at (-ra3ui tests/window/theater): the
-- main menu, then the replays on file (shell/saveload.lua's load mode) for 10 seconds, then its save mode for 8 seconds
-- (a name typed: the field), the question of DELETE (shell/messagebox.lua) for 6 seconds, then the game ends. The log
-- has "[ra3lua] theater: ..." lines with the times.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local saveload = require("shell.saveload")
local messagebox = require("shell.messagebox")

local started = nil
local plan = {
  { at = 0, fn = function()
      shell.go("saveload", { mode = "load" })
    end },
  { at = 10, fn = function()
      shell.go("saveload", { mode = "save" })
    end },
  { at = 12, fn = function()
      local u = saveload.ui()
      if u and u.field then
        u.field:focus(true)
        for _, c in ipairs({ "M", "Y", "MINUS", "R", "E", "P", "L", "A", "Y" }) do
          ui.input.key(c, true, false, c == "M", false)
        end
      end
    end },
  { at = 18, fn = function()
      messagebox.show { title = "APT:DELETE", text = "APT:DELETEGAMECONFIRMATION", buttons = { { "APT:YES" }, { "APT:NO" } } }
    end },
  { at = 24, fn = function()
      ui.quit()
    end },
}

local seconds = 0
ui.every(1000, function()
  if not started then
    if shell.current() == "main" and not shell.busy() then
      started = 0
    else
      return
    end
  end
  for _, p in ipairs(plan) do
    if p.at == seconds then
      print(string.format("theater: %d s", seconds))
      p.fn()
    end
  end
  seconds = seconds + 1
end)
