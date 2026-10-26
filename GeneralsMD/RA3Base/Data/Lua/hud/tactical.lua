-- hud/tactical.lua -- OpenCNC (R7.6): the in-game interface (TacticalHUD), the controller of the screen "tacticalhud".
--
-- TacticalHUD is a frame of stages; its parts are movies of their own loaded into them (as TacticalHUD.swf does):
--   main.lowerSidebar.selectionDetails              TacticalHUDSelectionDetails
--   upperSidebarLayer.upperSidebar.mainCommandBar   TacticalHUDMainCommandBar   (the build tabs and buttons)
--   upperSidebarLayer.upperSidebar.radar            TacticalHUDRadar
--   upperSidebarLayer.upperSidebar.energyMeter      TacticalHUDEnergyMeter
--   upperSidebarLayer.upperSidebar.commandModeBar   TacticalHUDCommandModeBar
--   main.playerPowersBar                            TacticalHUDPlayerPowersBar  (the protocols)
--   main.specialPowerTimerDisplay                   TacticalHUDSpecialPowerTimers
--   main.expPanel                                   TacticalHUDExperiencePanel  (rank, protocol points)
--   main.ticker                                     HUDTickerPanel
-- Each part goes to the frame labelled with the player's faction ("Allies", "Soviet", "Japan") where it has one.
-- The build bar is hud/commandbar.lua, the power meter hud/energy.lua, the protocol bar hud/powers.lua, the experience
-- panel hud/experience.lua (its button opens the protocol store, hud/techstore.lua), the selection panel
-- hud/selection.lua, the radar hud/radar.lua, the superweapons' timers hud/timers.lua; aiming at the ground:
-- hud/aim.lua. Esc, when nothing else takes it (placing a building, aiming), opens the pause menu, hud/pausemenu.lua.
-- Once the game has ended for the local player, the end of the game is shown over it (hud/endgame.lua).
-- (R7.8) A replay played back: the replay control panel, igm_replayControlPanel, in main.replayControl (hud/replay.lua).
-- (R9.3) A network game: ENTER opens the chat (hud/chat.lua); while a player is not heard from, the disconnect screen
-- (hud/disconnect.lua).

local ui = require("ui")
local commandbar = require("hud.commandbar")
local energy = require("hud.energy")
local powers = require("hud.powers")
local experience = require("hud.experience")
local techstore = require("hud.techstore")
local selection = require("hud.selection")
local radar = require("hud.radar")
local timers = require("hud.timers")
local pausemenu = require("hud.pausemenu")
local endgame = require("hud.endgame")
local aim = require("hud.aim")
local replay = require("hud.replay")
local chat = require("hud.chat")
local disconnect = require("hud.disconnect")
local commandmodebar = require("hud.commandmodebar")

local hud = {}

local PARTS = {
  { "main.lowerSidebar.selectionDetails", "tacticalhudselectiondetails" },
  { "upperSidebarLayer.upperSidebar.mainCommandBar", "tacticalhudmaincommandbar" },
  { "upperSidebarLayer.upperSidebar.radar", "tacticalhudradar" },
  { "upperSidebarLayer.upperSidebar.energyMeter", "tacticalhudenergymeter" },
  { "upperSidebarLayer.upperSidebar.commandModeBar", "tacticalhudcommandmodebar" },
  { "main.playerPowersBar", "tacticalhudplayerpowersbar" },
  { "main.specialPowerTimerDisplay", "tacticalhudspecialpowertimers" },
  { "main.expPanel", "tacticalhudexperiencepanel" },
  { "main.ticker", "hudtickerpanel" },
}

-- what TacticalHUD.swf hides until the game wants it
local HIDDEN = { "shroud", "inputShield", "fadeSurface", "letterBoxLayer", "watermark", "main.voiceChatControl",
                 "main.replayControl", "main.observerControl", "main.telestratorControl", "main.coOpAIOrderPanel" }

local FACTIONS = { Allies = "Allies", Soviet = "Soviet", Japan = "Japan", FactionAllies = "Allies",
                   FactionSoviet = "Soviet", FactionJapan = "Japan" }

-- every clip down from obj that has the faction's frame goes there
local function toFaction(obj, faction, depth)
  if depth > 24 or obj.kind ~= "movieclip" then
    return
  end
  obj:gotoAndStop(faction)
  for _, child in ipairs(obj:children()) do
    toFaction(child, faction, depth + 1)
  end
end

function hud.faction()
  local p = game.player()
  return p and FACTIONS[p.side] or "Allies"
