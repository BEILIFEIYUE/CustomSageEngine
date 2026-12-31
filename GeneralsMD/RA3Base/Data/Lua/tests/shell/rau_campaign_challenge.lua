-- tests/shell/rau_campaign_challenge.lua -- CustomSageEngine: End-to-end UI verification for Pure RAU Campaign
-- (Recap Video + 4 Factions: Soviet / Allies / Japan / Yuriko) and 50-Mission Commander's Challenge:
--
--   customsageengine.exe ... -raugame <RAU dir> -win -xres 1280 -yres 720 -ra3ui tests/shell/rau_campaign_challenge

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local factionmenu = require("shell.factionmenu")
local chapterselect = require("shell.chapterselect")
local objectivesbriefing = require("shell.objectivesbriefing")
local engagingload = require("shell.engagingload")
local saveload = require("shell.saveload")
local scenariomap = require("shell.scenariomap")
local scenariosetup = require("shell.scenariosetup")
local scenariounlocks = require("shell.scenariounlocks")
local scenariopostgame = require("shell.scenariopostgame")
local scenariocomplete = require("shell.scenariocomplete")

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("rau_camp_chal: " .. (ok and "PASS " or "FAIL ") .. text)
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
  ui.input.click(x, y)
  return true
end

local function resetTestProfile()
  game.addProfile("Player", true)
  game.setCurrentProfile("Player", true)
  for _, sv in ipairs(game.campaignSaves(true)) do
    game.deleteCampaignSave(sv.id, true)
  end
  game.setCampaignState({
    faction = "Soviet",
    mission = 1,
    difficulty = "medium",
    hasContinue = false,
  }, true)
  if game.resetScenarioState then
    game.resetScenarioState(false, true)
  end
end

resetTestProfile()

local memo = {}

