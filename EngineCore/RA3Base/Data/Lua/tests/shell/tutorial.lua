-- tests/shell/tutorial.lua -- CustomSageEngine (Tutorial Module, T4): end-to-end automated verification of the front-end
-- Commander Training menu (feg_m_tutorialMenu) and every in-game tutorial / mission HUD widget on TacticalHUD.
--
--   customsageengine.exe -ra3 -ra3data <RA3 folder> -win -xres 1280 -yres 720 -ra3ui tests/shell/tutorial

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local tutMenu = require("shell.tutorial")
local hudTutorial = require("hud.tutorial")
local hudObjectives = require("hud.objectives")
local pausemenu = require("hud.pausemenu")
local messagebox = require("shell.messagebox")
local techstore = require("hud.techstore")
local commandbar = require("hud.commandbar")
local commandmodebar = require("hud.commandmodebar")
local radar = require("hud.radar")

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("tutorial_ui: " .. (ok and "PASS " or "FAIL ") .. text)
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

-- Reset test completion stars cleanly before starting
for i = 1, 6 do
  game.setTutorialCompleted(i, false, true)
end

local memo = {}

local steps = {
  { "main menu shown with Tutorial heading enabled", 20000, function()
      local menu = mainmenu.menu()
      return shell.current() == "main" and not shell.busy() and menu ~= nil and mainmenu.HEADINGS[1].enabled == true
    end },

  { "click Tutorial heading -> opens feg_m_tutorialmenu with 6 lessons, lesson 1 selected", 10000, function()
      if shell.current() == "main" and not shell.busy() and not memo.clickedTut then
        memo.clickedTut = click(mainmenu.menu():hitRegion(1))
        return false
      end
      local st = tutMenu.state()
      local stars = tutMenu.stars()
      return shell.current() == "tutorial" and not shell.busy()
             and ui.screen("feg_m_tutorialmenu") ~= nil
             and st ~= nil and #st.lessons == 6 and st.selected == 1
             and st.image == "Tutorial1"
             and stars ~= nil and stars[1] ~= nil and stars[1].visible == false
    end },

  { "click radio button 6 (Your Co-Commander) -> updates preview Tutorial6 and description", 6000, function()
      local radios = tutMenu.radios()
      if not radios or not radios[6] then
        return false
      end
      if tutMenu.state().selected ~= 6 then
        click(radios[6].content:child("hitRegion"))
        return false
      end
      local st = tutMenu.state()
      return st.selected == 6 and st.image == "Tutorial6" and st.description ~= nil and #st.description > 20
    end },

  { "completed star persistence & auto-select first uncompleted lesson (lesson 2)", 10000, function()
      if not memo.markedStar1 then
        memo.markedStar1 = true
        game.setTutorialCompleted(1, true, true)
        shell.start("tutorial", { test = true })
        return false
      end
      local st = tutMenu.state()
      local stars = tutMenu.stars()
      local ok = shell.current() == "tutorial" and not shell.busy()
                 and st ~= nil and st.selected == 2 and st.image == "Tutorial2"
                 and stars ~= nil and stars[1].visible == true and stars[2].visible == false
      if ok and not memo.snapMenu then
        memo.snapMenu = true
        game.snapshot("tutorial_menu")
        return false
      end
      return ok
    end },

  { "select lesson 1 and click BEGIN -> loads TUTORIAL_Controls_Smith.map into TacticalHUD", 60000, function()
      if game.mode() == "shell" and shell.current() == "tutorial" and not shell.busy() and not memo.startedLesson then
        if tutMenu.state().selected ~= 1 then
          click(tutMenu.radios()[1].content:child("hitRegion"))
          return false
        end
        memo.startedLesson = click(tutMenu.buttons().play.content)
        return false
      end
      local tut = game.tutorial()
      return game.mode() == "game" and ui.screen("tacticalhud") ~= nil and tut.active == true and tut.lesson == 1
    end },

  { "NotificationPopUp (DISPLAY_TUTORIAL_TEXT) & 0-producer CommandBar tabs disabled (MainStructureBuildPageIsOpen == false)", 6000, function()
      if not memo.setPrompt then
        memo.setPrompt = true
        game.tutorialConfigure {
          tutorialText = "SCRIPT:TUTORIAL_MOVECAMERA",
        }
        return false
      end
      local stage = hudTutorial.promptStage()
      local tut = game.tutorial()
      local selTab = commandbar.selected()
      return stage ~= nil and stage.alive and stage.visible
             and (selTab == nil or selTab == 0)
             and tut.propositions and not tut.propositions.MainStructureBuildPageIsOpen
    end },

  { "HIDE_TUTORIAL_TEXT closes NotificationPopUp cleanly", 5000, function()
      if not memo.hidPrompt then
        memo.hidPrompt = true
        game.tutorialConfigure { tutorialText = false }
        return false
      end
      return hudTutorial.promptStage() == nil
    end },

  { "world InfoBox (ig_InfoBox with image AUA_Clearance_Upgrade1) & 9-slice GadgetFlash + button disabling", 8000, function()
      if not memo.configuredWidgets then
        memo.configuredWidgets = true
        -- Center camera on map middle so world coordinates project on screen
        local tut = game.tutorial()
        local cx = (tut.mapMinX or 0) + (tut.mapWidth or 2000) * 0.5
        local cy = (tut.mapMinY or 0) + (tut.mapHeight or 2000) * 0.5
        memo.cx, memo.cy = cx, cy
        game.lookAt(cx, cy)
        game.tutorialConfigure {
          letterbox = false,
          infoBox = { key = "unit1", x = cx, y = cy, message = "SCRIPT:TUTORIAL_SELECTUNITS", image = "AUA_Clearance_Upgrade1" },
          flashElements = { Radar = true, SellButton = true, MainStructuresTab = true },
          disableElements = { SellButton = true, OpenPlayerTechStoreButton = true },
        }
        return false
      end
      local ib = hudTutorial.infoBoxStage("unit1")
      local flashes = hudTutorial.flashClips()
      -- Verify SellMode hotkey is blocked while SellButton is disabled
      ui.input.key("Z", true)
      ui.input.key("Z", false)
      local sellBlocked = commandmodebar.mode() == nil
      local ok = ib ~= nil and ib.alive and ib.visible
                 and flashes["elem:radar"] ~= nil and flashes["elem:radar"].visible
                 and flashes["elem:sellbutton"] ~= nil and flashes["elem:sellbutton"].visible
                 and sellBlocked
      if ok and not memo.snapWidgets then
        memo.snapWidgets = true
        game.tutorialConfigure { tutorialText = "SCRIPT:TUTORIAL_SELECTUNITS" }
        game.snapshot("tutorial_hud_widgets")
        return false
      end
      return ok
    end },

  { "Mission Objectives (TacticalObjectiveIntroPopUp banner, OnScreenIndicator, Radar marker) & HotSpot EXECUTE", 10000, function()
      game.lookAt(memo.cx, memo.cy)
      game.tutorialConfigure { inputDisabled = false }
      if not memo.configuredObj then
        memo.configuredObj = true
        game.tutorialConfigure {
          inputDisabled = false,
          stopFlashing = true,
          disableElements = { SellButton = false, OpenPlayerTechStoreButton = false },
          infoBox = { key = "unit1", remove = true },
          objective = {
            id = "Obj_1",
            title = "MISSIONOBJ:A01_OBJECTIVE_1",
            description = "MISSIONOBJ:A01_OBJECTIVE_1_DESC",
            category = "Attack",
            bonus = false,
            x = memo.cx,
            y = memo.cy,
            status = "active",
            popup = true,
          },
          hotSpot = {
            id = "HOTSPOT:TwinbladeAttack",
            title = "HOTSPOT:T06_SEND_TWINBLADES",
            description = "HOTSPOT:T06_SEND_TWINBLADES_DESC",
            x = memo.cx + 40,
            y = memo.cy,
            visible = true,
          },
        }
        return false
      end
      local banner = hudObjectives.banner()
      local ind = hudObjectives.indicator("Obj_1")
      local hsStage = hudObjectives.hotSpot("HOTSPOT:TwinbladeAttack")
      if hsStage and not memo.clickedHotSpot then
        local panel = hsStage:child("panel")
        local btnClip = panel and panel:children()[2]
        local hit = btnClip and btnClip:children()[1]
        if hit then
          memo.clickedHotSpot = click(hit)
        end
        return false
      end
      local tut = game.tutorial()
      local hsActive = tut.hotSpots and tut.hotSpots[1] and tut.hotSpots[1].active == true
      return banner ~= nil and banner.alive
             and ind ~= nil and ind.onClip ~= nil and ind.onClip.visible
             and ind.radarClip ~= nil and ind.radarClip.visible
             and hsActive == true
    end },

  { "Co-Op AI Order Panel, Letterbox with Radar + HIDE_UI, Radar Movie S00TH01, and Fade", 10000, function()
      if not memo.configuredCinematic then
        memo.configuredCinematic = true
        -- Also add a second bonus objective and mark Obj_1 completed for pause menu check
        game.tutorialConfigure {
          objective = { id = "Obj_1", status = "completed", popup = false },
        }
        game.tutorialConfigure {
          objective = {
            id = "Obj_2",
            title = "MISSIONOBJ:A01_BONUSOBJECTIVE_1",
            description = "MISSIONOBJ:A01_BONUSOBJECTIVE_1_DESC",
            category = "Capture",
            bonus = true,
            x = memo.cx - 800,
            y = memo.cy - 800,
            status = "active",
            popup = false,
          },
          coopAIEnabled = true,
          letterbox = true,
          letterboxRadar = true,
          uiHidden = true,
          fadeAlpha = 0.25,
          radarMovie = "S00TH01",
          subtitle = "DIALOGEVENT:MT01_GUARDIAN01",
          subtitleFrames = 300,
        }
        return false
      end
      local screen = ui.screen("tacticalhud")
      local main = screen:child("main")
      local upper = screen:child("upperSidebarLayer")
      local lb = screen:child("letterBoxLayer")
      local fade = screen:child("fadeSurface")
      local subStage = hudTutorial.subtitleStage()
      local tut = game.tutorial()
      local rSurf = radar.surface()
      return main and main.visible == false
             and upper and upper.visible == true
             and lb and lb.visible == true
             and fade and fade.visible == true
             and subStage ~= nil and subStage.visible == true
             and tut.subtitle ~= "" and tut.subtitle:sub(1, 1) ~= "*"
             and rSurf and (rSurf.surface == "movie" or tut.finishedVideos["s00th01"] == true)
    end },

  { "restore HUD (SHOW_UI), verify Co-Op AI buttons & PlayerTechStoreIsOpen proposition", 8000, function()
      game.tutorialConfigure {
        inputDisabled = false,
        coopAIEnabled = true,
        disableElements = { OpenPlayerTechStoreButton = false },
      }
      if not memo.restoredHud then
        memo.restoredHud = true
        game.tutorialConfigure {
          inputDisabled = false,
          coopAIEnabled = true,
          disableElements = { OpenPlayerTechStoreButton = false },
          letterbox = false,
          uiHidden = false,
          fadeAlpha = 0,
        }
        return false
      end
      local coopBtn = hudTutorial.coopButton("normal")
      if not coopBtn or not coopBtn.alive then
        return false
      end
      if not techstore.isOpen() and not memo.openedStore then
        memo.openedStore = true
        ui.input.key("TICK", true)
        ui.input.key("TICK", false)
        return false
      end
      local tut = game.tutorial()
      if tut.propositions and tut.propositions.PlayerTechStoreIsOpen == true then
        techstore.close()
        return true
      end
      return false
    end },

  { "Esc -> Pause Menu in campaignMC mode showing ObjectiveLine statuses, description, and retail 5-button states", 8000, function()
      if not pausemenu.isOpen() then
        ui.input.key("ESC", true)
        ui.input.key("ESC", false)
        return false
      end
      local pScreen = ui.screen("igm_pausemenu")
      local camp = pScreen and pScreen:child("campaignMC")
      local skir = pScreen and pScreen:child("skirmishMC")
      local lines = pausemenu.objectiveLines()
      local markers = pausemenu.mapMarkers()
      local settingsBtn = pausemenu.button("settingsButton")
      local loadBtn = pausemenu.button("loadButton")
      local saveBtn = pausemenu.button("saveButton")
      local exitBtn = pausemenu.button("exitButton")
      local loadTF = loadBtn and loadBtn.content:find("labelMC.labelTF")
      local line1TF = lines[1] and lines[1]:child("textTF")
      local line1Frame = lines[1] and lines[1]:find("checkboxMC.frameMC")
      local ok = camp ~= nil and camp.visible == true
                 and skir ~= nil and skir.visible == false
                 and #lines >= 2
                 and line1TF ~= nil and tostring(line1TF.text):match("^1%. ") ~= nil
                 and line1TF.textColor == 0x00FF00
                 and line1Frame ~= nil and line1Frame.rgbColor == 0x00FF00
                 and #markers >= 1
                 and settingsBtn ~= nil and settingsBtn.enabled == true
                 and loadBtn ~= nil and loadBtn.enabled == false
                 and loadTF ~= nil and loadTF.text == ui.string("GUI:TacticalPauseDialogLoadButton")
                 and saveBtn ~= nil and saveBtn.enabled == false
                 and exitBtn ~= nil and exitBtn.enabled == true
                 and pausemenu.objectiveDescription() ~= nil
      if ok and not memo.snapPause then
        memo.snapPause = true
        game.snapshot("tutorial_pause_objectives")
        return false
      end
      return ok
    end },

  { "click QUIT in Pause Menu -> 3-button confirmation [Quit, Restart, Resume] -> Quit returns directly to feg_m_tutorialmenu", 15000, function()
      if game.mode() == "game" then
        if messagebox.isOpen() then
          local mbtns = messagebox.buttons()
          if #mbtns == 3 and not memo.confirmedQuit then
            memo.confirmedQuit = click(mbtns[1].content)
          end
        else
          local exitBtn = pausemenu.button("exitButton")
          if exitBtn and not memo.clickedQuit then
            memo.clickedQuit = click(exitBtn.content)
          end
        end
        return false
      end
      return game.mode() == "shell" and shell.current() == "tutorial" and not shell.busy()
             and ui.screen("feg_m_tutorialmenu") ~= nil
    end },

  { "click BACK on feg_m_tutorialmenu -> returns to 3D Main Menu", 10000, function()
      if shell.current() == "tutorial" and not shell.busy() and not memo.clickedBack then
        memo.clickedBack = click(tutMenu.buttons().back.content)
        return false
      end
      return shell.current() == "main" and not shell.busy() and ui.screen("feg_m_mainmenu3d") ~= nil
    end },
}

local current, waited = 1, 0
local timerId
timerId = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(timerId)
    -- Clean up test star
    game.setTutorialCompleted(1, false, true)
    print(string.format("tutorial_ui: %d passed, %d failed", passed, failed))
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
