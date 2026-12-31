-- tests/shell/e263_restart.lua -- CustomSageEngine (E263 12-14): a tutorial lesson's restart (the pause menu's RESTART) goes from the
-- game to its load screen and to the game again; the front end (the main menu, the statistics, the tutorial's menu) is not
-- shown in between. In a window:
--
--   customsageengine.exe ... -win -xres 1280 -yres 720 -ra3ui tests/shell/e263_restart
--
-- The restart is done ROUNDS times (the gap the 100 ms poll could fall in was a frame or two). With
-- CSE_RA3_START_PENDING_OLD=1 what was shown is printed, not judged. The log has "[ra3lua] e263r: ..." lines,
-- "e263r: N passed, M failed" at the end.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local pausemenu = require("hud.pausemenu")
local launch = game.launch()

local ROUNDS = 6
local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("e263r: " .. (ok and "PASS " or "FAIL ") .. text)
  return ok
end

local watching = false
local seen = {}
ui.every(0, function()
  local now = shell.current()
  if watching and now and not seen[now] then
    seen[now] = true
    print("e263r: shown during the restart: " .. now)
  end
end)

local started, round, asked, left = false, 0, false, false
local steps = {
  { "lesson 1 starts: the game, its interface", 90000, function()
      if not started then
        local ok, why = game.startTutorial(1)
        started = true
        if not ok then
          error("game.startTutorial: " .. tostring(why))
        end
        return false
      end
      return game.mode() == "game" and ui.screen("tacticalhud") ~= nil and shell.current() == nil
    end },
}
for r = 1, ROUNDS do
  steps[#steps + 1] = { "restart " .. r .. ": the game again", 90000, function()
      if round ~= r then
        round, asked, left = r, false, false
        seen = {}
      end
      if not asked then
        watching = true
        local ok, why = game.restartTutorial()
        asked = true
        if not ok then
          error("game.restartTutorial: " .. tostring(why))
        end
        return false
      end
      if not left then
        left = game.mode() ~= "game"
        return false
      end
      if game.mode() == "game" and ui.screen("tacticalhud") ~= nil and shell.current() == nil then
        watching = false
        return true
      end
      return false
    end }
  steps[#steps + 1] = { "restart " .. r .. ": no main menu, statistics or tutorial menu in between", 1000, function()
      if not launch.startPending then
        print("e263r: (CSE_RA3_START_PENDING_OLD=1: not judged)")
        return true
      end
      return not seen.main and not seen.postgame and not seen.tutorial
    end }
end

local current, waited = 1, 0
local id
id = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(id)
    print(string.format("e263r: %d passed, %d failed", passed, failed))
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
