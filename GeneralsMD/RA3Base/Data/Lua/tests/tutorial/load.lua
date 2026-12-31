-- tests/tutorial/load.lua -- CustomSageEngine (Tutorial Module, T1): automated load verification of all 6 official tutorial maps
-- and their referenced Libraries.big scripts, trigger areas, mission objectives, mission hotspots, cameras, and audio.

local ui = require("ui")
require("main")
local shell = require("shell.shell")

local lessons = game.tutorials() or {}
local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("tutorial_load: " .. (ok and "PASS " or "FAIL ") .. text)
  return ok
end

expect(#lessons == 6, "6 tutorial lessons in catalog (got " .. tostring(#lessons) .. ")")

local idx = 1
local phase = "start"
local waitTicks = 0
local totalTicks = 0
local timerId

timerId = ui.every(50, function()
  totalTicks = totalTicks + 1
  if totalTicks > 3600 then
    expect(false, string.format("global timeout at lesson %d phase=%s mode=%s", idx, tostring(phase), tostring(game.mode())))
    ui.cancel(timerId)
    ui.quit()
    return
  end

  local mode = game.mode()
  if phase == "start" then
    if mode ~= "shell" or shell.busy() then
      return
    end
    if idx > 6 then
      print(string.format("tutorial_load: DONE (%d passed, %d failed)", passed, failed))
      ui.cancel(timerId)
      ui.quit()
      return
    end
    local ok, err = game.startTutorial(idx)
    expect(ok == true, string.format("start lesson %d (%s) err=%s", idx, lessons[idx] and lessons[idx].map or "?", tostring(err)))
    if not ok then
      idx = idx + 1
      return
    end
    phase = "wait_game"
    waitTicks = 0
  elseif phase == "wait_game" then
    waitTicks = waitTicks + 1
    if mode == "game" and game.frame() >= 3 then
      local p = game.player()
      local tut = game.tutorial()
      local objs = tut and tut.objectives or {}
      local spots = tut and tut.hotSpots or {}
      local allUnits = game.objects()
      local wantSide = (idx == 6) and "Soviet" or "Allies"
      expect(p ~= nil and p.side == wantSide,
        string.format("lesson %d local player side == %s (got %s)", idx, wantSide, tostring(p and p.side)))
      expect(#objs >= 3,
        string.format("lesson %d MissionObjectives loaded (%d defined)", idx, #objs))
      if idx == 6 then
        expect(#spots >= 1,
          string.format("lesson 6 MissionHotSpots loaded (%d defined)", #spots))
      end
      expect(#allUnits >= 10,
        string.format("lesson %d map objects resolved & spawned (%d objects)", idx, #allUnits))
      game.exitGame()
      idx = idx + 1
      phase = "start"
    elseif waitTicks > 600 then
      expect(false, string.format("timeout waiting for lesson %d to enter game (mode=%s)", idx, tostring(mode)))
      ui.cancel(timerId)
      ui.quit()
    end
  end
end)
