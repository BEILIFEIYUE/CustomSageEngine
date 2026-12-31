-- hud/powers.lua -- CustomSageEngine (R7.6): the protocol bar of the in-game interface, TacticalHUDPlayerPowersBar, which
-- hud/tactical.lua loads into main.playerPowersBar: a button for each of the player's powers he may use (his spell
-- book's, their protocols bought).
--
-- The movies, and what their scripts did (done here):
--   TacticalHUDPlayerPowersBar           empty; its buttons are "LoadMovieStage"s, 61 apart, 6 to a column.
--   TacticalPlayerPowerCommandButton     loaded into each: "bttn" goes to "_disabled", "_up", "_over", "_down";
--                                        in it "image" ("disabledImage" while disabled) shows the power's picture
--                                        (its PlayerPowerButtonTemplate's), "timerOverlay0/1" how far it has charged
--                                        (frames 1..101), "RollOverTop" lights up under the mouse.
-- A power ready: its button is enabled; a click uses it, or, when it is aimed (its button template is a targeted
-- one), the next click on the ground does (hud/aim.lua: the right button or Esc, not now).
--
-- powers.attach(stage, skin); powers.update(ms); powers.detach(); (R11.3) powers.hotKey(slot, down, repeated) -> whether
-- it took Red Alert 3's key (PlayerPowerButtonSlot1 .. 10: the bar's powers in order).
-- For scripts (and tests): powers.list() -> { { name, ready, button }, ... } the bar's powers in order;
-- powers.button(name) -> the button object of a power; powers.aiming() -> the power being aimed (its name) or nil.

local ui = require("ui")
local aim = require("hud.aim")
local helpbox = require("hud.helpbox")   -- (E182 12-07, the interface package) the protocols' tooltips
local yuriko = require("hud.yuriko")

local powers = {}

local ROWS, SLOT = 6, 61
local REFRESH_EVERY = 250	-- ms between looks at what powers the player has

local s = nil

local function atDepth(obj, depth)
  for _, c in ipairs(obj:children()) do
    if c.depth == depth then
      return c
    end
  end
  return nil
end

