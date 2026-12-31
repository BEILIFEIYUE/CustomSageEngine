-- hud/experience.lua -- CustomSageEngine (R7.6): the experience panel of the in-game interface, TacticalHUDExperiencePanel,
-- which hud/tactical.lua loads into main.expPanel: the player's rank meter, the threat meter, and the button of the
-- protocol store with the protocol points to spend.
--
-- The movie, and what its scripts did (done here):
--   "playerExperienceMeter"    frames 1..25: how far to the next rank (frame floor(progress * 24) + 1)
--   "threatMeter"              14 pips ("meter.0" .. "meter.13"): the ones below threat * 14 seen (threat: of its
--                              most, 0..1); "meterMask" hidden
--   "playerTechStoreButton"    "techPoints" at "_<points>" ("_0" .. "_10"); "flashyThingy" while there are points
--                              to spend. A click opens the store (hud/techstore.lua).
--
--   "redAlertButton"           Uprising's, in a Commander's Challenge only (0xACC030): at "_open" while the red alert can be
--                              called (0x84A9E0), else "_closed"; its "button" calls it (game.redAlert)
--
-- experience.attach(stage, onStore); experience.update(); experience.detach(); experience.storeButton() (tests).

local experience = {}

local THREAT_PIPS, RANK_FRAMES = 14, 24

local s = nil

local helpbox = require("hud.helpbox")   -- (E225 12-11, UI-1) the store button's help box

-- CustomSageEngine (E225 12-11, UI-1: the playtest 12-09 issue 38) the store button's SetFlashing (TacticalHUDExperiencePanel's clip 140, E2):
-- on: its flashyThingy at "_on" (it pulses: its frames go round to "_on" again) and the arrows above it ("ugly", clip 159) started;
-- off: flashyThingy at "_off", the arrows stopped. The arrows' Start: the five ("0" .. "4") each at "_flash" in turn, the next at
-- the arrow's frame 20 (its script's NextFlash; done here by the arrow's frame), five rounds, the sunburst at "_flash" after each
-- round, then hidden; Stop: the arrow at "_off", hidden; the clip starts once by itself in a game (its onEnterFrame) and is hidden
-- till then (E2). When it flashes: points to spend and a protocol to buy (the user's 12-09 issue 38; the engine's own condition:
-- E0, STAND-IN)
local ARROWS, ROUNDS, ARROW_NEXT = 5, 5, 20
local BUY_EVERY = 30   -- updates between looks at what can be bought (points changed: at once)

local function arrowsStart()
  local ugly = s.stage:child("ugly")
  if not ugly then
    return
  end
  s.arrows = { clip = ugly, rounds = ROUNDS, at = 0 }
  ugly.visible = true
  local a = ugly:child("0")
  if a then
    a:gotoAndPlay("_flash")
  end
end

local function arrowsStop()
  local u = s.arrows
  if not u then
    return
  end
  local a = u.clip.alive and u.clip:child(tostring(u.at))
  if a then
    a:gotoAndPlay("_off")
  end
  if u.clip.alive then
    u.clip.visible = false
  end
  s.arrows = nil
end

local function arrowsUpdate()
  local u = s.arrows
  if not u or not u.clip.alive then
    s.arrows = nil
    return
  end
  local a = u.clip:child(tostring(u.at))
  if a and (a.frame or 0) < ARROW_NEXT then
    return
  end
  u.at = u.at + 1
  if u.at >= ARROWS then
    u.rounds = u.rounds - 1
    local sun = u.clip:child("sunburst")
    if sun then
      sun:gotoAndPlay("_flash")
    end
    if u.rounds <= 0 then
      u.clip.visible = false
      s.arrows = nil
      return
    end
    u.at = 0
  end
  local nextArrow = u.clip:child(tostring(u.at))
  if nextArrow then
    nextArrow:gotoAndPlay("_flash")
  end
end

local function setFlashing(on)
  if s.flashing == on then
    return
  end
  s.flashing = on
  local flash = s.store and s.store:child("flashyThingy")
  if flash then
    flash.visible = true
    flash:gotoAndPlay(on and "_on" or "_off")
  end
  if on then
    arrowsStart()
  else
    arrowsStop()
  end
end

local function canBuy()
  for _, pr in ipairs(game.protocols and game.protocols() or {}) do
    if pr.canBuy then
      return true
    end
  end
  return false
end

