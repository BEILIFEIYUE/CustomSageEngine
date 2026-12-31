-- hud/commandmodebar.lua -- CustomSageEngine (R10.2): the command mode bar of the in-game interface, TacticalHUDCommandModeBar,
-- which hud/tactical.lua loads into upperSidebar.commandModeBar: the three buttons under the radar.
--
-- The movie, and what its scripts did (done here): each of "repairButton", "sellButton", "pauseButton" has three stages,
-- "buttonStage" (the export "RA3CommandModeButtonClip": the button, at "_up", "_over", "_down", "_disabled"),
-- "backgroundStage" (nothing) and "imageStage" (the export <image>Normal, or <image>Highlighted while its mode is on:
-- RepairButton, SellButton, ObjectivesButton; at the same state label; the faction's frame inside). A click calls the
-- game (OnClicked).
-- Here: repair and sell are modes of the interface's (as Red Alert 3's): the mouse over the world shows the mode's
-- cursor (the faction's sell cursor; "can't" over what cannot be sold or repaired), a left click on one's own building
-- sells it or turns its repair on or off (game.sell, game.repair), the mode stays on; the right button, Esc or the
-- button again end it. The third button (objectives) opens the pause menu, which shows the objectives in a skirmish.
--
-- commandmodebar.attach(stage, skin, faction, onObjectives); commandmodebar.update(); commandmodebar.detach();
-- commandmodebar.mode() -> "sell", "repair" or nil; commandmodebar.setMode(mode); commandmodebar.key(name, down);
-- (R11.3) commandmodebar.hotKey(slot, down, repeated) -> whether it took Red Alert 3's key (SellMode, ToggleRepairMode);
-- commandmodebar.button(name) -> the button clip (tests).

local ui = require("ui")
local helpbox = require("hud.helpbox")   -- (E225 12-11, UI-1) the buttons' help boxes

local commandmodebar = {}

local BUTTONS = {
  { name = "repairButton", image = "RepairButton", mode = "repair" },
  { name = "sellButton", image = "SellButton", mode = "sell" },
  { name = "pauseButton", image = "ObjectivesButton" },
}

-- CustomSageEngine (E225 12-11, UI-1: the playtest 12-09 issue 7; UI6-12 "sell / repair") the buttons' boxes: the data's MouseOverHelp
-- (Data/UI/Mouse/Settings.xml: UIMouseTacticalToggleRepairModeButton, UIMouseTacticalSellModeButton, the mission menu's PauseButton;
-- E2), their hot keys (UIMouseHUDElementHotKeyGate: RepairButton ToggleRepairMode, SellButton SellMode; E2); at the bar's helpSite
-- (top right, E2)
local HELP = {
  repairButton = { "NAME:RepairMode", "DESC:RepairMode", "ToggleRepairMode" },
  sellButton = { "NAME:SellMode", "DESC:SellMode", "SellMode" },
  pauseButton = { "NAME:PauseButton", "DESC:PauseButton" },
}

local s = nil

local function state(b)
  if not b.enabled then
    return "_disabled"
  end
  if b.down and b.over then
    return "_down"
  end
  if b.over then
    return "_over"
  end
  return "_up"
end

-- the button's image for its state and whether its mode is on
local function show(b)
  local selected = b.def.mode ~= nil and s.mode == b.def.mode
  local want = b.def.image .. (selected and "Highlighted" or "Normal")
  if b.imageName ~= want then
    if b.image and b.image.alive then
      b.image:remove()
    end
    b.image = b.imageStage:attach(want, "clip")
    b.imageName = want
    if b.image and s.skin then
      s.skin(b.image)
    end
  end
  local label = state(b)
  if b.label ~= label then
    b.label = label
    if b.hit then
      b.hit:gotoAndStop(label)
    end
    if b.image then
      b.image:gotoAndStop(label)
      -- (the faction's frame inside the state's: the state label went back to its own frames)
      if s.skin then
        s.skin(b.image)
      end
      b.image:gotoAndStop(label)
    end
  end
end

local function showAll()
  for _, b in ipairs(s.buttons) do
    b.label = nil
    show(b)
  end
end

-- what the mode can be done to at a window point: the object, and whether it can
local function target(x, y)
  local at = game.pick(x, y)
  local o = at.object and game.object(at.object)
  if o and s.mode == "repair" and o.owner ~= game.localPlayer() and o.structure then
    return o, o.repairable == true     -- (an ally's, for one's own money)
  end
  if not o or o.owner ~= game.localPlayer() or not o.structure then
    return o, false
  end
  if s.mode == "sell" then
    return o, o.sellable and not o.underConstruction and not o.selling   -- (R10.14) not a tech building (NOT_SELLABLE)
  end
  return o, not o.selling and o.health < o.maxHealth
end

local CURSORS = {
  sell = { Allies = "SellAllies", Soviet = "SellSoviet", Japan = "SellJapan" },
  cantSell = { Allies = "CantSellAllies", Soviet = "CantSellSoviet", Japan = "CantSellJapan" },
}

-- the marks for one's allies (GameLogic/RA3AllySignals.h; B10C10, B13140, E1): on the object under the mouse that takes one, else at
-- the place
local function signalled(x, y)
  local at = game.pick(x, y)
  return at, at.object and game.signalTakes(at.object) and at.object or nil
end

local function cursorAt(x, y)
  local chainOn = not game.ruleSwitch or game.ruleSwitch("CSE_RA3_TACTICAL_CURSOR_CHAIN_OLD")
  local hudResetOn = not game.ruleSwitch or game.ruleSwitch("CSE_RA3_HUD_CURSOR_RESET_OLD")
  if (chainOn and ui.hover and ui.hover()) or (hudResetOn and game.mouseOverHud and game.mouseOverHud()) then
    ui.cursor(nil)
    return
  end
  if s.mode == "signal" then
    local _, on = signalled(x, y)
    ui.cursor(on and "PlaceMpBeaconAttached" or "PlaceMpBeacon")
    return
  end
  local _, can = target(x, y)
  if game.tacticalCursor and (not game.ruleSwitch or game.ruleSwitch("CSE_RA3_TACTICAL_CURSORS_OLD")) then
    local c = game.tacticalCursor(s.mode == "sell" and "sell" or "repair", s.faction, can)
    if c then
      ui.cursor(c)
      return
    end
  end
  if s.mode == "sell" then
    ui.cursor((can and CURSORS.sell or CURSORS.cantSell)[s.faction] or "SellAllies")
  else
    ui.cursor(can and "DoRepair" or "CantRepair")
  end
end

local function rmbScrollAllowed()
  return game and game.uiInputCamLetterbox and game.uiInputCamLetterbox() == true
end

local function rmbDragExceeded(rd, x, y)
  if not rd then
    return false
  end
  local tol = (game and game.dragTolerance and game.dragTolerance()) or 25
  local dx, dy = x - rd.x, y - rd.y
  return dx * dx + dy * dy > tol * tol
end

local function input(event, x, y)
  if not s or not s.mode then
    return false
  end
  if event == "move" then
    if s.rightDown and rmbDragExceeded(s.rightDown, x, y) then
      s.rightDown.dragged = true
    end
    cursorAt(x, y)
    return false
  elseif event == "press" then
    return true
  elseif event == "rightPress" then
    if rmbScrollAllowed() then
      s.rightDown = { x = x, y = y, dragged = false }
      return false
    end
    return true
  elseif event == "rightRelease" then
    if rmbScrollAllowed() then
      local rd = s.rightDown
      s.rightDown = nil
      if not rd or rd.dragged or rmbDragExceeded(rd, x, y) then
        return false
      end
    end
    commandmodebar.setMode(nil)
    return true
  elseif event == "release" and s.mode == "signal" then
    local at, on = signalled(x, y)
    if at.x then
      game.signal(at.x, at.y, on)
    end
    return true
  elseif event == "release" then
    local o, can = target(x, y)
    if o and can then
      if s.mode == "sell" then
        game.sell(o.id)
      else
        game.repair(o.id)
      end
    else
      ui.sound("GuiDisabledCommandButtonClick")
    end
    cursorAt(x, y)
    return true
  end
  return false
end

local function lost()
  if s then
    s.mode = nil
    ui.cursor(nil)
    showAll()
  end
end

function commandmodebar.setMode(mode)
  if not s then
    return
  end
  if mode == s.mode then
    return
  end
  if mode then
    s.mode = mode
    ui.capture(input, lost)
    local x, y = ui.mouse()
    cursorAt(x, y)
  else
    s.mode = nil
    ui.capture(nil)
    ui.cursor(nil)
  end
  showAll()
end

function commandmodebar.mode()
  return s and s.mode
end

function commandmodebar.attach(stage, skin, faction, onObjectives)
  commandmodebar.detach()
  if not stage then
    return false
  end
  s = { stage = stage, skin = skin, faction = faction or "Allies", buttons = {}, onObjectives = onObjectives }
  for _, def in ipairs(BUTTONS) do
    local clip = stage:child(def.name)
    local buttonStage = clip and clip:child("buttonStage")
    local imageStage = clip and clip:child("imageStage")
    if buttonStage and imageStage then
      local b = { def = def, clip = clip, imageStage = imageStage, enabled = true }
      b.hit = buttonStage:attach("RA3CommandModeButtonClip", "clip")
      local listen = b.hit or clip
      listen:on("enter", function()
        local h = HELP[def.name]   -- (E225 12-11)
        if h then
          helpbox.enter(listen, function()
            local spec = s and helpbox.panelSpec(h[1], h[2], h[3])
            if spec then
              spec.anchor = helpbox.siteAnchor(s.stage:child("helpSite"))
            end
            return spec
          end)
        end
        b.over = true
        show(b)
      end)
      listen:on("leave", function()
        helpbox.leave(listen)   -- (E225 12-11)
        b.over = false
        show(b)
      end)
      listen:on("press", function()
        b.down = true
        show(b)
      end)
      listen:on("releaseOutside", function()
        b.down = false
        show(b)
      end)
      listen:on("click", function()
        b.down = false
        show(b)
        if not b.enabled then
          if not game.ruleSwitch or game.ruleSwitch("CSE_RA3_STORE_FLASH_OLD") then
            ui.sound("GuiFixedButtonClick")
          end
          return
        end
        ui.sound("GuiFixedButtonClick")
        if def.mode then
          commandmodebar.setMode(s.mode ~= def.mode and def.mode or nil)
        elseif s.onObjectives then
          commandmodebar.setMode(nil)
          s.onObjectives()
        end
      end)
      s.buttons[#s.buttons + 1] = b
      show(b)
    end
  end
  return true
end

function commandmodebar.update()
  if not s or not s.stage.alive then
    return
  end
  -- (an observer or a replay gives no orders)
  local p = game.player()
  local enabled = p ~= nil and not p.observer and not game.replay()
  local tut = require("hud.tutorial")
  for _, b in ipairs(s.buttons) do
    local tutBlocked = tut ~= nil and tut.isElementDisabled ~= nil and tut.isElementDisabled(b.def.name)
    local want = (enabled or b.def.mode == nil) and not tutBlocked
    if b.enabled ~= want then
      b.enabled = want
      show(b)
    end
    if tutBlocked and s.mode == b.def.mode then
      commandmodebar.setMode(nil)
    end
  end
  if not enabled and s.mode then
    commandmodebar.setMode(nil)
  elseif s.mode and (not game.ruleSwitch or game.ruleSwitch("CSE_RA3_TACTICAL_CURSOR_CHAIN_OLD")) then
    local x, y = ui.mouse()
    cursorAt(x, y)
  end
end

function commandmodebar.key(name, down)
  if s and s.mode and name == "ESC" then
    if down then
      commandmodebar.setMode(nil)
    end
    return true
  end
  return false
end

-- (R11.3) Red Alert 3's keys: SellMode (Z), ToggleRepairMode (C) turn the mode on, or off again (as the button)
local MODE_SLOTS = { SellMode = "sell", ToggleRepairMode = "repair" }

function commandmodebar.hotKey(slot, down, repeated)
  -- (ABAD50: the key turns the mode on, or off again; ABEA70: the other one takes away the selected marks of one's own)
  if s and (slot == "CommunicateWithAlliesMode" or slot == "DeleteBeacon") and game.allySignals and game.allySignals() then
    if down and not repeated then
      if slot == "DeleteBeacon" then
        game.dropSignals()
      else
        commandmodebar.setMode(s.mode ~= "signal" and "signal" or nil)
      end
    end
    return true
  end
  local mode = slot and MODE_SLOTS[slot]
  if not s or not mode then
    return false
  end
  if down and not repeated then
    for _, b in ipairs(s.buttons) do
      if b.def.mode == mode and b.enabled then
        commandmodebar.setMode(s.mode ~= mode and mode or nil)
      end
    end
  end
  return true
end

function commandmodebar.button(name)
  if not s then
    return nil
  end
  for _, b in ipairs(s.buttons) do
    if b.def.name == name then
      return b.hit or b.clip
    end
  end
  return nil
end

function commandmodebar.detach()
  if s and s.mode then
    ui.capture(nil)
    ui.cursor(nil)
  end
  s = nil
end

return commandmodebar
