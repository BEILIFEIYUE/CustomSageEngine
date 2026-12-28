-- main.lua -- OpenCNC (R7.7): the game's interface in Red Alert 3 mode, run when the game starts (in a window, without
-- -ra3ui or -ra3apt; GameClient/RA3UI.cpp).
--
-- Out of a game (game.mode() "shell") the front end is shown (shell/shell.lua: the main menu first); while a game
-- loads its load screen (R7.7, shell/loading.lua); in a game the in-game interface (hud/tactical.lua). Once the game has ended for the local player and the end of the game
-- (hud/endgame.lua) has been shown, the game is left for the front end (game.exitGame(), as TacticalEndGameDialog's
-- OnClosed does). A game left (so, or from the pause menu) is followed by its statistics (R7.7, shell/postgame.lua: the
-- game's record of it, game.postgame()), then the main menu or the skirmish's setup again; (R7.8) a replay played back
-- is followed by the replays on file (shell/saveload.lua). A scenario's run (its Lua
-- shows what it tests) and a run without graphics are left alone.

local ui = require("ui")

local launch = game.launch()
if launch.scenario or launch.headless then
  return
end
if launch.sageGame == "cc3" or launch.sageGame == "kw" then
  return require("cnc3.main")
end

local shell = require("shell.shell")
local endgame = require("hud.endgame")

local mode = nil
local left = false	-- the game left once its end was shown
local played = false	-- (R7.7) a game was played: its statistics follow it
local replaying = false	-- (R7.8) it was a replay played back: the replays on file follow it
-- (E263 12-14) GGC_RA3_UI_MODE_LOG=1: each change of game.mode() printed; launch.startPending (not with
-- GGC_RA3_START_PENDING_OLD=1): game.mode() says "loading" from a game's request on (RA3Game::uiMode)
local MODE_LOG = launch.modeLog == true

local function check()
  local now = game.mode()
  if now == mode then
    if now == "game" and not left then
      local st = endgame.state()
      -- (R7.8: a replay goes on to its end)
      if st and st.closed and not game.replay() then
        left = true
        game.exitGame()
      end
    end
    return
  end
  if MODE_LOG then
    print(string.format("main: mode %s -> %s at %d ms (shown: %s)", tostring(mode), tostring(now), math.floor(ui.time()),
                        tostring(shell.current())))	-- (E263 12-14)
  end
  mode = now
  if now == "game" then
    left = false
    played = true
    replaying = game.replay() ~= nil
    shell.stop()
    if not ui.screen("tacticalhud") then
      ui.show("tacticalhud", nil, require("hud.tactical"))
    end
  elseif now == "loading" then
    -- (E263 12-14) a load after a game (a tutorial lesson's restart): the in-game interface of the game before goes,
    -- the new game's is made when it starts (it stayed, or not, by where the 100 ms poll fell)
    if launch.startPending then
      ui.hide("tacticalhud")
    end
    local info = game.loadInfo and game.loadInfo()
    local isNet = (info and info.network == true) or (game.lan and game.lan.isOpen and game.lan.isOpen())
    local loadScreen = isNet and "loading" or "engagingload"
    if not (shell.has(loadScreen) and shell.start(loadScreen)) then
      if not (shell.has("loading") and shell.start("loading")) then
        shell.stop()
      end
    end
  else
    ui.hide("tacticalhud")
    local cm = game.campaignMission and game.campaignMission()
    if cm and cm.wasCampaign then
      game.clearCampaignReturn()
      played, replaying = false, false
      if cm.lastWon and cm.mission < (cm.missionCount or 9) and shell.has("missionbriefing") then
        if shell.start("missionbriefing", {
          faction = cm.faction,
          mission = cm.mission + 1,
          difficulty = cm.difficulty,
          stage = "intro",
        }) then
          return
        end
      end
      if shell.has("chapterselect") and shell.start("chapterselect", { faction = cm.faction }) then
        return
      end
      if shell.has("objectivesbriefing") and shell.start("objectivesbriefing", {
        faction = cm.faction,
        mission = cm.mission,
        difficulty = cm.difficulty,
      }) then
        return
      end
    end
    -- a Commander's Challenge won: its results; left or lost: its setup again
    local challenge = game.challenge()
    if challenge.was then
      game.clearChallengeReturn()
      played, replaying = false, false
      if shell.start(challenge.won and "scenariopostgame" or "scenariosetup",
                     { scenario = challenge.uiName, faction = challenge.faction }) then
        return
      end
    end
    local tut = game.tutorial and game.tutorial()
    if tut and tut.wasTutorial then
      game.clearTutorialReturn()
      played, replaying = false, false
      if shell.has("tutorial") and shell.start("tutorial") then
        return
      end
    end
    local record = played and not replaying and game.postgame()
    local fromReplay = played and replaying
    played, replaying = false, false
    if fromReplay and shell.has("saveload") and shell.start("saveload", { mode = "load" }) then
      return
    end
    if not (record and record.over and shell.has("postgame") and shell.start("postgame")) then
      -- (R9.2) after a network game: its lobby again
      if game.lan.isOpen() and shell.has("lanlobby") then
        shell.start("lanlobby")
      else
        shell.start("main")
      end
    end
  end
end

ui.every(16, check)
check()
