-- tests/challenge/commander.lua -- what a computer commander says of a skirmish (GameClient/RA3Commander.h): his greeting, and what he
-- says once he is beaten, or has beaten the player (CAMPAIGN_FRAMES=1). Uprising: the Commander's Challenge CAMPAIGN_MISSION
-- (default 1); Red Alert 3: a skirmish. At the game's own speed: the announcer and the films take their time. An installation without
-- the films (Data\Movies\*.vp6) says so: then only that the film was asked for is checked.
--   customsageengine.exe ... -raugame <Uprising dir> -win -ra3ui tests/challenge/commander

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local endgame = require("hud.endgame")
local uprising = game.uprisingMode() == "pure"
local launch = game.launch()
local lose = launch.testFrames == 1
local passed, failed = 0, 0
local function expect(ok, text)
  if ok then passed = passed + 1 else failed = failed + 1 end
  print("commander: " .. (ok and "PASS " or "FAIL ") .. text)
end

local phase, greeting, ended, timer = "start", nil, 0, nil
local shown, subtitles = false, false
local function film() return (game.tutorial() or {}).radarMovie or "" end

timer = ui.every(50, function()
  if phase == "start" then
    if game.mode() ~= "shell" or shell.current() ~= "main" or shell.busy() then return end
    local ok, why
    if uprising then
      local number = launch.testMission or 1
      for _, sc in ipairs(game.scenarioCatalog().scenarios) do
        if sc.number == number then ok, why = game.startChallenge(sc.uiName, "Soviet") end
      end
    else
      local side = {}
      for _, f in ipairs(game.factions()) do if f.side then side[f.side] = f.template end end
      ok, why = game.startSkirmish{ map = "map_mp_2_feasel1", money = 10000, slots = {
        { state = "player", faction = side.Soviet, team = 0, position = 0 },
        { state = "medium", faction = side.Allies, team = 1, position = 1 } } }
    end
    expect(ok == true, "starts " .. tostring(why or ""))
    phase = "greeting"
  elseif game.mode() ~= "game" then
    return
  elseif phase == "greeting" then
    if film() ~= "" and not greeting then
      greeting = film()
      shown = game.tutorial().radarMoviePlaying
      print(string.format("commander: greets with %s at frame %d, %s", greeting, game.frame(), shown and "shown" or "no such film here"))
    end
    if (game.tutorial().subtitle or "") ~= "" then subtitles = true end
    if game.frame() < (shown and 60 or 180) or game.tutorial().radarMoviePlaying then return end
    if uprising then
      expect(greeting ~= nil, "a greeting")
      expect(shown or subtitles, "it is shown, or at least its subtitles")
    else
      -- (Red Alert 3's commanders greet their allies only)
      expect(greeting == nil, "an enemy does not greet")
    end
    local me = game.player().index
    for _, p in ipairs(game.players()) do
      if not p.human and not p.defeated then
        if lose then game.testDestroy(me, p.index) break end
        game.testDestroy(p.index, me)
      end
    end
    phase = "over"
  elseif phase == "over" and game.result() then
    if ended == 0 then ended = game.frame() end
    if not endgame.state() and game.frame() < ended + 900 then return end
    ui.cancel(timer)
    expect(game.result() == (lose and "defeat" or "victory"), "the result: " .. game.result())
    print(string.format("commander: last film %s; the end screen %d frames after the end", film(), game.frame() - ended))
    expect(film() ~= greeting, "his last word")
    expect(endgame.state() ~= nil, "the end screen comes")
    print(string.format("commander: DONE (%d passed, %d failed)", passed, failed))
    ui.quit()
  end
end)
