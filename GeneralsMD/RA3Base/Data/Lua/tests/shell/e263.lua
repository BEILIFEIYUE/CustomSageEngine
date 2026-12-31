-- tests/shell/e263.lua -- CustomSageEngine (E263 12-14): a game of the command line never shows the front end before it starts; Esc
-- held does not shut the pause menu it opened. In a window:
--
--   customsageengine.exe ... -win -xres 1280 -yres 720 -ra3skirmish map_mp_2_feasel1 -ra3ui tests/shell/e263
--
-- With CSE_RA3_START_PENDING_OLD=1 / CSE_RA3_ESC_PAUSE_OLD=1 the steps of the new way are not judged (the HEAD's: the main
-- menu is shown first; the key's repeat shuts the menu). The log has "[ra3lua] e263: ..." lines, "e263: N passed, M failed"
-- at the end.

local ui = require("ui")
local launch = game.launch()
local seen = {}	-- what the front end showed before the game
local watch = ui.every(0, function()
  local now = require("shell.shell").current()
  if game.mode() ~= "game" and now and not seen[now] then
    seen[now] = true
    print("e263: before the game: " .. now)
  end
end)
require("main")
local shell = require("shell.shell")
local pausemenu = require("hud.pausemenu")

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("e263: " .. (ok and "PASS " or "FAIL ") .. text)
  return ok
end

local steps = {
  { "the game: the in-game interface shown by itself", 60000, function()
      return game.mode() == "game" and ui.screen("tacticalhud") ~= nil and shell.current() == nil
    end },
  { "before it: no main menu, no statistics (only a load screen)", 1000, function()
      ui.cancel(watch)
      if not launch.startPending then
        print("e263: (CSE_RA3_START_PENDING_OLD=1: not judged)")
        return true
      end
      return not seen.main and not seen.postgame and not seen.skirmish
    end },
  { "Esc: the pause menu", 5000, function()
      if not pausemenu.isOpen() then
        ui.input.key("ESC", true)
        return false
      end
      return true
    end },
  { "Esc held (the key's repeat): the pause menu stays", 1000, function()
      ui.input.key("ESC", true, true)
      ui.input.key("ESC", true, true)
      if launch.escPauseOld then
        print("e263: (CSE_RA3_ESC_PAUSE_OLD=1: not judged)")
        if not pausemenu.isOpen() then
          pausemenu.open()
        end
        return true
      end
      return pausemenu.isOpen()
    end },
  { "Esc let go and pressed again: the pause menu shut", 5000, function()
      if pausemenu.isOpen() then
        ui.input.key("ESC", false)
        ui.input.key("ESC", true)
        ui.input.key("ESC", false)
        return false
      end
      return true
    end },
}

local current, waited = 1, 0
local id
id = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(id)
    print(string.format("e263: %d passed, %d failed", passed, failed))
    ui.quit()
    return
  end
  waited = waited + 100
  local ok, done = pcall(st[3])
  if not ok or done or waited > st[2] then
    expect(ok and done, st[1] .. (ok and "" or (": " .. tostring(done))))
    current, waited = current + 1, 0
  end
end)
