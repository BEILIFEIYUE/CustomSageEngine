-- tests/campaign/verify_6issues.lua -- End-to-end verification of all 10 Campaign/Tutorial import issues:
--   1. Soviet Mission 1 (camp_s01): Frame-0 transferred Bullfrogs' RA3_SpecialPower_EjectPassengers NOT registered as public superweapon timers
--   2. Tutorial 1 (TUTORIAL_Controls_Smith): CAMERA_LETTERBOX_BEGIN hides main & upperSidebarLayer, and letterBoxLayer spans 100% of viewport width
--   3. Tutorial 1: Frame-1 Pause Menu shows initial active objective "1. <Camera Controls>" (MISSIONOBJ:TUTORIAL_OBJECTIVE1)
--   4. Subtitles: multi-line scrolling history on TacticalHUD.subtitlePanelSurface (depth 53, surface="subtitles"), '*' stripped, DIALOGEVENT filtering
--   5. Pause Menu 5 buttons: [Resume(enabled), Settings(enabled -> opens Options -> Back returns to PauseMenu), Load(disabled, Load label), Save(disabled), Exit(enabled)]
--   6. Pause Menu Exit click: opens 3-button feg_m_messagebox [APT:Quit, GUI:RestartMission, GUI:Resume]
--   7. Subtitle width & 7-line panel geometry: 506.2 x 162.0 stage units (aspect ~3.125 matching 图例4-1), hidden while Pause/Modal open
--   8. Exit confirmation page layout (图例6-1): dynamic panelMiddleMC height (~278.6), messageTF &Outline, button step 175, centered vertically, ESC closes dialog only
--   9. Cutscene mouse hiding: mouseVisible == false during letterbox cutscene, true when Pause Menu opens or cutscene ends
--  10. Soviet Mission 1 (camp_s01) Natasha paradrop sequential script: Bullfrog waits for man-cannon ejection before UNIT_IDLE_FOR_SECONDS & delete; Natasha lands alive near WP - Intro - Evacuate 01, is selectable, and S01_Objective_01 stays active without premature defeat
--  11. Pause Menu objective row parity vs 图例3-1: primary green 0x00FF00, checkboxMC gotoAndStop("Active") with frameMC/checkMC rgbColor=0x00FF00 (black bg preserved), &Outline 8-neighbor outline, single-line vertical centering with checkboxMC
--  12. CAMERA_LETTERBOX_BEGIN_WITH_RADAR (图例12-1): upperSidebarLayer (depth 41) & upperSidebar.sidebarFrame stay visible on top of black letterBoxLayer (depth 39)
--  13. Front-end menu transitions after exiting a mission: fast 16ms mode poll and no stale 3D map rendered behind fading front-end screens

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local pausemenu = require("hud.pausemenu")
local messagebox = require("shell.messagebox")
local options = require("shell.options")
local hudTutorial = require("hud.tutorial")

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("verify_6issues: " .. (ok and "PASS " or "FAIL ") .. text)
  return ok
end

local function center(obj)
  local x0, y0, x1, y1 = obj:bounds()
  return (x0 + x1) / 2, (y0 + y1) / 2
end

local function click(obj)
  if not obj or not obj.alive then
    return false
  end
  local x, y = center(obj)
  ui.input.move(x, y)
  ui.input.click(x, y)
  return true
end

local function btnLabel(btn)
  local tf = btn and btn.content and btn.content:find("labelMC.labelTF")
  return tf and tf.text or nil
end

local memo = {}

