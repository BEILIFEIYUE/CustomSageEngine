-- tests/shell/campaign.lua -- CustomSageEngine: end-to-end UI & screenshot test for the Campaign front-end UI
-- (without loading actual 3D gameplay maps):
--   1. Main Menu CAMPAIGN accordion (New, Load, Continue, Chapters)
--   2. Faction Select (fes_m_factionmenu: Soviet / Allies / Empire cards & localized descriptions -> PLAY)
--   3. Mission Briefing (fes_m_missionbriefing: IntroMovie + ESC skip -> Stage 1 Co-Commander Mode Selection ->
--      Stage 2 Animated Global Briefing + Talking Head VP6 + BriefingTrack -> SKIP/CONTINUE)
--   4. Objectives Briefing (fes_m_objectivesbriefing: Animated Tactical Map + Mission Objectives tab +
--      Commander Overview tab with portrait & bio + Difficulty dropdown + PLAY dry-run without loading 3D map)
--   5. Chapter Select (fes_m_chapterselect: Soviet / Allies / Empire tabs, 9 chapters each, map preview TGA -> PLAY)
--   6. Load Campaign (feg_m_saveloadmenu in campaign_load mode: saved mission entry -> LOAD & DELETE)
--   7. Continue Campaign (enabled after starting/playing a campaign -> opens active mission briefing)

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local factionmenu = require("shell.factionmenu")
local chapterselect = require("shell.chapterselect")
local missionbriefing = require("shell.missionbriefing")
local objectivesbriefing = require("shell.objectivesbriefing")
local engagingload = require("shell.engagingload")
local saveload = require("shell.saveload")

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("campaign: " .. (ok and "PASS " or "FAIL ") .. text)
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

local function resetCampaignTestProfile()
  game.addProfile("Player", true)
  game.setCurrentProfile("Player", true)
  for _, name in ipairs(game.profiles(true)) do
    if name:lower() ~= "player" then
      game.deleteProfile(name, true)
    end
  end
  for _, sv in ipairs(game.campaignSaves(true)) do
    game.deleteCampaignSave(sv.id, true)
  end
  game.setCampaignState({
    faction = "Soviet",
    mission = 1,
    difficulty = "medium",
    hasContinue = false,
  }, true)
end

resetCampaignTestProfile()

local memo = { initialLaunches = (game.campaignState() or {}).launchCount or 0 }

