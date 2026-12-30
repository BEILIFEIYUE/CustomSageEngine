-- cnc3/main.lua -- Top-level UI mode router for C&C3: Tiberium Wars ("cc3") and Kane's Wrath ("kw").

local ui = require("ui")
local shell = require("cnc3.shell")

local launch = game.launch()
local MODE_LOG = launch.modeLog == true

local mode = nil
local left = false
local played = false
local replaying = false

local okEndgame, endgame = pcall(require, "hud.endgame")

local fallbackInGameController = {
  onKey = function(_, key, down)
    if down and (key == "ESC" or key == "ESCAPE") then
      game.exitGame()
      return true
    end
    return false
  end,
}

local function check()
  local now = game.mode()
  if now == mode then
    if now == "game" and not left and okEndgame and endgame and endgame.state then
      local st = endgame.state()
      if st and st.closed and not game.replay() then
        left = true
        game.exitGame()
      end
    end
    return
  end

  if MODE_LOG then
    print(string.format("cnc3.main: mode %s -> %s at %d ms (shown: %s)",
      tostring(mode), tostring(now), math.floor(ui.time()), tostring(shell.current())))
  end

  mode = now
  if now == "game" then
    left = false
    played = true
    replaying = game.replay() ~= nil
    shell.stop()
    local isKwStrategic = game.kwMeta and game.kwMeta.isStrategic and game.kwMeta.isStrategic()
    if isKwStrategic then
      ui.hide("tacticalhud")
      if not ui.screen("metagamehud") then
        local okMg, mgHud = pcall(require, "cnc3.kw_metagame_hud")
        if okMg and mgHud then
          ui.show("metagamehud", nil, mgHud)
        else
          print("cnc3.main: failed to load cnc3.kw_metagame_hud: " .. tostring(mgHud))
        end
      end
    else
      ui.hide("metagamehud")
      if not ui.screen("tacticalhud") then
        local useCc3Hud = not game.ruleSwitch or game.ruleSwitch("GGC_CC3_TACTICAL_HUD_OLD")
        local hudModule = useCc3Hud and "cnc3.tactical" or "hud.tactical"
        local okHud, tactical = pcall(require, hudModule)
        if okHud and tactical then
          ui.show("tacticalhud", nil, tactical)
        else
          print("cnc3.main: failed to load " .. hudModule .. ": " .. tostring(tactical))
        end
      end
    end
    if not ui.screen("tacticalhud") and not ui.screen("metagamehud") and ui.screen("notificationpopup") == nil then
      -- Ensure ESC can always return to shell if tacticalhud manifest is absent
      ui.show("notificationpopup", nil, fallbackInGameController)
      local np = ui.screen("notificationpopup")
      if np then
        np.visible = false
      end
    end
  elseif now == "loading" then
    if launch.startPending then
      for _, modalName in ipairs({ "tacticalobjectivesdialog", "inteldatabase", "tacticalpausedialog", "tacticalplayerstatusdialog", "options" }) do
        if ui.screen(modalName) then
          ui.hide(modalName)
        end
      end
      ui.hide("tacticalhud")
      ui.hide("metagamehud")
    end
    local info = game.loadInfo and game.loadInfo() or {}
    local cm = game.campaignMission and game.campaignMission() or nil
    local isCampaign = (cm and (cm.active or cm.wasCampaign)) or (info and info.campaign == true)
    local loadScreen = isCampaign and "loadscreencampaign" or "loadscreen"
    if not (shell.has(loadScreen) and shell.start(loadScreen)) then
      if not (shell.has("loadscreenimage") and shell.start("loadscreenimage")) then
        shell.stop()
      end
    end
  else
    for _, modalName in ipairs({ "tacticalobjectivesdialog", "inteldatabase", "tacticalpausedialog", "tacticalplayerstatusdialog" }) do
      if ui.screen(modalName) then
        ui.hide(modalName)
      end
    end
    ui.hide("tacticalhud")
    ui.hide("metagamehud")
    if ui.screen("notificationpopup") then
      ui.hide("notificationpopup")
    end

    local cm = game.campaignMission and game.campaignMission()
    if cm and cm.wasCampaign then
      local record = game.postgame and game.postgame() or nil
      game.clearCampaignReturn()
      played, replaying = false, false
      if cm.faction == "Tutorial" then
        shell.start("main")
        return
      end
      local widgets = require("cnc3.widgets")
      if widgets.kwCampaignUiActive and widgets.kwCampaignUiActive() then
        -- Retail KW 1.2 UIComponentCampaign (0x0046C09B) + Campaign.apt (0x3710..0x37f0):
        -- FROM_WON_GAME (5) opens MissionSummary; FROM_LOSS_GAME (6) and FROM_QUIT_GAME (7) return directly to SelectMission.
        if cm.lastWon == true and shell.has("missionsummary") and shell.start("missionsummary", {
          faction = cm.faction,
          mission = cm.mission,
          difficulty = cm.difficulty,
          won = true,
          missionCount = cm.missionCount,
          postgame = record,
          fromLiveVictory = true,
          wonLastAvailMission = (cm.wonLastAvailMission == true),
          justCompletedCampaign = (cm.justCompletedCampaign == true),
          secondaryComplete = (cm.lastSecondaryComplete == true),
          newIntelComplete = (cm.lastNewIntelComplete == true),
          missedIntelCount = tonumber(cm.lastMissedIntelCount) or 0,
          victoryMovieFiles = cm.victoryMovieFiles,
          objectives = cm.lastObjectives,
          gatheredIntel = cm.lastGatheredIntel,
        }) then
          return
        end
        if shell.has("campaign") and shell.start("campaign", {
          faction = cm.faction,
          lostGame = (cm.lastDefeated == true),
        }) then
          return
        end
      end
      if shell.has("missionsummary") and shell.start("missionsummary", {
        fromGame = true,
        faction = cm.faction,
        mission = cm.mission,
        missionId = cm.missionId,
        difficulty = cm.difficulty,
        won = cm.lastWon,
        missionCount = cm.missionCount,
        useAlternateFinale = cm.useAlternateFinale,
        lastObjectives = cm.lastObjectives,
        lastUnlockedIntel = cm.lastUnlockedIntel,
        postgame = record,
      }) then
        return
      end
      if shell.has("campaign") and shell.start("campaign", { faction = cm.faction }) then
        return
      end
    end

    local record = played and not replaying and game.postgame and game.postgame() or nil
    local fromReplay = played and replaying
    played, replaying = false, false

    if fromReplay and shell.has("saveload") and shell.start("saveload", { mode = "replays" }) then
      return
    end
    if record and record.over and shell.has("timeline") and shell.start("timeline", {
      returnTo = (game.lan and game.lan.isOpen and game.lan.isOpen()) and "lanlobby" or "skirmish",
    }) then
      return
    end
    if game.lan and game.lan.isOpen and game.lan.isOpen() and shell.has("lanlobby") then
      shell.start("lanlobby")
    else
      shell.start("main")
    end
  end
end

ui.every(16, check)
check()