local steps = {
  { "RAU 4-faction Campaign & 50-mission Challenge XML catalogs parsed", 10000, function()
      expect(game.uprisingMode() == "pure", "game.uprisingMode() == 'pure'")
      local camps = game.campaigns()
      if type(camps) ~= "table" or #camps ~= 4 then
        return false
      end
      expect(camps[1].faction == "Soviet" and #camps[1].missions == 4 and camps[1].forceSinglePlayer,
             "Soviet campaign has 4 single-player missions")
      expect(camps[2].faction == "Allies" and #camps[2].missions == 3 and camps[2].forceSinglePlayer,
             "Allies campaign has 3 single-player missions")
      expect(camps[3].faction == "Japan" and #camps[3].missions == 3 and camps[3].forceSinglePlayer,
             "Empire campaign has 3 single-player missions")
      expect(camps[4].faction == "Yuriko" and #camps[4].missions == 3 and camps[4].forceSinglePlayer,
             "Yuriko campaign has 3 single-player missions")
      local cat = game.scenarioCatalog()
      expect(cat and #cat.scenarios == 50 and #cat.units == 75 and cat.maxRedAlertDeposit == 50000,
             string.format("ScenarioManagerData parsed: %d scenarios, %d unlockable units",
                           #(cat and cat.scenarios or {}), #(cat and cat.units or {})))
      local st = game.scenarioState()
      expect(st and #st.unlockedUnits == 25 and st.completedCount == 0,
             "Initial challenge state has 25 starter units and 0 completed scenarios (" .. tostring(st and #st.unlockedUnits) .. ")")
      return true
    end },

  { "Main Menu CAMPAIGN accordion & Recap Video (recapfs.vp6 from ChineseTMovies.big)", 15000, function()
      local menu = mainmenu.menu()
      if shell.current() ~= "main" or shell.busy() or not menu then
        return false
      end
      if not memo.openedCamp then
        memo.openedCamp = click(menu:hitRegion(2))
        return false
      end
      if not menu:isOpen(2) or not menu:item(2, 1).visible then
        return false
      end
      if not memo.startedRecap then
        local items = menu.cats[2].items
        expect(items[1].enabled and items[2].enabled and items[3].enabled and not items[4].enabled and items[5].enabled,
               "Recap, New, Load, Chapters enabled; Continue initially disabled")
        memo.startedRecap = true
        local ok = mainmenu.playRecap()
        local mv = game.movie and game.movie()
        expect(ok and mainmenu.recapPlaying() and mv ~= nil and mv.playing == true,
               "Recap Video (recapfs.vp6) started playing from Big archive")
        memo.recapStartMs = ui.time()
        return false
      end
      if ui.time() - memo.recapStartMs < 350 then
        return false
      end
      expect(mainmenu.stopRecap() and not mainmenu.recapPlaying(), "Recap Video stops cleanly and restores 3D main menu")
      return true
    end },

  { "New Campaign -> 4-Faction Select (Soviet, Allies, Japan, Yuriko) -> Yuriko Objectives Briefing", 15000, function()
      if not memo.navFaction then
        local menu = mainmenu.menu()
        memo.navFaction = click(menu and menu:hitRegion(2, 2))
        return false
      end
      if shell.current() ~= "factionmenu" or shell.busy() then
        return false
      end
      local fui = factionmenu.ui()
      expect(fui and #fui.radios == 4, "fes_m_factionmenu has 4 faction cards in Uprising")
      expect(factionmenu.selectFaction("Yuriko") and factionmenu.state().faction == "Yuriko"
             and #(factionmenu.state().description or "") > 10,
             "Selecting Yuriko card updates localized Yuriko campaign description")
      expect(factionmenu.play(), "factionmenu.play() navigates directly to objectivesbriefing in Uprising")
      return true
    end },

  { "Yuriko Chapter 1 Briefing (y01_objective_briefing) -> Play -> EngagingLoad -> Main Menu with Continue enabled", 20000, function()
      if not memo.checkedYurikoBrief then
        if shell.current() ~= "objectivesbriefing" or shell.busy() then
          return false
        end
        local ost = objectivesbriefing.state()
        expect(ost and ost.faction == "Yuriko" and ost.mission == 1 and ost.mapLoaded and ost.mapScreen == "y01_objective_briefing",
               "Yuriko Chapter 1 loaded y01_objective_briefing (" .. tostring(ost and ost.mapScreen) .. ")")
        local tfObj = ui.screen("fes_m_objectivesbriefing"):child("tfObjectiveTitle")
        expect(tfObj and tfObj.text ~= "" and not tfObj.text:find("^%$"),
               "Yuriko chapter objective header localized: " .. tostring(tfObj and tfObj.text))
        memo.checkedYurikoBrief = true
        expect(objectivesbriefing.play(), "Yuriko Chapter 1 Play transitions to engagingload")
        return false
      end
      if shell.current() == "engagingload" and not shell.busy() then
        ui.input.key("SPACE")
        return false
      end
      if shell.current() ~= "main" or shell.busy() then
        return false
      end
      local cst = game.campaignState()
      expect(cst.hasContinue and cst.lastLaunchedFaction == "Yuriko" and cst.lastLaunchedMission == 1,
             "Campaign state recorded Yuriko Chapter 1 launch & enabled Continue")
      expect(mainmenu.HEADINGS[2].items[4].enabled == true, "Main Menu Continue button is now enabled")
      return true
    end },

  { "Chapter Select (4 tabs, Soviet 4 missions, Yuriko 3 missions) & Load Campaign slot", 18000, function()
      if not memo.wentChapters then
        memo.wentChapters = shell.go("chapterselect")
        return false
      end
      if not memo.checkedChapters then
        if shell.current() ~= "chapterselect" or shell.busy() then
          return false
        end
        local cui = chapterselect.ui()
        expect(cui and #cui.factionRadios == 4, "Chapter Select has 4 faction tabs in Uprising")
        chapterselect.selectFaction("Soviet")
        expect(chapterselect.state().missionCount == 4, "Soviet Chapter Select lists 4 missions")
        chapterselect.selectMission(4)
        expect(tostring(chapterselect.state().mapPreview or ""):find("file:", 1, true) == 1,
               "Soviet Mission 4 map preview resolved: " .. tostring(chapterselect.state().mapPreview))
        chapterselect.selectFaction("Yuriko")
        expect(chapterselect.state().missionCount == 3, "Yuriko Chapter Select lists 3 missions")
        memo.checkedChapters = true
        expect(shell.go("saveload", { mode = "campaign_load" }), "Navigate to Load Campaign screen")
        return false
      end
      if not memo.loadedSave then
        if shell.current() ~= "saveload" or shell.busy() then
          return false
        end
        local slState = saveload.state() or {}
        local files = slState.files or {}
        expect(#files >= 1 and #(files[1].name or "") > 0,
               "Saved RAU campaign slot listed in saveload: " .. tostring(files[1] and files[1].name))
        local sui = saveload.ui()
        memo.loadedSave = click(sui and sui.action and sui.action.content)
        return false
      end
      if shell.current() ~= "objectivesbriefing" or shell.busy() then
        return false
      end
      expect(objectivesbriefing.state().faction == "Yuriko", "Loading RAU campaign save goes directly to objectivesbriefing")
      return true
    end },

  { "Commander's Challenge World Map (50 markers, Help modal) & Tech Unlocks (75 units)", 20000, function()
      if not memo.wentWorldMap then
        memo.wentWorldMap = shell.go("scenariomap")
        return false
      end
      if not memo.checkedWorldMap then
        if shell.current() ~= "scenariomap" or shell.busy() then
          return false
        end
        local mst = scenariomap.state()
        expect(mst and mst.selectedNumber == 1 and mst.unlockedCount == 1 and mst.revealedCount >= 2,
               string.format("World Map initial state: Scenario_01 selected, unlocked=%d, revealed=%d",
                             mst and mst.unlockedCount or -1, mst and mst.revealedCount or -1))
        expect(scenariomap.openHelp() and scenariomap.state().helpOpen, "World Map Help & Legend modal opens")
        expect(scenariomap.closeHelp() and not scenariomap.state().helpOpen, "World Map Help & Legend modal closes")
        memo.checkedWorldMap = true
        expect(scenariomap.unlocks(), "Navigate from World Map to Tech Unlocks")
        return false
      end
      if not memo.checkedUnlocks then
        if shell.current() ~= "scenariounlocks" or shell.busy() then
          return false
        end
        expect(scenariounlocks.state().faction == "Soviet" and scenariounlocks.state().unitCount == 26,
               "Tech Unlocks Soviet tab has 26 units")
        scenariounlocks.selectFaction("Allies")
        expect(scenariounlocks.state().unitCount == 26, "Tech Unlocks Allies tab has 26 units")
        scenariounlocks.selectFaction("Japan")
        expect(scenariounlocks.state().unitCount == 23, "Tech Unlocks Japan tab has 23 units")
        scenariounlocks.selectSlot(2)
        expect(scenariounlocks.state().selectedSlot == 2 and #(scenariounlocks.state().selectedUnitTitle or "") > 0,
               "Selecting unit slot updates unit readout: " .. tostring(scenariounlocks.state().selectedUnitTitle))
        memo.checkedUnlocks = true
        expect(scenariounlocks.exit(), "Exit Tech Unlocks back to World Map")
        return false
      end
      if shell.current() ~= "scenariomap" or shell.busy() then
        return false
      end
      return true
    end },

  { "Challenge Setup -> Play -> EngagingLoad -> Post-Game Results -> New Tech Unlock -> World Map Progress", 25000, function()
      if not memo.wentSetup then
        memo.wentSetup = scenariomap.continueToSetup()
        return false
      end
      if not memo.launchedChallenge then
        if shell.current() ~= "scenariosetup" or shell.busy() then
          return false
        end
        scenariosetup.selectFaction("Allies")
        local sst = scenariosetup.state()
        expect(sst and sst.scenario == "Scenario_01" and sst.faction == "Allies" and sst.enemyCount >= 1,
               "Scenario_01 setup loaded with Allies selected and enemy portrait icon")
        memo.launchedChallenge = true
        -- (played for real: tests/challenge/play)
        expect(game.completeScenario("Scenario_01", 210, "Allies").valid and shell.go("scenariopostgame"),
               "Scenario_01 won under par (210s <= 270s)")
        return false
      end
      if not memo.checkedPostGame then
        if shell.current() ~= "scenariopostgame" or shell.busy() then
          return false
        end
        local pst = scenariopostgame.state()
        expect(pst and pst.uiName == "Scenario_01" and pst.underPar and pst.unlockedNewUnit
               and pst.unlockedUnitObject == "AlliedScoutInfantry" and pst.totalBonus > 0,
               "Post-Game Results shows under-par bonus & AlliedScoutInfantry unlock")
        memo.checkedPostGame = true
        expect(scenariopostgame.continueFlow(), "Post-Game Continue navigates to new_unlock screen")
        return false
      end
      if not memo.checkedNewUnlock then
        if shell.current() ~= "scenariounlocks" or shell.busy() then
          return false
        end
        local ust = scenariounlocks.state()
        expect(ust and ust.mode == "new_unlock" and ust.selectedUnitObject == "AlliedScoutInfantry"
               and ust.selectedUnitUnlocked == true,
               "Tech Unlocks new_unlock mode highlights newly unlocked AlliedScoutInfantry")
        memo.checkedNewUnlock = true
        expect(scenariounlocks.exit(), "Continue from new_unlock back to World Map")
        return false
      end
      if not memo.checkedUpdatedMap then
        if shell.current() ~= "scenariomap" or shell.busy() then
          return false
        end
        local mst = scenariomap.state()
        expect(mst and mst.completedCount == 1 and mst.completionPercent == 2 and mst.emergencyFund > 0
               and mst.unlockedCount >= 2,
               string.format("World Map updated: completed=%d (%d%%), fund=%d, unlocked=%d",
                             mst.completedCount, mst.completionPercent, mst.emergencyFund, mst.unlockedCount))
        expect(scenariomap.selectMarker(2) and scenariomap.state().selectedUnlocked == true,
               "Child challenge Scenario_02 is now unlocked and selectable on World Map")
        memo.checkedUpdatedMap = true
        expect(shell.go("scenariocomplete"), "Open Challenge Complete congratulations screen")
        return false
      end
      if shell.current() ~= "scenariocomplete" or shell.busy() then
        return false
      end
      local cst = scenariocomplete.state()
      expect(cst and cst.bodyKey == "APT:SCENARIO_COMPLETE_TEXT_MAINLINE",
             "Challenge Complete screen loaded congratulatory text (" .. tostring(cst and cst.bodyKey) .. ")")
      return true
    end },
}

local at, started = 1, ui.time()
ui.every(60, function()
  local step = steps[at]
  if not step then
    return
  end
  local ok, done = pcall(step[3])
  if not ok then
    expect(false, step[1] .. ": " .. tostring(done))
    done = true
  elseif not done and ui.time() - started > step[2] then
    expect(false, step[1] .. " (timed out on " .. tostring(shell.current()) .. ")")
    done = true
  end
  if done then
    at, started = at + 1, ui.time()
    if not steps[at] then
      resetTestProfile()
      print(string.format("rau_camp_chal: %d passed, %d failed", passed, failed))
      ui.quit()
    end
  end
end)