function experience.attach(stage, onStore)
  experience.detach()
  if not stage then
    return false
  end
  s = { stage = stage, meter = stage:child("playerExperienceMeter"), threat = stage:child("threatMeter"),
        store = stage:child("playerTechStoreButton") }
  s.alert = stage:child("redAlertButton")
  local press = s.alert and s.alert:child("button")
  if press then
    press:on("click", function()
      if s and s.alertReady then
        game.redAlert()
      end
    end)
  end
  local mask = s.threat and s.threat:child("meterMask")
  if mask then
    mask.visible = false
  end
  if s.store then
    s.store:on("click", function()
      local tut = require("hud.tutorial")
      if tut and tut.isElementDisabled and tut.isElementDisabled("OpenPlayerTechStoreButton") then
        return
      end
      if not game.ruleSwitch or game.ruleSwitch("CSE_RA3_STORE_FLASH_OLD") then
        setFlashing(false)
      end
      if onStore then
        onStore()
      end
    end)
  end
  -- (E225 12-11, UI-1: issue 38) the arrows hidden till started; started once in a game (the clip's own onEnterFrame, E2)
  local ugly = stage:child("ugly")
  if ugly then
    ugly.visible = false
  end
  s.flashing = false
  s.buyLook = 0
  if game.inGame and game.inGame() then
    arrowsStart()
  end
  -- (E225 12-11, UI-1: issue 7) the store button's box: the data's MouseOverHelp (UIMouseTacticalPlayerTechStoreButton) and hot key
  -- (OpenPlayerTechStore), at the panel's helpSite (bottom left, E2)
  if s.store then
    local store = s.store
    store:on("enter", function()
      helpbox.enter(store, function()
        local spec = helpbox.panelSpec("NAME:OpenPlayerTechStore", "DESC:OpenPlayerTechStore", "OpenPlayerTechStore")
        spec.anchor = helpbox.siteAnchor(stage:child("helpSite"))
        return spec
      end)
    end)
    store:on("leave", function()
      helpbox.leave(store)
    end)
  end
  if s.threat and (not game.ruleSwitch or game.ruleSwitch("CSE_RA3_TACTICAL_UI_DATA_OLD")) then
    local threatClip = s.threat
    threatClip:on("enter", function()
      helpbox.enter(threatClip, function()
        local spec = helpbox.panelSpec("NAME:ThreatMeter", "DESC:ThreatMeter", nil)
        spec.anchor = helpbox.siteAnchor(stage:child("helpSite"))
        return spec
      end)
    end)
    threatClip:on("leave", function()
      helpbox.leave(threatClip)
    end)
  end
  return true
end

-- (0xACC030)
local function redAlertUpdate()
  local c = s.alert and game.challenge()
  if not c or not c.active then
    return
  end
  local sounds = game.tacticalUI and game.tacticalUI() or {}
  local ui = require("ui")
  if s.alertReady ~= c.redAlertReady then
    if c.redAlertReady then
      s.alert:gotoAndPlay("_open")
      if (sounds.redAlertReadySound or "") ~= "" then
        ui.sound(sounds.redAlertReadySound)
      end
    elseif s.alertReady then
      s.alert:gotoAndPlay("_close")
    end
    s.alertReady = c.redAlertReady
  end
  if s.alertOn ~= c.redAlert then
    s.alertOn = c.redAlert
    if c.redAlert and (sounds.redAlertSound or "") ~= "" then
      ui.sound(sounds.redAlertSound)
    end
  end
end

function experience.redAlertButton()
  return s and s.alert, s and s.alertReady == true
end

function experience.detach()
  s = nil
end

local function showThreat(value)
  local meter = s.threat and s.threat:child("meter")
  if not meter then
    return
  end
  local n = math.max(0, math.min(THREAT_PIPS, math.floor(value * THREAT_PIPS)))
  for i = 0, THREAT_PIPS - 1 do
    local pip = meter:child(tostring(i))
    if pip then
      pip.visible = i < n
    end
  end
end

function experience.update()
  if not s or not s.stage.alive or not game.inGame() then
    return
  end
  local p = game.player()
  if not p then
    return
  end
  local progress = p.rankPointsNext and p.rankPointsNext > 0 and math.min(1, p.rankPoints / p.rankPointsNext) or 1
  if s.meter and s.progress ~= progress then
    s.progress = progress
    s.meter:gotoAndStop(math.floor(progress * RANK_FRAMES) + 1)
  end
  local threat = p.threatMax and p.threatMax > 0 and math.max(0, math.min(1, (p.threat or 0) / p.threatMax)) or 0
  if s.threatShown ~= threat then
    s.threatShown = threat
    showThreat(threat)
  end
  local points = math.max(0, math.min(10, p.protocolPoints or 0))
  if s.store and s.points ~= points then
    s.points = points
    local digits = s.store:child("techPoints")
    if digits then
      digits:gotoAndPlay("_" .. points)
    end
    local flash = s.store:child("flashyThingy")
    if flash then
      flash.visible = true   -- (E225 12-11: its frames show it or not, "_on" / "_off": setFlashing below)
    end
  end
  -- (E273 12-18, STORE_FLASH: R52-51 = R52C-20, ABD860 / ABD920, E2) flash starts only when protocol points increase, and stops
  -- when opening the tech store; CSE_RA3_STORE_FLASH_OLD=1: flash while points > 0 and canBuy(), as before
  if not game.ruleSwitch or game.ruleSwitch("CSE_RA3_STORE_FLASH_OLD") then
    if s.prevPoints == nil then
      s.prevPoints = points
    elseif points > s.prevPoints then
      s.prevPoints = points
      setFlashing(false)
      setFlashing(true)
      local ui = require("ui")
      if ui and ui.sound then
        local snd = "GuiPlayerTechPointEarned"
        if game.tacticalUI and (not game.ruleSwitch or game.ruleSwitch("CSE_RA3_TACTICAL_UI_DATA_OLD")) then
          local tui = game.tacticalUI()
          if tui and tui.techPointSound and tui.techPointSound ~= "" then
            snd = tui.techPointSound
          end
        end
        ui.sound(snd)
      end
    else
      s.prevPoints = points
    end
  else
    s.buyLook = (s.buyLook or 0) - 1
    if s.flashPoints ~= points or s.buyLook <= 0 then
      s.flashPoints, s.buyLook = points, BUY_EVERY
      s.canBuy = points > 0 and canBuy()
    end
    setFlashing(s.canBuy == true)
  end
  arrowsUpdate()
  redAlertUpdate()
end

function experience.storeButton()
  return s and s.store
end

function experience.threatMeter()
  return s and s.threat
end

return experience