-- the powers the bar shows: the player's that it may use and that have a button. (The user's superweapon fix) In its
-- spell book's order (game.playerPowers: its PlayerPowerManager), each from the object that has it ready soonest: the
-- spell book (the protocols) or one of the player's buildings (the superweapons: the Proton Collider, the
-- Chronosphere); a button aimed once for each of its powers in turn (button.steps: the Chronosphere's pick, then where
-- it goes) is ready when they all are
local function current()
  local out = {}
  local list = game.playerPowers and game.playerPowers()
  if not list then
    local p = game.player()
    local book = p and p.spellBook
    local o = book and book > 0 and game.object(book)
    list = {}
    for _, pw in ipairs(o and o.powers or {}) do
      list[#list + 1] = { name = pw.name, ready = pw.ready, readyIn = pw.readyIn, paused = pw.paused, usable = pw.usable, source = book }
    end
  end
  local byName = {}
  for _, pw in ipairs(list) do
    byName[pw.name] = pw
  end
  local packGreyOn = not game.ruleSwitch or game.ruleSwitch("CSE_RA3_POWERS_MCV_PACK_GREY_OLD")
  for _, pw in ipairs(list) do
    local shown = packGreyOn and (pw.visible ~= nil and pw.visible or pw.usable) or pw.usable
    if shown then
      local b = s.buttons[pw.name]
      if b == nil then
        b = game.powerButton(pw.name) or false
        s.buttons[pw.name] = b
      end
      if b then
        local ready, readyIn = pw.ready or 0, pw.readyIn or 0
        local usable = pw.usable ~= false
        for _, step in ipairs(b.steps or {}) do
          local other = byName[step]
          if other then
            ready = math.min(ready, other.ready or 0)
            readyIn = math.max(readyIn, other.readyIn or 0)
            usable = usable and (other.usable ~= false)
          end
        end
        out[#out + 1] = { name = pw.name, ready = ready, readyIn = readyIn, paused = pw.paused, usable = usable, button = b, source = pw.source }
      end
    end
  end
  return out
end

-- --- using one --------------------------------------------------------------------------------------

-- CustomSageEngine (E121 11-30, the interface package BTN-3; r43_result_A-cont 8-2, R43A-13: the original's B0F7C0, E1) a pick by its
-- power's TargetType (button.targetType; button.stepTypes for each step): OBJECT (2) an object the power takes
-- (game.powerTakes: its ObjectFilter, its target's statuses), a click elsewhere sends nothing and it stays aimed; OBJECT_OR_LOCATION
-- (3) such an object, else the place; the rest the place. -> { object = id } or { x = x, y = y }, nil: still aimed
local function aimedAt(power, targetType, source, x, y, at)
  if targetType == 2 or targetType == 3 then
    if at and at.object and game.powerTakes and game.powerTakes(power, at.object, source) then
      return { object = at.object }
    end
    if targetType == 2 then
      return nil
    end
  end
  return { x = x, y = y }
end

local function send(source, power, t)
  if t.object then
    return game.power(source, power, t.object)
  end
  return game.power(source, power, t.x, t.y)
end

-- (E121 11-30, BTN-2) the markers of the picks so far gone (the aim given up, or the power used)
local function clearMarkers()
  if s and s.markers then
    s.markers = nil
    if game.powerMarkers then
      game.powerMarkers()
    end
  end
end

function powers.aiming()
  local what = aim.what()
  return what and s and s.aimed == what and what or nil
end

function powers.cancel()
  clearMarkers()
  if powers.aiming() then
    aim.cancel()
  end
end

local function powerDisabledByTutorial(name)
  local tut = require("hud.tutorial")
  return tut ~= nil and tut.isPowerDisabled ~= nil and tut.isPowerDisabled(name)
end

function powers.use(power)
  if not s or not power or power.usable == false or (power.ready or 0) < 1 or powerDisabledByTutorial(power.name) then
    return false
  end
  if (power.button.targets or 0) == 0 then
    powers.cancel()
    return game.power(power.source, power.name)
  end
  clearMarkers()
  s.aimed = power.name
  s.aimStep = nil
  local aimInfo = power.source and { source = power.source } or nil
  -- (the user's superweapon fix) one place for each of its powers in turn (the Chronosphere: what to take, then where),
  -- each pick with its own radius cursor; (E121, BTN-3) each by its step's TargetType (the Chrono Swap's two: objects)
  local steps = power.button.steps
  if steps and #steps > 1 then
    local step = 1
    local function onStepCancel()
      if step > 1 and game.cancelPower and (not game.ruleSwitch or game.ruleSwitch("CSE_RA3_CHRONO_STAGE1_CANCEL_OLD")) then
        game.cancelPower(power.source, steps[1])
      end
      if s then
        s.aimStep = nil
      end
    end
    local function pick(x, y, at)
      local t = aimedAt(steps[step], power.button.stepTypes and power.button.stepTypes[step], power.source, x, y, at)
      if t then
        send(power.source, steps[step], t)
        step = step + 1
      end
      if step <= #steps then
        s.aimed = power.name
        s.aimStep = step
        aim.start(power.name, pick, nil, step, aimInfo, onStepCancel)
      else
        s.aimStep = nil
      end
    end
    aim.start(power.name, pick, nil, 1, aimInfo, onStepCancel)
    return true
  end
  -- (E121 11-30, BTN-2; r43_result_A-cont 8-3, R43A-14: B1B780 / B149B0, E1; T24-9, E3) a power picked TargetCount times (the
  -- Surveillance Sweep: 2): each pick a place (a pick that is not one does not count), each with its own radius cursor
  -- (AdditionalRadiusCursor), a marker at each but the last (game.powerMarkers: its TargetMarkerTemplate and TargetMarkerFXList),
  -- then one command with every point. MinTargetDistance (data 0) not asked
  local count = power.button.targets or 1
  if count > 1 and not steps then
    local points = {}
    local function pick(x, y, at)
      local t = aimedAt(power.name, power.button.targetType, power.source, x, y, at)
      if t and not t.object then
        points[#points + 1] = { t.x, t.y }
      end
      if #points < count then
        s.aimed = power.name
        s.aimStep = #points + 1
        s.markers = power.name
        if game.powerMarkers then
          game.powerMarkers(power.name, points)
        end
        aim.start(power.name, pick, nil, #points + 1, aimInfo)
        return
      end
      s.aimStep = nil
      clearMarkers()
      local more = {}
      for k = 2, #points do
        more[#more + 1] = points[k]
      end
      game.power(power.source, power.name, points[1][1], points[1][2], nil, more)
    end
    aim.start(power.name, pick, nil, 1, aimInfo)
    return true
  end
  local function one(x, y, at)
    local t = aimedAt(power.name, power.button.targetType, power.source, x, y, at)
    if not t then
      s.aimed = power.name
      aim.start(power.name, one, nil, nil, aimInfo)
      return
    end
    send(power.source, power.name, t)
  end
  aim.start(power.name, one, nil, nil, aimInfo)
  return true
end

-- --- the buttons -----------------------------------------------------------------------------------

local function setCount(n)
  while #s.slots > n do
    local slot = table.remove(s.slots)
    if slot.stage.alive then
      slot.stage:remove()
    end
  end
  while #s.slots < n do
    local i = #s.slots
    local stage = s.stage:attach("LoadMovieStage", "power" .. i)
    if not stage or not stage:loadMovie("tacticalplayerpowercommandbutton") then
      break
    end
    if yuriko.is(s.faction) then
      stage.x, stage.y = yuriko.powerSlot(i)
    else
      stage.x = math.floor(i / ROWS) * SLOT
      stage.y = (i % ROWS) * SLOT
    end
    s.skin(stage)
    local slot = { stage = stage, bttn = stage:child("bttn"), index = i + 1 }
    -- (Uprising: labelText is its movie's own, hidden by its first frame's code)
    for _, name in ipairs({ "quantityText", "labelText", "timerOverlay0", "timerOverlay1" }) do
      local o = slot.bttn and slot.bttn:child(name)
      if o then
        o.visible = false
      end
    end
    if yuriko.is(s.faction) and slot.bttn then
      yuriko.powerButton(slot.bttn)
    end
    if slot.bttn then
      slot.bttn.clickDisabled = true
      slot.bttn:on("click", function()
        if not slot.bttn.enabled then
          if not game.ruleSwitch or game.ruleSwitch("CSE_RA3_STORE_FLASH_OLD") then
            ui.sound("GuiFixedButtonClick")
          end
          return
        end
        powers.use(slot.power)
      end)
      slot.bttn:on("enter", function()
        local top = slot.bttn:child("RollOverTop")
        if top and slot.bttn.enabled then
          top:gotoAndPlay("_show")
        end
        -- CustomSageEngine (E182 12-07, the interface package: PT6-C1) its tooltip: the power's button (CommandHelpTitle: Targeted when it is
        -- aimed, else Instant), the box beside the button (STAND-IN: the protocol bar's site is its script's, E0)
        helpbox.enter(slot.bttn, function()
          local b = slot.power and slot.power.button
          local spec = helpbox.commandSpec(b, b and ((b.targets or 0) > 0 and "Targeted" or "Instant"))
          if spec then
            spec.anchor = helpbox.besideAnchor(slot.bttn)
          end
          return spec
        end)
      end)
      slot.bttn:on("leave", function()
        local top = slot.bttn:child("RollOverTop")
        if top then
          top:gotoAndPlay("_hide")
        end
        helpbox.leave(slot.bttn)   -- (E182 12-07)
      end)
    end
    s.slots[#s.slots + 1] = slot
  end
end

local function show(slot, power)
  slot.power = power
  local b = slot.bttn
  if not b or not b.alive then
    return
  end
  local usable = power.usable ~= false
  local ready = usable and (power.ready or 0) >= 1 and not powerDisabledByTutorial(power.name)
  local state = ready and "_up" or "_disabled"
  if slot.state ~= state then
    slot.state = state
    b:gotoAndPlay(state)
    b.enabled = ready
  end
  local pic = b:child(ready and "image" or "disabledImage")
  if pic and power.button.image and pic.image ~= power.button.image then
    pic.image = power.button.image
  end
  for _, name in ipairs({ "timerOverlay0", "timerOverlay1" }) do
    local t = b:child(name)
    if t then
      local hidePausedZero = power.paused and (power.ready or 0) <= 0 and (not game.ruleSwitch or game.ruleSwitch("CSE_RA3_CLOCK_RUNNING_OLD"))
      local hideFullBlocked = not usable and (power.ready or 0) >= 1
      t.visible = not ready and not hidePausedZero and not hideFullBlocked
      if t.visible then
        local f = math.floor((power.ready or 0) * 100 + 0.5) + 1
        if t.frame ~= f then
          t:gotoAndStop(f)
        end
      end
    end
  end
end

function powers.attach(stage, skin, faction)
  powers.detach()
  if not stage then
    return false
  end
  s = { stage = stage, faction = faction, skin = skin or function() end, slots = {}, buttons = {}, since = REFRESH_EVERY, list = {} }
  return true
end

function powers.detach()
  powers.cancel()
  s = nil
end

function powers.update(ms)
  if not s then
    return
  end
  if not s.stage.alive then
    powers.detach()
    return
  end
  if not game.inGame() then
    return
  end
  s.list = current()
  setCount(#s.list)
  for i, slot in ipairs(s.slots) do
    if s.list[i] then
      show(slot, s.list[i])
    end
  end
  -- aiming: only while the power is still ready
  local aimed = powers.aiming()
  -- (E121, BTN-2) the sweep's markers go with its aim
  if s.markers and aimed ~= s.markers then
    clearMarkers()
  end
  -- (the second pick of a power aimed twice: its first power is used, the button no longer ready)
  if aimed and not (s.aimStep and s.aimStep > 1) then
    local still = false
    for _, p in ipairs(s.list) do
      still = still or (p.name == aimed and p.usable ~= false and p.ready >= 1)
    end
    if not still then
      powers.cancel()
    end
  end
end

-- (R11.3) Red Alert 3's keys: PlayerPowerButtonSlot<n> (ALT with Q .. P) uses the bar's n-th power, as its button
function powers.hotKey(slot, down, repeated)
  local n = slot and tonumber(slot:match("^PlayerPowerButtonSlot(%d+)$"))
  if not s or not n then
    return false
  end
  if down and not repeated then
    local p = game.player()
    local slotN = s.slots[n]
    if slotN and slotN.power and p and not p.observer then
      powers.use(slotN.power)
    end
  end
  return true
end

function powers.list()
  return s and s.list or {}
end

function powers.button(name)
  for _, slot in ipairs(s and s.slots or {}) do
    if slot.power and slot.power.name == name then
      return slot.bttn
    end
  end
  return nil
end

function powers.buttonByNormalized(normName)
  if not normName or normName == "" then
    return nil
  end
  local want = string.lower(normName)
  if want:sub(1, 4) == "ra3_" then
    want = want:sub(5)
  end
  for _, slot in ipairs(s and s.slots or {}) do
    if slot.power and slot.power.name then
      local pn = string.lower(slot.power.name)
      if pn:sub(1, 4) == "ra3_" then
        pn = pn:sub(5)
      end
      if pn == want then
        return slot.bttn
      end
    end
  end
  return nil
end

return powers
