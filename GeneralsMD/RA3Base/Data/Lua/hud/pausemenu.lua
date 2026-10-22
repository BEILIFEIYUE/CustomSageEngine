-- hud/pausemenu.lua -- OpenCNC (R7.6): the pause menu (igm_pauseMenu), over the in-game interface; Esc opens it
-- (hud/tactical.lua: when nothing else takes the key) and closes it again.
--
-- The screen, and what its class did (done here): its mode "Skirmish" (skirmishMC shown; campaignMC, the campaign's
-- objectives, hidden); the buttons (std_MouseButton, cafe/button.lua) RESUME, SETTINGS, LOAD, SAVE, QUIT; "missionMap"
-- the battlefield overview; skirmishMC.playerListMC's lines "0" .. "5", one for each player (not the observers): name
-- (nameMC.nameTF),
-- colour (colorMC.colorMC), faction (factionMC at "Allies", "Soviet", "Japan" or "Random"), status (statusMC.statusTF:
-- GUI:PlayerDead once defeated), mute button (muteButtonMC: "_disabled" for the computer's players); lines with no
-- player hidden.
-- Here: RESUME and Esc close it; QUIT leaves the game for the front end (game.exitGame, R7.7); SETTINGS, LOAD and SAVE
-- are disabled (the settings come with the front end; Red Alert 3's saved games are not supported). The battlefield
-- overview is the radar (obj.surface = "radar" on missionMap, sized to its frame). Against the computer the game
-- stops while the menu is open (game.pause).
--
-- pausemenu.open(); pausemenu.close(); pausemenu.isOpen(); pausemenu.button(name) -> the button (cafe/button.lua);
-- pausemenu.players() -> the players it lists (game.players() but the observers).

local ui = require("ui")
local cafe = require("cafe.button")

local pausemenu = {}

local SCREEN = "igm_pausemenu"
local LINES = 6
local MAP = { x = 224, y = 154, width = 440, height = 456 }	-- (the overview's frame: 222 .. 666, 150 .. 614)
local FACTIONS = { Allies = "Allies", Soviet = "Soviet", Japan = "Japan", FactionAllies = "Allies",
                   FactionSoviet = "Soviet", FactionJapan = "Japan" }

local s = nil	-- while it is open

local function setText(field, text)
  if field and field.kind == "text" then
    field.text = text
  end
end

-- the players in the game (not its observers)
function pausemenu.players()
  local out = {}
  for _, p in ipairs(game.players()) do
    if not p.observer then
      out[#out + 1] = p
    end
  end
  return out
end

local function players(screen)
  local list = screen:find("skirmishMC.playerListMC")
  local ps = pausemenu.players()
  for i = 0, LINES - 1 do
    local line = list and list:child(tostring(i))
    local p = ps[i + 1]
    if line then
      line.visible = p ~= nil
      if p then
        setText(line:find("nameMC.nameTF"), p.name)
        setText(line:find("statusMC.statusTF"), p.defeated and (ui.string("GUI:PlayerDead") or "Defeated") or "")
        local color = line:find("colorMC.colorMC")
        if color then
          color.color = (p.color or 0xffffff) % 0x1000000
        end
        local faction = line:child("factionMC")
        if faction then
          faction:gotoAndStop(FACTIONS[p.side] or "Random")
        end
        local mute = line:child("muteButtonMC")
        if mute then
          mute:gotoAndStop(p.human and p.index ~= game.localPlayer() and "_up" or "_disabled")
        end
      end
    end
  end
end

local controller = {}

function controller.onShow(screen)
  s = { screen = screen, buttons = {} }
  local campaign = screen:child("campaignMC")
  if campaign then
    campaign.visible = false
  end
  local skirmish = screen:child("skirmishMC")
  if skirmish then
    skirmish.visible = true
  end
  local buttons = {
    { "resumeButton", "GUI:TacticalPauseDialogResumeButton", function() pausemenu.close() end },
    { "settingsButton", "GUI:TacticalPauseDialogOptionsButton" },
    { "loadButton", "GUI:TacticalPauseDialogLoadButton" },
    { "saveButton", "GUI:TacticalPauseDialogSaveButton" },
    { "exitButton", "GUI:TacticalPauseDialogExitMissionButton", function() game.exitGame() end },
  }
  for _, b in ipairs(buttons) do
    local made = cafe.make(screen:child(b[1]), b[2], b[3])
    if made then
      made:enable(b[3] ~= nil)
      s.buttons[b[1]] = made
    end
  end
  local map = screen:child("missionMap")
  if map then
    map.x, map.y = MAP.x, MAP.y
    map.scaleX, map.scaleY = MAP.width / 100, MAP.height / 100
    map.surface = "radar"
  end
  players(screen)
  s.paused = game.pause(true) == true
end

function controller.onUpdate(screen, ms)
  if s then
    players(screen)
  end
end

function controller.onKey(screen, key, down)
  if key == "ESC" then
    if down then
      pausemenu.close()
    end
    return true
  end
  return false
end

function controller.onHide(screen)
  if s and s.paused then
    game.pause(false)
  end
  s = nil
end

function pausemenu.open()
  if s then
    return true
  end
  return ui.show(SCREEN, nil, controller) ~= nil
end

function pausemenu.close()
  if s then
    ui.hide(SCREEN)
  end
end

function pausemenu.isOpen()
  return s ~= nil
end

function pausemenu.button(name)
  return s and s.buttons[name]
end

return pausemenu
