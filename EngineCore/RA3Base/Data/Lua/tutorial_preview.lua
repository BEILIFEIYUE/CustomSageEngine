-- tutorial_preview.lua -- CustomSageEngine (Tutorial Module, T4 interactive acceptance showcase):
-- Runs the normal game interface (main.lua) so you can navigate Main Menu -> Tutorial -> pick any lesson -> BEGIN.
-- While inside a tutorial game, F5 .. F12 interactively cycle/toggle all in-game tutorial UI widgets for visual
-- inspection before T1-T3 map script execution is wired up:
--   F5: Toggle Tutorial Prompt Box (NotificationPopUp: DISPLAY_TUTORIAL_TEXT / HIDE_TUTORIAL_TEXT)
--   F6: Toggle World Unit InfoBox with Icon (ig_InfoBox: NAMED_SHOW_INFOBOX + AUA_Clearance_Upgrade1)
--   F7: Cycle 9-Slice HUD GadgetFlash & Button Disabling (igm_GadgetFlashStage)
--   F8: Add / Complete Primary & Bonus Mission Objectives (TacticalObjectiveIntroPopUp, On/Off-screen & Radar markers)
--   F9: Show Mission HotSpot ("Death From Above" EXECUTE popup) & Co-Commander Order Panel (Lesson 6)
--   F10: Toggle Letterbox + HIDE_UI with Radar VP6 Video (S00TH01.vp6)
--   F11: Fade Out to Black / Fade In from Black
--   F12: Mark current lesson completed & return to Tutorial Menu (simulating tutorial victory star!)

local ui = require("ui")
require("main")

local stepPrompt = 0
local infoOn = false
local flashMode = 0
local objStep = 0
local hsOn = false
local cineOn = false
local faded = false

local PROMPTS = {
  "SCRIPT:TUTORIAL_MOVECAMERA",
  "SCRIPT:TUTORIAL_ROTATECAMERA",
  "SCRIPT:TUTORIAL_SELECTUNITS",
  "SCRIPT:TUTORIAL_ATTACKMOVE",
}

local function mapCenter()
  local w, h = ui.viewport()
  local at = game.pick((w - 250) * 0.5, h * 0.5)
  if at and at.x and at.y then
    return at.x, at.y
  end
  local tut = game.tutorial()
  return (tut.mapMinX or 0) + (tut.mapWidth or 2000) * 0.5, (tut.mapMinY or 0) + (tut.mapHeight or 2000) * 0.5
end

local tactical = require("hud.tactical")
local origOnKey = tactical.onKey

tactical.onKey = function(screen, key, down, repeated, ...)
  if down and not repeated and game.mode() == "game" then
    local tut = game.tutorial and game.tutorial()
    if tut and tut.active then
      if key == "F5" then
        stepPrompt = (stepPrompt + 1) % (#PROMPTS + 1)
        if stepPrompt == 0 then
          game.tutorialConfigure { tutorialText = false }
        else
          game.tutorialConfigure { tutorialText = PROMPTS[stepPrompt] }
        end
        return true
      elseif key == "F6" then
        infoOn = not infoOn
        if infoOn then
          local cx, cy = mapCenter()
          game.tutorialConfigure {
            infoBox = { key = "demo_box", x = cx, y = cy, message = "SCRIPT:TUTORIAL_SELECTUNITS", image = "AUA_Clearance_Upgrade1" },
          }
        else
          game.tutorialConfigure { infoBox = { key = "demo_box", remove = true } }
        end
        return true
      elseif key == "F7" then
        flashMode = (flashMode + 1) % 3
        if flashMode == 1 then
          game.tutorialConfigure {
            stopFlashing = true,
            flashElements = { Radar = true, MainStructuresTab = true, EnergyMeter = true, OpenPlayerTechStoreButton = true },
            disableElements = { SellButton = true, RepairButton = true },
          }
        elseif flashMode == 2 then
          game.tutorialConfigure {
            stopFlashing = true,
            coopAIEnabled = true,
            flashElements = { SellButton = true, ThreatMeter = true, CoOpAIOrderPanel = true },
            disableElements = { SellButton = false, RepairButton = false },
          }
        else
          game.tutorialConfigure {
            stopFlashing = true,
            disableElements = { SellButton = false, RepairButton = false },
          }
        end
        return true
      elseif key == "F8" then
        local cx, cy = mapCenter()
        objStep = (objStep + 1) % 4
        if objStep == 1 then
          game.tutorialConfigure {
            objective = {
              id = "DemoObj1",
              title = "MISSIONOBJ:A01_OBJECTIVE_1",
              description = "MISSIONOBJ:A01_OBJECTIVE_1_DESC",
              category = "Attack",
              bonus = false,
              x = cx,
              y = cy,
              status = "active",
              popup = true,
            },
          }
        elseif objStep == 2 then
          game.tutorialConfigure {
            objective = {
              id = "DemoObj2",
              title = "MISSIONOBJ:A01_BONUSOBJECTIVE_1",
              description = "MISSIONOBJ:A01_BONUSOBJECTIVE_1_DESC",
              category = "Capture",
              bonus = true,
              x = cx + 900,
              y = cy + 900,
              status = "active",
              popup = true,
            },
          }
        elseif objStep == 3 then
          game.tutorialConfigure {
            objective = { id = "DemoObj1", status = "completed", popup = true },
          }
        else
          game.tutorialConfigure {
            objective = { id = "DemoObj2", status = "completed", popup = true },
          }
        end
        return true
      elseif key == "F9" then
        hsOn = not hsOn
        local cx, cy = mapCenter()
        game.tutorialConfigure {
          coopAIEnabled = true,
          hotSpot = {
            id = "HOTSPOT:TwinbladeAttack",
            title = "HOTSPOT:T06_SEND_TWINBLADES",
            description = "HOTSPOT:T06_SEND_TWINBLADES_DESC",
            x = cx,
            y = cy,
            visible = hsOn,
          },
        }
        return true
      elseif key == "F10" then
        cineOn = not cineOn
        if cineOn then
          game.tutorialConfigure {
            letterbox = true,
            letterboxRadar = true,
            uiHidden = true,
            radarMovie = "S00TH01",
          }
        else
          game.tutorialConfigure {
            letterbox = false,
            uiHidden = false,
          }
        end
        return true
      elseif key == "F11" then
        faded = not faded
        if faded then
          game.tutorialConfigure { fadeToBlack = 0.8 }
        else
          game.tutorialConfigure { fadeIn = 0.8 }
        end
        return true
      elseif key == "F12" then
        if tut.lesson and tut.lesson >= 1 then
          game.setTutorialCompleted(tut.lesson, true, false)
        end
        game.exitGame()
        return true
      end
    end
  end
  if origOnKey then
    return origOnKey(screen, key, down, repeated, ...)
  end
  return false
end