local steps = {
  { "Campaign XML catalogue loaded (3 factions x 9 chapters with briefings, maps, objectives & AI co-commanders)", 10000, function()
      local camps = game.campaigns()
      if type(camps) ~= "table" or #camps ~= 3 then
        return false
      end
      expect(camps[1].faction == "Soviet" and #camps[1].missions == 9, "Soviet campaign has 9 missions")
      expect(camps[2].faction == "Allies" and #camps[2].missions == 9, "Allies campaign has 9 missions")
      expect(camps[3].faction == "Japan" and #camps[3].missions == 9, "Empire campaign has 9 missions")
      local a1 = camps[2].missions[1]
      local a2 = camps[2].missions[2]
      expect(a1.overviewBackground == "a01_global_briefing" and a1.briefingFLA == "a01_objective_briefing"
             and #a1.objectives >= 2 and #a1.commanders >= 1 and a1.commanders[1].portrait == "Giles",
             "Allies Mission 1 parsed global/objective FLA, objectives and Giles co-commander")
      expect(a2 ~= nil and tostring(a2.mapPreview or ""):lower():find("_art.tga", 1, true) ~= nil,
             "Allies Mission 2 uses hand-drawn _art.tga map preview (" .. tostring(a2 and a2.mapPreview) .. ")")
      local amb02Subs = game.movieSubtitles and game.movieSubtitles("AMB02") or {}
      expect(#amb02Subs >= 2 and amb02Subs[2].startTime >= 5.0 and #(amb02Subs[2].text or "") > 4,
             "Movie subtitles parsed for AMB02 (" .. tostring(#amb02Subs) .. " cues)")
      return true
    end },

  { "Main Menu CAMPAIGN accordion opens (New, Load, Chapters enabled; Continue disabled before starting)", 15000, function()
      local menu = mainmenu.menu()
      if shell.current() ~= "main" or shell.busy() or not menu then
        return false
      end
      if not memo.openedCampaign then
        memo.openedCampaign = click(menu:hitRegion(2))
        return false
      end
      if not menu:isOpen(2) or not menu:item(2, 1).visible then
        return false
      end
      if not memo.shotMainCampaign then
        memo.shotMainCampaign = true
        memo.shotMainTime = ui.time()
        local items = menu.cats[2].items
        expect(items[1].enabled and items[2].enabled and not items[3].enabled and items[4].enabled,
               "New, Load, Chapters enabled; Continue initially disabled")
        local newTF = menu:item(2, 1):find("menuItemMC.menuItemName.labelTF")
        local loadTF = menu:item(2, 2):find("menuItemMC.menuItemName.labelTF")
        local contTF = menu:item(2, 3):find("menuItemMC.menuItemName.labelTF")
        expect(newTF and newTF.color == 0xFFFFFF and newTF.textColor == 0xFF8300
               and loadTF and loadTF.textColor == 0xFF8300
               and contTF and contTF.textColor == 0x7F7F7F,
               "Accordion sub-items have 0xFF8300 amber textColor when enabled and 0x7F7F7F when disabled")
        game.snapshot("campaign_main_menu")
        return false
      end
      if ui.time() - memo.shotMainTime < 250 then
        return false
      end
      return click(menu:hitRegion(2, 1))
    end },

  { "Faction Select (fes_m_factionmenu): switch Soviet -> Empire -> Allies, snapshot & start campaign", 15000, function()
      if shell.current() ~= "factionmenu" or shell.busy() then
        return false
      end
      local st = factionmenu.state()
      local u = factionmenu.ui()
      if not st or not u then
        return false
      end
      if not memo.checkedSovietDefault then
        memo.checkedSovietDefault = true
        expect(st.faction == "Soviet" and #(st.description or "") > 20, "Soviet selected by default with description")
        local hitJapan = u.radios[3] and u.radios[3].content:child("hitRegion")
        expect(click(hitJapan), "click Empire faction card")
        return false
      end
      if not memo.checkedEmpire then
        memo.checkedEmpire = true
        expect(st.faction == "Japan" and #(st.description or "") > 20, "Empire faction selected with description")
        local hitAllies = u.radios[2] and u.radios[2].content:child("hitRegion")
        expect(click(hitAllies), "click Allies faction card")
        return false
      end
      if not memo.shotFactionMenu then
        memo.shotFactionMenu = true
        memo.shotFactionTime = ui.time()
        expect(st.faction == "Allies" and #(st.description or "") > 20, "Allies faction selected with description")
        game.snapshot("campaign_faction_select")
        return false
      end
      if ui.time() - memo.shotFactionTime < 250 then
        return false
      end
      return click(u.play.content)
    end },

  { "Mission Briefing Stage 1 (IntroMovie + ESC skip -> Co-Commander Mode Selection)", 20000, function()
      if shell.current() ~= "missionbriefing" or shell.busy() then
        return false
      end
      local st = missionbriefing.state()
      local u = missionbriefing.ui()
      if not st or not u then
        return false
      end
      if not memo.verifiedIntro then
        if st.introPlaying then
          if not memo.introWaitStart then
            memo.introWaitStart = ui.time()
            expect(st.introPlaying and st.introFile ~= nil, "IntroMovie started playing (" .. tostring(st.introFile) .. ")")
            return false
          end
          if ui.time() - memo.introWaitStart < 600 then
            return false
          end
          memo.verifiedIntro = true
          ui.input.key("ESC", true)
          ui.input.key("ESC", false)
          return false
        else
          memo.verifiedIntro = true
        end
      end
      if st.introPlaying then
        return false
      end
      if not memo.shotChooser then
        memo.shotChooser = true
        memo.shotChooserTime = ui.time()
        expect(st.stage == "chooser" and st.faction == "Allies" and st.mission == 1,
               "Stage 1 Co-Commander Mode Selection shown after skipping IntroMovie")
        expect(u.helpList and u.helpList:count() >= 2 and u.helpList.background == true and u.helpList.alwaysShowScrollbar == true
               and u.helpList.columns and u.helpList.columns[1] and u.helpList.columns[1].left == 0,
               "Mode selection help list is flush left-aligned with thin border, scrollbar and wrapped lines")
        expect(u.movTalkingHead ~= nil and u.movTalkingHead.visible == false,
               "Stage 1 hides movTalkingHead authoring placeholder")
        game.snapshot("campaign_mode_chooser")
        return false
      end
      if ui.time() - memo.shotChooserTime < 250 then
        return false
      end
      return click(u.btn1.ai.content)
    end },

  { "Mission Briefing Stage 2 (Animated Global Briefing + Talking Head VP6 + BriefingTrack -> SKIP)", 20000, function()
      local st = missionbriefing.state()
      local u = missionbriefing.ui()
      if not st or not u or st.stage ~= "briefing" then
        return false
      end
      if not memo.briefingStartTime then
        memo.briefingStartTime = ui.time()
        expect(st.bgLoaded and st.bgScreen == "a01_global_briefing", "Loaded a01_global_briefing APT movie")
        expect(game.musicState().event == "BriefingTrack", "BriefingTrack music playing")
        return false
      end
      if ui.time() - memo.briefingStartTime < 2800 then
        return false
      end
      if not memo.shotGlobalBriefing then
        memo.shotGlobalBriefing = true
        memo.shotGlobalTime = ui.time()
        expect(st.bgFrame >= 15, "Global briefing animation advancing frames (frame=" .. tostring(st.bgFrame) .. ")")
        expect(u.movTalkingHead and u.movTalkingHead.x == 13 and u.movTalkingHead.y == 13,
               "Stage 2 movTalkingHead positioned at exact (13, 13) inside red frame")
        expect((st.subtitleCount or 0) >= 2, "Stage 2 loaded movie subtitles (" .. tostring(st.subtitleCount) .. " cues)")
        game.snapshot("campaign_global_briefing")
        return false
      end
      if ui.time() - memo.shotGlobalTime < 250 then
        return false
      end
      return click(u.btn2.skip.content)
    end },

  { "Objectives Briefing (Tactical Map + Objectives tab + Co-Commander tab + Difficulty + PLAY without loading map)", 25000, function()
      if shell.current() ~= "objectivesbriefing" or shell.busy() then
        return false
      end
      local st = objectivesbriefing.state()
      local u = objectivesbriefing.ui()
      if not st or not u then
        return false
      end
      if not memo.objEnterTime then
        memo.objEnterTime = ui.time()
        expect(st.mapLoaded and st.mapScreen == "a01_objective_briefing", "Loaded a01_objective_briefing tactical map")
        expect(st.objectiveCount >= 2 and st.commanderPortrait == "Giles", "Objectives and Giles portrait bound")
        return false
      end
      if ui.time() - memo.objEnterTime < 2500 then
        return false
      end
      if not memo.shotObjectivesTab then
        memo.shotObjectivesTab = true
        memo.shotObjectivesTime = ui.time()
        expect(st.mapFrame >= 15, "Tactical map animation advancing frames (frame=" .. tostring(st.mapFrame) .. ")")
        expect((st.mapCueCount or 0) >= 5 and st.lastVoPlayed ~= nil and st.subtitleVisible == true
               and #(st.subtitleText or "") > 4,
               "Tactical map triggered VO (" .. tostring(st.lastVoPlayed) .. ") and subtitle")
        expect(u.objectiveList and u.objectiveList.background == true and u.aiDescList and u.aiDescList.background == true
               and u.objectiveList.columns[1].left <= 1 and u.aiDescList.columns[1].left <= 1,
               "Objectives and Co-Commander listboxes are flush left-aligned with thin border and scrollbar")
        game.snapshot("campaign_objectives_summary")
        return false
      end
      if ui.time() - memo.shotObjectivesTime < 250 then
        return false
      end
      if not memo.switchedToCommanderTab then
        memo.switchedToCommanderTab = true
        local hitRight = u.tabRight and u.tabRight.content:child("hitRegion")
        expect(click(hitRight), "click Commander Overview tab")
        objectivesbriefing.selectDifficulty("hard")
        memo.cmdrTabTime = ui.time()
        return false
      end
      if ui.time() - memo.cmdrTabTime < 350 then
        return false
      end
      if not memo.shotCommanderTab then
        memo.shotCommanderTab = true
        memo.shotCmdrTime = ui.time()
        expect(st.tab == "commander" and st.difficulty == "hard", "Commander Overview tab active & Hard difficulty selected")
        game.snapshot("campaign_objectives_commander")
        return false
      end
      if ui.time() - memo.shotCmdrTime < 250 then
        return false
      end
      return click(u.play.content)
    end },

  { "PLAY shows Allies Mission 1 EngagingContent load screen (LoadScreen_Allied_Giles) then returns cleanly to Main Menu WITHOUT loading 3D map", 18000, function()
      if shell.current() == "engagingload" and not memo.checkedCampaignLoadScreen then
        local lst = engagingload.state()
        if lst and lst.sequence == "A01" then
          memo.checkedCampaignLoadScreen = true
          expect(lst.image == "LoadScreen_Allied_Giles" and lst.pipCount == 64,
                 "Allies Mission 1 load screen shows LoadScreen_Allied_Giles & 64 pips")
        end
        return false
      end
      if shell.current() ~= "main" or shell.busy() then
        return false
      end
      local menu = mainmenu.menu()
      if not memo.checkedPostPlay then
        memo.checkedPostPlay = true
        expect(memo.checkedCampaignLoadScreen == true, "Transitioned through feg_m_load before returning to Main Menu")
        expect(not game.inGame(), "No 3D game map was loaded")
        local cs = game.campaignState()
        expect(cs.hasContinue and cs.launchCount == memo.initialLaunches + 1 and cs.lastLaunchedFaction == "Allies"
               and cs.lastLaunchedMission == 1 and cs.lastLaunchedDifficulty == "hard",
               "Campaign state persisted Allies Mission 1 Hard & hasContinue=true")
        local saves = game.campaignSaves()
        expect(#saves == 1 and saves[1].faction == "Allies" and saves[1].mission == 1,
               "Campaign autosave slot recorded")
      end
      if not memo.reopenedCampaign then
        memo.reopenedCampaign = click(menu:hitRegion(2))
        return false
      end
      if not menu:isOpen(2) or not menu:item(2, 4).visible then
        return false
      end
      if not memo.shotMainAllEnabled then
        memo.shotMainAllEnabled = true
        memo.shotMainAllTime = ui.time()
        local contTF = menu:item(2, 3):find("menuItemMC.menuItemName.labelTF")
        expect(menu.cats[2].items[3].enabled and contTF and contTF.textColor == 0xFF8300,
               "CAMPAIGN > Continue is now enabled with 0xFF8300 amber textColor")
        game.snapshot("campaign_main_menu_enabled")
        return false
      end
      if ui.time() - memo.shotMainAllTime < 250 then
        return false
      end
      return click(menu:hitRegion(2, 4))
    end },

  { "Chapter Select (fes_m_chapterselect): browse Allies Chapter 2 & Empire Chapter 4 with hand-drawn _art.tga preview, then BACK", 18000, function()
      if shell.current() ~= "chapterselect" or shell.busy() then
        return false
      end
      local st = chapterselect.state()
      local u = chapterselect.ui()
      if not st or not u then
        return false
      end
      if not memo.pickedSovietChapter then
        memo.pickedSovietChapter = true
        local hitSoviet = u.factionRadios[1] and u.factionRadios[1].content:child("hitRegion")
        expect(click(hitSoviet), "click Soviet radio button in Chapter Select")
        chapterselect.selectMission(1)
        memo.sovietChTime = ui.time()
        return false
      end
      if ui.time() - memo.sovietChTime < 300 then
        return false
      end
      if not memo.shotSovietChapter then
        memo.shotSovietChapter = true
        memo.shotSovietTime = ui.time()
        expect(st.faction == "Soviet" and st.missionCount == 9, "Soviet Chapter Select shows all 9 missions")
        game.snapshot("campaign_chapter_soviet")
        return false
      end
      if ui.time() - memo.shotSovietTime < 250 then
        return false
      end
      if not memo.pickedAllies2 then
        memo.pickedAllies2 = true
        game.setCampaignState({ faction = "Allies", mission = 2 }, true)
        local hitAllies = u.factionRadios[2] and u.factionRadios[2].content:child("hitRegion")
        expect(click(hitAllies), "click Allies radio button in Chapter Select")
        chapterselect.selectMission(2)
        memo.allies2Time = ui.time()
        return false
      end
      if ui.time() - memo.allies2Time < 300 then
        return false
      end
      if not memo.shotAllies2Chapter then
        memo.shotAllies2Chapter = true
        memo.shotAllies2Time = ui.time()
        expect(st.faction == "Allies" and st.mission == 2
               and tostring(st.mapPreview or ""):lower():find("_art.tga", 1, true) ~= nil,
               "Allies Chapter 2 (Cannes) selected with hand-drawn _art.tga map preview")
        expect(u.list and u.list.columns and u.list.columns[1]
               and u.list.columns[1].left == 0 and u.list.columns[1].fontSize == 16,
               "Chapter Select list column is flush left-aligned (left=0, fontSize=16)")
        game.snapshot("campaign_chapter_allies2")
        return false
      end
      if ui.time() - memo.shotAllies2Time < 250 then
        return false
      end
      if not memo.pickedChapter then
        memo.pickedChapter = true
        local hitJapan = u.factionRadios[3] and u.factionRadios[3].content:child("hitRegion")
        expect(click(hitJapan), "click Rising Sun radio button in Chapter Select")
        chapterselect.selectMission(4)
        memo.chapterTime = ui.time()
        return false
      end
      if ui.time() - memo.chapterTime < 300 then
        return false
      end
      if not memo.shotChapterSelect then
        memo.shotChapterSelect = true
        memo.shotChapterTime = ui.time()
        expect(st.faction == "Japan" and st.mission == 4 and st.missionCount == 9
               and tostring(st.mapPreview or ""):lower():find("camp_j04", 1, true) ~= nil,
               "Empire Chapter 4 (Pearl Harbor) selected with map preview TGA")
        game.snapshot("campaign_chapter_select")
        return false
      end
      if ui.time() - memo.shotChapterTime < 250 then
        return false
      end
      return click(u.back.content)
    end },

  { "CAMPAIGN > Load (feg_m_saveloadmenu in campaign_load mode): shows saved campaign entry -> LOAD into Briefing", 15000, function()
      if shell.current() == "main" and not shell.busy() and not memo.openedCampaignLoad then
        local menu = mainmenu.menu()
        if not menu then
          return false
        end
        if not menu:isOpen(2) then
          click(menu:hitRegion(2))
          return false
        end
        if not menu:item(2, 2).visible then
          return false
        end
        memo.openedCampaignLoad = click(menu:hitRegion(2, 2))
        return false
      end
      if shell.current() ~= "saveload" or shell.busy() then
        return false
      end
      local st = saveload.state()
      local u = saveload.ui()
      if not st or not u then
        return false
      end
      if not memo.shotCampaignLoad then
        memo.shotCampaignLoad = true
        memo.shotLoadTime = ui.time()
        expect(st.mode == "campaign_load" and #st.files == 1 and st.selected == 1,
               "Load Saved Data shows 1 campaign save selected")
        game.snapshot("campaign_load_menu")
        return false
      end
      if ui.time() - memo.shotLoadTime < 250 then
        return false
      end
      return click(u.action.content)
    end },

  { "Loaded campaign opens Mission Briefing cleanly -> return to Main Menu & test Continue Campaign", 15000, function()
      if shell.current() == "missionbriefing" and not shell.busy() and not memo.returnedFromLoadedBriefing then
        local st = missionbriefing.state()
        local u = missionbriefing.ui()
        expect(st and st.faction == "Allies" and st.mission == 1 and not st.introPlaying,
               "LOAD opened Allies Mission 1 briefing directly")
        memo.returnedFromLoadedBriefing = click(u.btn1.mainMenu.content)
        return false
      end
      if not memo.returnedFromLoadedBriefing then
        return false
      end
      if shell.current() == "main" and not shell.busy() and not memo.clickedContinue then
        local menu = mainmenu.menu()
        if not menu:isOpen(2) then
          click(menu:hitRegion(2))
          return false
        end
        if not menu:item(2, 3).visible then
          return false
        end
        memo.clickedContinue = click(menu:hitRegion(2, 3))
        return false
      end
      if not memo.clickedContinue or shell.current() ~= "missionbriefing" or shell.busy() then
        return false
      end
      local st = missionbriefing.state()
      local u = missionbriefing.ui()
      expect(st and st.faction == "Allies" and st.mission == 1 and st.difficulty == "hard",
             "CAMPAIGN > Continue resumed Allies Mission 1 Hard")
      return click(u.btn1.mainMenu.content)
    end },

  { "returned cleanly to 3D Main Menu", 10000, function()
      return shell.current() == "main" and not shell.busy() and ui.screen("feg_m_mainmenu3d") ~= nil and not game.inGame()
    end },
}

local current, waited = 1, 0
local timerId
timerId = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(timerId)
    resetCampaignTestProfile()
    print(string.format("campaign: %d passed, %d failed", passed, failed))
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