local steps = {
  -- 1. Issues 1, 9, 10: Start Soviet Mission 1 (camp_s01)
  { "Issues 1/9/10: start Soviet Mission 1 (camp_s01_leningradcanals_rao)", 60000, function()
      if not memo.startedS01 then
        if game.mode() ~= "shell" or shell.busy() then
          return false
        end
        memo.startedS01 = true
        local ok, why = game.startCampaignMission("Soviet", 1, "medium")
        expect(ok == true, "startCampaignMission(Soviet, 1): " .. tostring(why))
        return false
      end
      return game.mode() == "game" and game.frame() >= 5 and ui.screen("tacticalhud") ~= nil
    end },

  { "Issues 1, 9 & 12 (camp_s01 intro): verify 0 EjectPassengers timers, mouse hidden, and radar outer frame visible over letterbox", 12000, function()
      local tut = game.tutorial()
      local screen = ui.screen("tacticalhud")
      if not tut or not tut.letterbox or not screen then
        return false
      end
      local keepRadar = (tut.letterboxRadar == true) or (tut.radarMoviePlaying == true)
      if not keepRadar then
        return false
      end
      local lb = screen:child("letterBoxLayer")
      local upper = screen:child("upperSidebarLayer")
      local upperBar = upper and upper:child("upperSidebar")
      local sidebarFrame = upperBar and upperBar:child("sidebarFrame")
      if not (game.frame() >= 45 and lb and lb.visible and lb.frame and lb.frame >= 10 and upper and upper.visible and sidebarFrame and sidebarFrame.visible) then
        return false
      end
      if not memo.snappedIssue12 then
        memo.snappedIssue12 = true
        if game.snapshot then
          game.snapshot("issue12_radar_frame")
        end
        return false
      end
      local timers = (game.timers and game.timers()) or {}
      local bad = 0
      for _, t in ipairs(timers) do
        if string.find(string.lower(tostring(t.power)), "ejectpassengers", 1, true) then
          bad = bad + 1
        end
      end
      expect(bad == 0, "0 EjectPassengers entries in superweapon timers (got " .. tostring(bad) .. ")")
      expect(tut.mouseVisible == false, "mouse cursor hidden during camp_s01 opening letterbox cutscene")
      expect(upper.visible == true and upperBar.visible == true and sidebarFrame.visible == true and (upper.depth or 0) > (lb.depth or 0),
             string.format("Issue 12: sidebarFrame visible over letterBoxLayer (upper depth=%s > lb depth=%s)",
                           tostring(upper.depth), tostring(lb.depth)))
      return true
    end },

  { "Issue 10: wait for camp_s01 opening paradrop -> Natasha lands alive at Evacuate 01, transfers to Player_1, selectable, snipes enemy", 75000, function()
      local f = game.frame()
      local res = game.result and game.result() or nil
      if res ~= nil then
        expect(false, "camp_s01 unexpectedly ended at frame " .. tostring(f) .. " with result=" .. tostring(res))
        game.exitGame()
        return true
      end
      -- Track Natasha ('UNIT - Commando') both during and after the opening cutscene so we catch her exact pier landing
      -- near WP - Intro - Evacuate 01 (1045.7, 1327.3) around frame ~205 before she advances up the fortress avenue.
      local me = game.localPlayer()
      local anyCommando, myNatasha = nil, nil
      for _, id in ipairs(game.objects() or {}) do
        local u = game.object(id)
        if u and not u.dead and (u.health or 0) > 0 then
          local tmpl = string.lower(tostring(u.template or ""))
          local sname = string.lower(tostring(u.scriptName or ""))
          if sname == "unit - commando" or string.find(tmpl, "natasha", 1, true) or string.find(tmpl, "sovietcommandotech1", 1, true) then
            anyCommando = u
            if u.owner == me then
              myNatasha = u
              break
            end
          end
        end
      end
      if anyCommando and not memo.pierLandPos then
        local pdx = (anyCommando.x or 0) - 1045.7
        local pdy = (anyCommando.y or 0) - 1327.3
        local pdist = math.sqrt(pdx * pdx + pdy * pdy)
        if pdist <= 90 then
          memo.pierLandPos = { x = anyCommando.x or 0, y = anyCommando.y or 0, dist = pdist, frame = f }
        end
      end
      if f < 220 then
        return false
      end
      local tut = game.tutorial()
      if not tut or tut.letterbox or not myNatasha then
        return false
      end
      local natasha = myNatasha
      -- Verify Natasha crossed the canal onto the fortress peninsula (x >= 980, y >= 1260) rather than getting stranded mid-air over canal (857, 1034)
      local dx = (natasha.x or 0) - 1045.7
      local dy = (natasha.y or 0) - 1327.3
      local dist = math.sqrt(dx * dx + dy * dy)
      local onPeninsula = (natasha.x or 0) >= 980 and (natasha.y or 0) >= 1260 and dist <= 550
      if not memo.loggedLanding then
        if not onPeninsula then
          return false
        end
        if game.select then
          game.select({ natasha.id })
        end
        local sel = game.selection and game.selection() or {}
        local obj1Active = false
        for _, o in ipairs(tut.objectives or {}) do
          if string.lower(tostring(o.id)) == "s01_objective_01" and o.status == "active" then
            obj1Active = true
            break
          end
        end
        if #sel == 0 or not obj1Active then
          return false
        end
        memo.loggedLanding = true
        memo.startX, memo.startY = natasha.x or 0, natasha.y or 0
        local pierInfo = memo.pierLandPos
          and string.format("pier=(%.1f,%.1f d=%.1f@f%d) ", memo.pierLandPos.x, memo.pierLandPos.y, memo.pierLandPos.dist, memo.pierLandPos.frame)
          or ""
        expect(memo.pierLandPos ~= nil and onPeninsula,
               string.format("Natasha landed at Evacuate 01 & advanced onto fortress road: %snow=(%.1f, %.1f) dist=%.1f hp=%.0f sel=%d",
                             pierInfo, natasha.x or 0, natasha.y or 0, dist, natasha.health or 0, #sel))
        expect(obj1Active, "S01_Objective_01 active after opening cutscene with no premature defeat at frame " .. tostring(f))
        expect(tut.mouseVisible == true, "mouse cursor restored once camp_s01 opening letterbox cutscene ended")
      end
      -- Verify Natasha is NOT stuck in DISABLED_FREEFALL: order her to move/attack toward the opening Japanese infantry
      if not memo.targetEnemyId then
        local bestEnemy, bestD2 = nil, 1400 * 1400
        for _, id in ipairs(game.objects() or {}) do
          local e = game.object(id)
          if e and not e.dead and (e.health or 0) > 0 and e.relationship == "enemies" and not e.structure then
            local ex, ey = (e.x or 0) - (natasha.x or 0), (e.y or 0) - (natasha.y or 0)
            local d2 = ex * ex + ey * ey
            if d2 < bestD2 then
              bestD2 = d2
              bestEnemy = e
            end
          end
        end
        if bestEnemy then
          memo.targetEnemyId = bestEnemy.id
          game.select({ natasha.id })
          game.attack(bestEnemy.id)
        else
          game.select({ natasha.id })
          game.move((natasha.x or 1045.7) + 90, (natasha.y or 1327.3) + 60)
        end
        return false
      end
      local movedDist = math.sqrt(((natasha.x or 0) - memo.startX) ^ 2 + ((natasha.y or 0) - memo.startY) ^ 2)
      local tgt = memo.targetEnemyId and game.object(memo.targetEnemyId) or nil
      local enemyKilled = (tgt == nil) or tgt.dead == true or (tgt.health or 0) <= 0
      if movedDist >= 25 or enemyKilled then
        expect(true, string.format("Natasha actively moves/fights on ground (moved=%.1f, enemyKilled=%s) at frame %d",
               movedDist, tostring(enemyKilled), f))
        game.exitGame()
        return true
      end
      if not memo.lastOrderF or f >= memo.lastOrderF + 20 then
        memo.lastOrderF = f
        game.select({ natasha.id })
        if tgt and not tgt.dead then
          game.attack(tgt.id)
        else
          game.move((memo.startX or 1045.7) + 90, (memo.startY or 1327.3) + 60)
        end
      end
      return false
    end },

  -- 2. Issues 2..9: Start Tutorial Lesson 1
  { "Wait for shell then start Tutorial Lesson 1 (TUTORIAL_Controls_Smith)", 60000, function()
      if not memo.startedT01 then
        if game.mode() ~= "shell" or shell.busy() then
          return false
        end
        memo.startedT01 = true
        local ok, why = game.startTutorial(1)
        expect(ok == true, "startTutorial(1): " .. tostring(why))
        return false
      end
      return game.mode() == "game" and game.frame() >= 3 and ui.screen("tacticalhud") ~= nil
    end },

  { "Issues 2 & 9: CAMERA_LETTERBOX_BEGIN hides main, upperSidebarLayer & mouse cursor, and letterBoxLayer covers 100% viewport width", 10000, function()
      local screen = ui.screen("tacticalhud")
      local tut = game.tutorial()
      if not tut or not tut.letterbox then
        return false
      end
      local main = screen:child("main")
      local upper = screen:child("upperSidebarLayer")
      local lb = screen:child("letterBoxLayer")
      local vw, vh = ui.viewport()
      local x0, y0, x1, y1 = lb:bounds()
      local fullWidth = x0 ~= nil and x0 <= 2 and x1 >= (vw - 2)
      local hudHidden = main ~= nil and main.visible == false and upper ~= nil and upper.visible == false
      if not (hudHidden and fullWidth and tut.mouseVisible == false) then
        return false
      end
      expect(hudHidden, string.format("HUD main (%s) & upperSidebarLayer (%s) hidden during letterbox",
             tostring(main and main.visible), tostring(upper and upper.visible)))
      expect(fullWidth, string.format("letterBoxLayer spans full viewport width [%.1f..%.1f] vs vw=%d",
             x0 or -1, x1 or -1, vw))
      expect(tut.mouseVisible == false, "mouse cursor hidden during Tutorial 1 letterbox cutscene")
      return true
    end },

  { "Issues 4 & 7: Subtitles bind to 506.2x162.0 subtitlePanelSurface (aspect ~3.125 matching 图例4-1) with multi-line history", 8000, function()
      if not memo.configuredSubs then
        memo.configuredSubs = true
        game.tutorialConfigure { subtitle = "DIALOGEVENT:MT01_TSUNAMI02", subtitleFrames = 600 }
        game.tutorialConfigure { subtitle = "DIALOGEVENT:MT01_TSUNAMI03", subtitleFrames = 600 }
        hudTutorial.update(16)
      end
      local screen = ui.screen("tacticalhud")
      local lb = screen and screen:child("letterBoxLayer")
      local fadeSurf = screen and screen:child("fadeSurface")
      local tut = game.tutorial()
      local subSurf = hudTutorial.subtitleStage()
      local lines = tut and tut.subtitleLines or {}
      local okSurf = subSurf ~= nil and subSurf.name == "subtitlePanelSurface" and subSurf.surface == "subtitles"
                     and subSurf.visible == true and lb ~= nil and fadeSurf ~= nil
                     and subSurf.depth > lb.depth and subSurf.depth > fadeSurf.depth
      local okLines = #lines >= 2 and lines[#lines]:sub(1, 1) ~= "*"
      if not (okSurf and okLines) then
        return false
      end
      local vw, vh = ui.viewport()
      local scale = math.min(vw / 1365, vh / 768)
      local sx0, sy0, sx1, sy1 = subSurf:bounds()
      local sw = (sx1 or 0) - (sx0 or 0)
      local sh = (sy1 or 0) - (sy0 or 0)
      local expectedW = 506.2 * scale
      local aspect = sh > 0 and (sw / sh) or 0
      local okGeom = math.abs(sw - expectedW) <= 4.0 and aspect >= 3.00 and aspect <= 3.25 and sy1 <= (vh - 40 * scale)
      expect(okSurf, string.format("subtitlePanelSurface active at depth %s (> letterBox=%s, fade=%s) with surface='subtitles'",
             tostring(subSurf and subSurf.depth), tostring(lb and lb.depth), tostring(fadeSurf and fadeSurf.depth)))
      expect(okGeom, string.format("subtitlePanelSurface bounds [%.1f, %.1f .. %.1f, %.1f] w=%.1f (want %.1f) h=%.1f aspect=%.3f",
             sx0 or -1, sy0 or -1, sx1 or -1, sy1 or -1, sw, expectedW, sh, aspect))
      expect(okLines, "multi-line subtitleLines history count=" .. tostring(#lines) .. " latest=" .. tostring(lines[#lines]))
      return true
    end },

  { "Issues 3, 5, 9B & 11: Esc during cutscene restores mouse, hides subtitles, and Pause Menu matches retail 图例3-1", 12000, function()
      if not pausemenu.isOpen() then
        ui.input.key("ESC", true)
        ui.input.key("ESC", false)
        return false
      end
      local tut = game.tutorial()
      if not tut or tut.mouseVisible ~= true then
        return false
      end
      local screen = ui.screen("tacticalhud")
      local rawSub = screen and screen:child("subtitlePanelSurface")
      local lines = pausemenu.objectiveLines()
      local line1 = lines[1]
      local line1TF = line1 and line1:child("textTF")
      local cb = line1 and line1:child("checkboxMC")
      if not (line1TF and line1TF.textHeight and cb) then
        return false
      end
      if not memo.snappedIssue11 then
        memo.snappedIssue11 = true
        if game.snapshot then
          game.snapshot("issue11_pause_menu")
        end
        return false
      end
      local expectedObj1 = ui.string("MISSIONOBJ:TUTORIAL_OBJECTIVE1") or ""
      local descText = pausemenu.objectiveDescription() or ""
      local okObj = #lines == 1 and line1TF ~= nil
                    and string.find(tostring(line1TF.text), "1. ", 1, true) == 1
                    and (expectedObj1 == "" or string.find(tostring(line1TF.text), expectedObj1, 1, true) ~= nil)
                    and descText ~= "" and string.find(descText, ui.string("APT:OBJECTIVESNONE") or "NONE_SENTINEL", 1, true) == nil

      local frameMC = cb:child("frameMC")
      local checkMC = cb:child("checkMC")
      local vw, vh = ui.viewport()
      local scale = math.min(vw / 1365, vh / 768)
      local _, ty0, _, ty1 = line1TF:bounds()
      local _, cy0, _, cy1 = cb:bounds()
      local dyCenter = (ty0 and cy0) and math.abs(((ty0 + ty1) * 0.5) - ((cy0 + cy1) * 0.5)) or 999
      local okIssue11 = line1TF.textColor == 0x00FF00
                        and cb.playing == false
                        and cb.color == 0xFFFFFF
                        and frameMC ~= nil and frameMC.rgbColor == 0x00FF00
                        and checkMC ~= nil and checkMC.rgbColor == 0x00FF00
                        and dyCenter <= (5.0 * scale)

      local bResume = pausemenu.button("resumeButton")
      local bSettings = pausemenu.button("settingsButton")
      local bLoad = pausemenu.button("loadButton")
      local bSave = pausemenu.button("saveButton")
      local bExit = pausemenu.button("exitButton")
      local okBtns = bResume and bResume.enabled == true
                     and bSettings and bSettings.enabled == true and btnLabel(bSettings) == ui.string("GUI:TacticalPauseDialogOptionsButton")
                     and bLoad and bLoad.enabled == false and btnLabel(bLoad) == ui.string("GUI:TacticalPauseDialogLoadButton")
                     and bSave and bSave.enabled == false and btnLabel(bSave) == ui.string("GUI:TacticalPauseDialogSaveButton")
                     and bExit and bExit.enabled == true and btnLabel(bExit) == ui.string("GUI:TacticalPauseDialogExitMissionButton")
      if not (okObj and okBtns) then
        return false
      end
      expect(tut.mouseVisible == true, "mouse cursor becomes visible when Pause Menu opens during letterbox cutscene")
      expect(rawSub ~= nil and rawSub.visible == false, "subtitlePanelSurface hidden while Pause Menu is open")
      expect(okObj, "Tutorial 1 initial objective shown in Pause Menu: " .. tostring(line1TF and line1TF.text))
      expect(okIssue11, string.format("Issue 11: textColor=0x%06X cb.playing=%s cb.color=0x%06X frameMC.rgbColor=0x%06X dyCenter=%.2f",
             line1TF.textColor or -1, tostring(cb.playing), cb.color or -1, (frameMC and frameMC.rgbColor) or -1, dyCenter))
      expect(okBtns, string.format("Pause Menu 5 buttons match retail: settings=%s load=(%s, en=%s) save=%s exit=%s",
             tostring(bSettings and bSettings.enabled), tostring(btnLabel(bLoad)), tostring(bLoad and bLoad.enabled),
             tostring(bSave and bSave.enabled), tostring(bExit and bExit.enabled)))
      return true
    end },

  { "Issue 5B: click Settings in Pause Menu -> opens feg_m_optionssettings -> Cancel returns cleanly to Pause Menu while staying paused", 10000, function()
      if not memo.openedOpts then
        memo.openedOpts = click(pausemenu.button("settingsButton").content)
        return false
      end
      if ui.screen(options.SCREEN) ~= nil then
        if not memo.checkedOptsPaused then
          memo.checkedOptsPaused = true
          expect(game.paused() == true, "game stays paused while in-game Options screen is open")
        end
        local ob = options.buttons()
        if ob and ob.back and not memo.closedOpts then
          memo.closedOpts = click(ob.back.content)
        end
        return false
      end
      local pScr = ui.screen("igm_pausemenu")
      local backToPause = pausemenu.isOpen() and pScr ~= nil and pScr.visible == true and game.paused() == true
      if not backToPause then
        return false
      end
      expect(backToPause, "Cancel in Options returns cleanly to visible Pause Menu")
      return true
    end },

  { "Issues 6 & 8: Exit dialog matches retail 图例6-1 layout (compact panelMiddleMC, &Outline body, 175 step, ESC closes dialog only) -> Quit exits", 15000, function()
      if game.mode() == "game" then
        if not memo.testedLayoutAndEsc then
          if not messagebox.isOpen() then
            click(pausemenu.button("exitButton").content)
            return false
          end
          local st = messagebox.state()
          local mbtns = messagebox.buttons()
          local mbScr = ui.screen("feg_m_messagebox")
          local box = mbScr and mbScr:child("messageBoxMC")
          local mid = box and box:child("panelMiddleMC")
          local msgTF = box and box:child("messageTF")
          local b1 = box and box:child("button1")
          local b2 = box and box:child("button2")
          local ok3 = st ~= nil and #mbtns == 3
                      and st.title == ui.string("GUI:ExitMission")
                      and st.text == ui.string("GUI:AreYouSureYouWantToExitMessage")
                      and st.labels[1] == ui.string("APT:Quit")
                      and st.labels[2] == ui.string("GUI:RestartMission")
                      and st.labels[3] == ui.string("GUI:Resume")
          local stepX = (b1 and b2) and (b2.x - b1.x) or 0
          local midScaleY = mid and mid.scaleY or 1
          local msgPopulated = msgTF ~= nil and tostring(msgTF.text) == tostring(st and st.text)
          local okLayout = midScaleY >= 0.72 and midScaleY <= 0.84 and math.abs(stepX - 175) <= 1.5 and msgPopulated
          expect(ok3, string.format("Exit confirmation dialog has 3 retail buttons: [%s, %s, %s]",
                 tostring(st and st.labels[1]), tostring(st and st.labels[2]), tostring(st and st.labels[3])))
          expect(okLayout, string.format("Exit dialog matches 图例6-1 layout: midScaleY=%.3f stepX=%.1f msgPopulated=%s boxY=%.1f",
                 midScaleY, stepX, tostring(msgPopulated), box and box.y or -1))
          memo.testedLayoutAndEsc = true
          -- Test ESC dismisses only messagebox while keeping Pause Menu open
          ui.input.key("ESC", true, false)
          ui.input.key("ESC", false, false)
          expect(not messagebox.isOpen() and pausemenu.isOpen(), "pressing ESC closes Exit dialog and keeps Pause Menu open")
          return false
        end
        if memo.finalQuit then
          return false
        end
        if not messagebox.isOpen() then
          local eb = pausemenu.button("exitButton")
          if eb then
            click(eb.content)
          end
          return false
        end
        local mbtns = messagebox.buttons()
        if mbtns[1] and not memo.finalQuit then
          memo.finalQuit = click(mbtns[1].content)
        end
        return false
      end
      return game.mode() == "shell"
    end },

  { "Issue 13: Front-end screen transition after exiting mission fades over pure black (no stale 3D map)", 12000, function()
      if game.mode() ~= "shell" then
        return false
      end
      if not memo.startedShellGo then
        if shell.busy() then
          return false
        end
        local target = shell.current() == "main" and "tutorial" or "main"
        memo.shellTarget = target
        memo.startedShellGo = true
        local watchId
        watchId = ui.every(16, function()
          for _, nm in ipairs(ui.screens() or {}) do
            local sc = ui.screen(nm)
            if sc and sc.alpha and sc.alpha > 0.05 and sc.alpha <= 0.45 and not memo.snappedIssue13 then
              memo.snappedIssue13 = true
              memo.midFadeAlpha = sc.alpha
              if game.snapshot then
                game.snapshot("issue13_shell_midfade")
              end
              ui.cancel(watchId)
              return
            end
          end
          if not shell.busy() and memo.startedShellGo then
            ui.cancel(watchId)
          end
        end)
        local okGo = shell.go(target)
        expect(okGo == true, "Issue 13: triggered front-end page transition to " .. tostring(target))
        return false
      end
      if shell.busy() then
        return false
      end
      expect(shell.current() == memo.shellTarget and ui.screen("tacticalhud") == nil,
             string.format("Issue 13: front-end transition completed cleanly to %s (midFadeAlpha=%s)",
                           tostring(shell.current()), tostring(memo.midFadeAlpha)))
      return true
    end },
}

local current, waited = 1, 0
local timerId
timerId = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(timerId)
    print(string.format("verify_6issues: DONE (%d passed, %d failed)", passed, failed))
    ui.quit()
    return
  end
  waited = waited + 100
  local ok, done = pcall(st[3])
  if not ok then
    expect(false, st[1] .. ": " .. tostring(done))
    current, waited = current + 1, 0
  elseif done then
    expect(true, "STEP DONE: " .. st[1])
    current, waited = current + 1, 0
  elseif waited > st[2] then
    expect(false, "TIMEOUT: " .. st[1])
    current, waited = current + 1, 0
  end
end)
