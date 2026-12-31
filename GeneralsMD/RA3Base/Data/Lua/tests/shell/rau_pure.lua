-- tests/shell/rau_pure.lua -- CustomSageEngine: Switch 1 (Pure RAU standalone front-end UI) test:
--
--   customsageengine.exe ... -raugame <RAU dir> -win -xres 1280 -yres 720 -ra3ui tests/shell/rau_pure
--
-- Verifies Uprising's 7-heading main menu (no Versus / LAN / Online, ComLink hidden, Tutorial open,
-- top-level Skirmish button, personalityImageMC hero image loaded) and navigation to Skirmish.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local skirmish = require("shell.skirmish")
local engagingload = require("shell.engagingload")
local pausemenu = require("hud.pausemenu")
local radar = require("hud.radar")

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("rau_pure: " .. (ok and "PASS " or "FAIL ") .. text)
  return ok
end

local function finish()
  print(string.format("rau_pure: %d passed, %d failed", passed, failed))
  ui.quit()
end

ui.after(300, function()
  expect(game.uprisingMode() == "pure", "game.uprisingMode() is 'pure'")
  expect(shell.current() == "main", "main menu is shown")
  expect(ui.screen("feg_m_comlink") == nil, "ComLink overlay is hidden in pure RAU")
  expect(shell.has("lanlobby") == false and shell.has("lansetup") == false, "LAN / multiplayer screens disabled in pure RAU")

  local screen = ui.screen("feg_m_mainmenu3d")
  expect(screen ~= nil, "feg_m_mainmenu3d loaded")
  local pClip = screen and screen:child("personalityImageMC")
  expect(pClip ~= nil and pClip.visible and pClip.image ~= nil and pClip.image ~= "",
         "personalityImageMC visible with Uprising hero image (" .. tostring(pClip and pClip.image) .. ")")

  expect(#mainmenu.HEADINGS == 7, "7 Uprising main menu headings")
  expect(mainmenu.HEADINGS[1].label == "$Tutorial_MenuButton" and mainmenu.HEADINGS[1].enabled == true,
         "heading 1 Tutorial is enabled")
  expect(mainmenu.HEADINGS[2].label == "$Campaign_MenuButton" and #mainmenu.HEADINGS[2].items == 5,
         "heading 2 Campaign has 5 Uprising items")
  expect(mainmenu.HEADINGS[2].items[1].enabled == true
         and mainmenu.HEADINGS[2].items[2].enabled == true
         and mainmenu.HEADINGS[2].items[3].enabled == true
         and mainmenu.HEADINGS[2].items[5].enabled == true,
         "Campaign Recap Video, New, Load and Chapters sub-items are enabled")
  expect(mainmenu.HEADINGS[3].label == "$Scenario_MenuButton" and mainmenu.HEADINGS[3].enabled == true,
         "heading 3 Commander's Challenge ($Scenario_MenuButton) is enabled")
  expect(mainmenu.HEADINGS[4].label == "$Skirmish_MenuButton" and mainmenu.HEADINGS[4].enabled == true and mainmenu.HEADINGS[4].items == nil,
         "heading 4 Skirmish is top-level enabled button (no Versus/LAN/Online)")
  expect(mainmenu.HEADINGS[5].label == "$Profiles_MenuButton" and #mainmenu.HEADINGS[5].items == 3,
         "heading 5 Profiles has 3 Uprising items (no Stats)")

  ui.after(200, function()
    -- Clicking the Tutorial heading (#1) opens the lessons
    local menu = mainmenu.menu()
    local tutHit = menu and menu:hitRegion(1)
    if tutHit then
      local x0, y0, x1, y1 = tutHit:bounds()
      if x0 then
        ui.input.move((x0 + x1) / 2, (y0 + y1) / 2)
        ui.input.click((x0 + x1) / 2, (y0 + y1) / 2)
      end
    end
    ui.after(1500, function()
    expect(shell.current() == "tutorial" and #(game.tutorials() or {}) == 6, "Tutorial opens the six lessons (" .. tostring(shell.current()) .. ")")
    shell.go("main")
    ui.after(1500, function()
    menu = mainmenu.menu()

    -- Clicking top-level Skirmish heading (#4) navigates directly to skirmish
    local skHit = menu and menu:hitRegion(4)
    if skHit then
      local x0, y0, x1, y1 = skHit:bounds()
      if x0 then
        ui.input.move((x0 + x1) / 2, (y0 + y1) / 2)
        ui.input.click((x0 + x1) / 2, (y0 + y1) / 2)
      end
    end

    ui.after(450, function()
      expect(shell.current() == "skirmish", "top-level Skirmish opens skirmish setup screen")
      local factions = game.factions()
      local playable = 0
      for _, f in ipairs(factions) do
        if f.template >= 0 then
          playable = playable + 1
        end
      end
      expect(playable == 3, "3 playable factions in pure RAU (" .. tostring(playable) .. ")")
      local hasEp1Map = false
      local ep1MapIdx = nil
      local sui = skirmish.ui()
      local mapMenu = sui and sui.map
      for idx, m in ipairs(skirmish.maps() or {}) do
        if m.name and m.name:lower():find("map_mp_6_feasel1_ep1", 1, true) then
          hasEp1Map = true
          ep1MapIdx = idx
          break
        elseif m.name and m.name:lower():find("_ep1", 1, true) then
          hasEp1Map = true
        end
      end
      expect(hasEp1Map, "Uprising *_ep1 maps available in skirmish map list")

      -- Select Apocalypse Mountain (map_mp_6_feasel1_ep1) if present and launch live skirmish
      if mapMenu and ep1MapIdx then
        mapMenu:select(ep1MapIdx)
        if mapMenu.onChange then
          mapMenu.onChange(mapMenu, ep1MapIdx, mapMenu.values and mapMenu.values[ep1MapIdx])
        end
      end
      if sui and sui.play and sui.play.content then
        local bx0, by0, bx1, by1 = sui.play.content:bounds()
        if bx0 then
          ui.input.move((bx0 + bx1) / 2, (by0 + by1) / 2)
          ui.input.click((bx0 + bx1) / 2, (by0 + by1) / 2)
        end
      end

      local checkedLoad, checkedHud = false, false
      local waitedMs = 0
      local pollId
      pollId = ui.every(50, function()
        waitedMs = waitedMs + 50
        if not checkedLoad and shell.current() == "engagingload" then
          local u = engagingload.ui()
          if u and u.titleTF and u.descTF and u.promptTF then
            checkedLoad = true
            expect((u.titleTF.y or 999) < 100 and (u.descTF.y or 0) > 100 and (u.descTF.y or 999) < 500
                   and (u.promptTF.y or 0) > 500,
                   string.format("engagingload field positions: title y=%.1f, desc y=%.1f, prompt y=%.1f",
                                 u.titleTF.y or -1, u.descTF.y or -1, u.promptTF.y or -1))
            expect(u.titleTF.text ~= "" and u.descTF.text ~= "" and u.promptTF.text ~= ""
                   and u.titleTF.text ~= u.descTF.text and u.descTF.text ~= u.promptTF.text,
                   "engagingload title, left briefing description, and bottom prompt are distinct")
          end
        end
        if not checkedHud and game.mode() == "game" and ui.screen("tacticalhud") ~= nil and radar.isOpen() then
          checkedHud = true
          ui.cancel(pollId)
          local hudScr = ui.screen("tacticalhud")
          local upper = hudScr and hudScr:find("upperSidebarLayer")
          local extraVisible = 0
          for _, c in ipairs((upper and upper:children()) or {}) do
            if c.name ~= "upperSidebar" and c.visible then
              extraVisible = extraVisible + 1
            end
          end
          expect(extraVisible == 0, "Yuriko psionic radar overlay in upperSidebarLayer is hidden (" .. extraVisible .. ")")

          expect(pausemenu.open(), "open in-game pause menu")
          ui.after(200, function()
            local pScr = ui.screen("igm_pausemenu")
            local bg = pScr and pScr:child("backgroundMC")
            expect(bg ~= nil and #bg:children() >= 3,
                   "pause menu backgroundMC loaded igm_pausemenushared top/bottom banners (" .. tostring(bg and #bg:children()) .. ")")
            local mapTF = nil
            for _, o in ipairs((pScr and pScr:children()) or {}) do
              if o.kind == "text" and (o.y or 0) > 80 then
                mapTF = o
                break
              end
            end
            expect(mapTF ~= nil and mapTF.text ~= "" and not mapTF.text:find("^%$"),
                   "pause menu map title resolved: " .. tostring(mapTF and mapTF.text))
            local muteCross = pScr and pScr:find("skirmishMC.playerListMC.0.muteButtonMC.muteMC")
            expect(muteCross ~= nil and not muteCross.visible, "unmuted player speaker icon has muteMC cross hidden")
            ui.after(150, finish)
          end)
          return
        end
        if waitedMs > 45000 then
          ui.cancel(pollId)
          expect(false, "timed out waiting for live skirmish HUD in rau_pure")
          finish()
        end
      end)
    end)
    end)
    end)
  end)
end)
