-- hud/tactical.lua -- CustomSageEngine (R7.6): the in-game interface (TacticalHUD), the controller of the screen "tacticalhud".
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
-- (R11.3) Red Alert 3's keys (its DefaultHotKeys, by slot): each part takes its own (the orders, the ability, the
-- subgroups and the rally point: hud/selection.lua; the pages and buttons: hud/commandbar.lua; sell and repair:
-- hud/commandmodebar.lua; the protocols: hud/powers.lua); here the chat (ENTER, BACKSPACE), the protocol store (`), the
-- interface hidden (END) and the pause menu (ESC). The rest is the engine's (GameClient/RA3HotKeys.h).
-- (R11.3) The selection panel's planning mode (CTRL with Z, GameClient/RA3Plan.h) and unit profile (the dialog
-- igm_UnitIntroDialog over it: hud/unitintro.lua).
-- (E182 12-07, the interface package no. 6: claude_docs/pkg_ui_1206.md) The tooltip: the movie helpbox in TacticalHUD's helpBox
-- layer (hud/helpbox.lua); the build bar, the selection panel, the protocol bar and the power meter give it what the mouse is on.

local ui = require("ui")
local commandbar = require("hud.commandbar")
local energy = require("hud.energy")
local powers = require("hud.powers")
local experience = require("hud.experience")
local techstore = require("hud.techstore")
local unitintro = require("hud.unitintro")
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
local helpbox = require("hud.helpbox")   -- (E182 12-07, the interface package) the tooltip
local tutorial = require("hud.tutorial")
local allysignals = require("hud.allysignals")
local objectives = require("hud.objectives")
local yuriko = require("hud.yuriko")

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
                   FactionSoviet = "Soviet", FactionJapan = "Japan",
                   RAUAllies = "Allies", RAUSoviet = "Soviet", RAUJapan = "Japan",
                   FactionRAUAllies = "Allies", FactionRAUSoviet = "Soviet", FactionRAUJapan = "Japan",
                   Yuriko = "Yuriko", FactionYuriko = "Yuriko" }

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
  -- CustomSageEngine (E264 12-15: the user's report, the build bar's tabs in the Allies' pictures; the movies' data, E2) the clips made while
  -- the interface is there go to the player's faction's frame as they are made, as their own scripts do: the tabs, the sub-tabs and
  -- the buttons make theirs anew at each of their states, after toFaction below went over what was there.
  -- CSE_RA3_HUD_CLIP_SKIN_OLD=1: only toFaction, as before
  ui.skin(hud.faction())
  -- (2026-10-28) the money shown afresh: the field of a new screen has the movie's own text ("1000000"), and the
  -- money of the game before was kept here (the second game of a run showed 1000000 when it started with as much)
  hud.money = nil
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
    -- Uprising's TacticalHUD places an unnamed Yuriko campaign psionic radar overlay clip at depth 21 on _fadeIn/_on; its own code
    -- hides it for the other factions
    for _, c in ipairs(upper:children()) do
      if c.name ~= "upperSidebar" then
        c.visible = yuriko.is(hud.faction())
      end
    end
  end
  local faction = hud.faction()
  for _, stage in pairs(hud.parts) do
    toFaction(stage, faction, 0)
  end
  -- CustomSageEngine (E262 12-14: the tester's report 4, the user's 12-13 "the radar's frame"; the movie's data, E2: TacticalHUD's own
  -- upperSidebarLayer.upperSidebar.sidebarFrame, the frame round the radar and the build bar, has the factions' frames, the only clip
  -- of the screen itself that has; its own script goes to the faction's, E1) the screen's own frame too, not only the parts loaded
  -- into it. game.hudFrameSkin() false (CSE_RA3_HUD_FRAME_SKIN_OLD=1): left at its first frame (the Allies'), as before
  if game.hudFrameSkin and game.hudFrameSkin() then
    local frame = screen:find("upperSidebarLayer.upperSidebar.sidebarFrame")
    if frame then
      toFaction(frame, faction, 0)
    end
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
  powers.attach(hud.parts["tacticalhudplayerpowersbar"], skin, faction)
  selection.attach(hud.parts["tacticalhudselectiondetails"], skin, faction)
  radar.attach(hud.parts["tacticalhudradar"], skin, faction)   -- (E262 12-14: the cover's pictures at the faction's frame, hud/radar.lua)
  commandmodebar.attach(hud.parts["tacticalhudcommandmodebar"], skin, faction, function()
    pausemenu.open()
  end)
  timers.attach(hud.parts["tacticalhudspecialpowertimers"])
  -- the protocol store: the experience panel's button, (R11.3) the OpenPlayerTechStore key (` ) open or close it
  hud.toggleStore = function(viaHotkey)
    if tutorial.isElementDisabled("OpenPlayerTechStoreButton") then
      return
    end
    local p = game.player()
    if techstore.isOpen() then
      if viaHotkey and techstore.confirm and (not game.ruleSwitch or game.ruleSwitch("CSE_RA3_TECHSTORE_MULTI_CONFIRM_OLD")) then
        techstore.confirm()
      else
        techstore.close()
      end
    elseif p and not p.observer then
      techstore.open(faction, skin)
    end
  end
  experience.attach(hud.parts["tacticalhudexperiencepanel"], hud.toggleStore)
  if yuriko.is(faction) then
    yuriko.place(screen)
    if hud.parts["tacticalhudexperiencepanel"] then
      yuriko.experience(hud.parts["tacticalhudexperiencepanel"])
    end
  end
  objectives.attach(screen, hud.parts["tacticalhudradar"])
  tutorial.attach(screen, skin, faction)
  allysignals.attach(screen, hud.parts["tacticalhudradar"])
  -- (E182 12-07, the interface package: PT6-C1) the tooltip's movie in the helpBox layer (over the rest; not one of the parts:
  -- it has no faction frames)
  local helpStage = screen:find("main.helpBox")   -- (E193: main's child, depth 27)
  if helpStage and helpStage:loadMovie("helpbox") then
    helpbox.attach(helpStage)
  else
    print("hud: cannot load helpbox")
  end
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
  if yuriko.is(hud.faction()) and hud.parts and hud.parts["tacticalhudselectiondetails"] then
    yuriko.panel(hud.parts["tacticalhudselectiondetails"])
  end
  radar.update(ms)
  commandmodebar.update()
  timers.update(ms)
  replay.update()
  endgame.update(ms, hud.faction())
  disconnect.update(ms)		-- (R9.3)
  helpbox.update(ms)		-- (E182 12-07)
  objectives.update(ms)
  tutorial.update(ms)
  allysignals.update()
end

-- (R11.3) ToggleHUD (END): the interface hidden, or shown again
function hud.toggle()
  local screen = hud.screen
  if screen and screen.alive then
    screen.visible = not screen.visible
  end
end

-- (R11.3) slot: the key's in Red Alert 3's DefaultHotKeys (GameClient/RA3HotKeys.h); what the interface does not take
-- goes to the engine's key map (selecting, groups, scatter, the camera...)
function hud.onKey(screen, key, down, repeated, shift, caps, ctrl, alt, slot)
  -- (R9.3) a network game's chat: ENTER opens it (ChatWithEveryone), BACKSPACE (ChatWithAllies) or SHIFT with ENTER to
  -- the allies; its keys are its own while it is open
  if chat.key(key, down, repeated, shift, caps) or allysignals.key(key, down, repeated, shift, caps) then
    return true
  end
  if tutorial.onKey(key, down, repeated, slot) then
    return true
  end
  local chatSlot = slot == "ChatWithEveryone" or slot == "ChatWithAllies" or (key == "ENTER" and shift)
  if chatSlot and game.network() and not game.replay() then
    if down and not repeated then
      chat.open(slot == "ChatWithAllies" or (key == "ENTER" and shift))
    end
    return true
  end
  if commandbar.key(key, down) or aim.key(key, down) or commandmodebar.key(key, down) then
    return true
  end
  -- (R11.3) the orders', the build bar's, the command modes', the protocols' keys (not in a replay: nothing to order)
  if not game.replay() then
    if selection.key(key, down, repeated, ctrl, alt, slot) or commandbar.hotKey(slot, down, repeated) or
       commandmodebar.hotKey(slot, down, repeated) or powers.hotKey(slot, down, repeated) then
      return true
    end
    if slot == "OpenPlayerTechStore" then
      if down and not repeated and hud.toggleStore then
        hud.toggleStore(true)
      end
      return true
    end
  end
  if slot == "ToggleHUD" then
    if down and not repeated then
      hud.toggle()
    end
    return true
  end
  if key == "ESC" or slot == "OpenPauseScreen" then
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
  objectives.detach()
  tutorial.detach()
  allysignals.detach()
  helpbox.detach()		-- (E182 12-07)
  if techstore.isOpen() then
    techstore.close()
  end
  if unitintro.isOpen() then
    ui.hide("igm_unitintrodialog")
  end
  ui.skin(nil)   -- (E264 12-15)
  hud.screen = nil
  hud.parts = nil
  hud.toggleStore = nil
end

return hud
