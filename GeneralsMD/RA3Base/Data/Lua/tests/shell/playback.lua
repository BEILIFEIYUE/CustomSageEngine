-- tests/shell/playback.lua -- CustomSageEngine (R7.8 (3)): a replay played back with the interface, in a window:
--
--   customsageengine.exe ... -win -xres 1280 -yres 720 -replay ocn_ra3_replay_test.rep -ra3ui tests/shell/playback
--
-- (the replay tests/shell/replay.lua keeps). The game plays the replay: game.replay() says so (its file, the frame, how
-- many it has); the in-game interface is shown, with the replay control panel (hud/replay.lua); the game goes on to the
-- replay's end, by itself (not left when the end of the game is shown); then the replays on file (shell/saveload.lua);
-- BACK: the main menu; EXIT. With CSE_CRC_LOG=1 the replay's CRCs and the game's go to stdout
-- ("crc frame N game X replay Y"). The log has "[ra3lua] playback: ..." lines, "playback: N passed, M failed".

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local saveload = require("shell.saveload")
local replay = require("hud.replay")

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("playback: " .. (ok and "PASS " or "FAIL ") .. text)
  return ok
end

local function click(obj)
  if not obj or not obj.alive then
    return false
  end
  local x0, y0, x1, y1 = obj:bounds()
  if not x0 then
    return false
  end
  local x, y = (x0 + x1) / 2, (y0 + y1) / 2
  ui.input.move(x, y)
  local h = ui.hover()
  while h and h.id ~= obj.id do
    h = h.parent
  end
  if not h then
    return false
  end
  ui.input.click(x, y)
  return true
end

local memo = {}

local steps = {
  { "the replay plays: game.replay(), the in-game interface", 120000, function()
      local r = game.replay()
      if not r then
        return false
      end
      memo.file, memo.frames = r.file, r.frames
      print(string.format("playback: %s, %d frames", r.file, r.frames))
      return game.mode() == "game" and ui.screen("tacticalhud") ~= nil and r.frames > 0 and replay.button() ~= nil
    end },
  { "it goes on to its end by itself", 300000, function()
      local r = game.replay()
      if r then
        memo.last = r.frame
        return false
      end
      print(string.format("playback: ended after frame %s of %s", tostring(memo.last), tostring(memo.frames)))
      return memo.last ~= nil and memo.frames ~= nil and memo.last >= memo.frames - 2
    end },
  { "then the replays on file; BACK: the main menu", 30000, function()
      if game.mode() ~= "shell" or shell.busy() then
        return false
      end
      if shell.current() == "saveload" then
        memo.theater = saveload.state().mode == "load"
        click(saveload.ui().back.content)
        return false
      end
      return memo.theater and shell.current() == "main" and mainmenu.menu() ~= nil
    end },
}

local current, waited = 1, 0
local id
id = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(id)
    print(string.format("playback: %d passed, %d failed", passed, failed))
    local menu = mainmenu.menu()
    if not (menu and click(menu:hitRegion(6))) then
      ui.quit()
    end
    return
  end
  waited = waited + 100
  local ok, done = pcall(st[3])
  if not ok or done or waited > st[2] then
    expect(ok and done, st[1] .. (ok and "" or (": " .. tostring(done))))
    current, waited = current + 1, 0
  end
end)