end

function hud.onShow(screen)
  hud.screen = screen
  hud.parts = {}
  for _, name in ipairs(HIDDEN) do
    local o = screen:find(name)
    if o then
      o.visible = false
    end
  end
  -- (R7.8) a replay: its control panel
  if game.replay() then
    local stage = screen:find("main.replayControl")
    if stage and stage:loadMovie("igm_replaycontrolpanel") then
      replay.attach(stage)
    end
  end
  for _, part in ipairs(PARTS) do
    local stage = screen:find(part[1])
    if stage then
      local loaded, why = stage:loadMovie(part[2])
      if loaded then
        hud.parts[part[2]] = stage
      else
        print("hud: cannot load " .. part[2] .. ": " .. tostring(why))
      end
    else
      print("hud: no stage " .. part[1])
    end
  end
  -- seen at once (TacticalHUD fades it in)
  local main = screen:child("main")
  if main then
    main.alpha = 1
  end
  local upper = screen:find("upperSidebarLayer")
  if upper then
    upper:gotoAndStop("_on")
  end
  local faction = hud.faction()
  for _, stage in pairs(hud.parts) do
    toFaction(stage, faction, 0)
  end
  local bar = hud.parts["tacticalhudmaincommandbar"]
  if bar then
    commandbar.attach(bar, function(obj)
      toFaction(obj, faction, 0)
    end)
  end
  energy.attach(hud.parts["tacticalhudenergymeter"])
  local skin = function(obj)
    toFaction(obj, faction, 0)
  end
  powers.attach(hud.parts["tacticalhudplayerpowersbar"], skin)
  selection.attach(hud.parts["tacticalhudselectiondetails"], skin, faction)
  radar.attach(hud.parts["tacticalhudradar"])
  commandmodebar.attach(hud.parts["tacticalhudcommandmodebar"], skin, faction, function()
    pausemenu.open()
  end)
  timers.attach(hud.parts["tacticalhudspecialpowertimers"])
  experience.attach(hud.parts["tacticalhudexperiencepanel"], function()
    if techstore.isOpen() then
      techstore.close()
    else
      techstore.open(faction, skin)
    end
  end)
end

-- the child of a clip at a depth (the parts' unnamed clips)
local function atDepth(obj, depth)
  for _, c in ipairs(obj:children()) do
    if c.depth == depth then
      return c
    end
  end
  return nil
end

-- the money: the resource display's text field (TacticalHUD's own: its clip at depth 3, the field in it)
local function showMoney(screen, money)
  local display = screen:find("upperSidebarLayer.upperSidebar.resourceDisplay")
  local holder = display and atDepth(display, 3)
  local field = holder and atDepth(holder, 1)
  if field and field.kind == "text" then
    field.text = tostring(money)
  end
end

function hud.onUpdate(screen, ms)
  local p = game.player()
  if p and p.money ~= hud.money then
    hud.money = p.money
    showMoney(screen, p.money)
  end
  commandbar.update(ms)
  energy.update()
  powers.update(ms)
  experience.update()
  selection.update(ms)
  radar.update(ms)
  commandmodebar.update()
  timers.update(ms)
  replay.update()
  endgame.update(ms, hud.faction())
  disconnect.update(ms)		-- (R9.3)
end

function hud.onKey(screen, key, down, repeated, shift, caps, ctrl, alt)
  -- (R9.3) a network game's chat: ENTER opens it (SHIFT: to the allies), its keys are its own while it is open
  if chat.key(key, down, repeated, shift, caps) then
    return true
  end
  if key == "ENTER" and down and not repeated and game.network() and not game.replay() then
    chat.open(shift)
    return true
  end
  if commandbar.key(key, down) or aim.key(key, down) or commandmodebar.key(key, down) then
    return true
  end
  -- (R11.3) the orders' keys (not in a replay: nothing to order)
  if not game.replay() and selection.key(key, down, repeated, ctrl, alt) then
    return true
  end
  if key == "ESC" then
    if down and not repeated then
      pausemenu.open()
    end
    return true
  end
  return false
end

function hud.onHide(screen)
  commandbar.detach()
  energy.detach()
  powers.detach()
  experience.detach()
  selection.detach()
  radar.detach()
  commandmodebar.detach()
  timers.detach()
  replay.detach()
  pausemenu.close()
  chat.close()
  disconnect.close()
  aim.cancel()
  if techstore.isOpen() then
    techstore.close()
  end
  hud.screen = nil
  hud.parts = nil
end

return hud
