-- hud/selection.lua -- CustomSageEngine (R7.6): the selection panel of the in-game interface, TacticalHUDSelectionDetails,
-- which hud/tactical.lua loads into main.lowerSidebar.selectionDetails: what the player has selected, its ability and
-- the orders for it.
--
-- The movie, and what its scripts did (done here):
--   the root's states        "_hide" (nothing selected), "_singleUnit", "_multiUnitSingleType", "_multiUnitMultiType"
--   "portrait"               the first selected object's portrait (its template's SelectPortrait: a RenderImage at
--                            its depth 3); "healthBar" frames 1..101 (its health in percent + 1); "rankInd" at "_1" ..
--                            "_4" (veterancy + 1), in it "image" at the faction's frame; the text "unitNameText" (in
--                            the clip at the root's depth 103) its name. Portrait and name: one type selected.
--   "infiltratedOverlay",    shown by the game for a spy's work and an ore node: hidden (their scripts hide them until
--   "oreRemaining"           the game says otherwise)
--                            (E182 12-07) oreRemaining shown for an ore node selected alone: its ore left of its
--                            most, "(Depleted)" at none (showOre); the local player's unit with a RETURN_TO_BASE weapon:
--                            its clip as pips or a bar over the health bar (showAmmo); the portrait's and the ability's
--                            tooltips (hud/helpbox.lua)
--   "abilities.0.stage"      the ability's button (UnitSecondaryAbilityCommandButton loaded into it: "_disabled", "_up",
--                            "_over", "_down"; "image" / "disabledImage" its picture; a toggle's picture for its state);
--                            (R10.10) without one, the unit the building makes itself (UNIT_BUILD: the refinery's);
--                            (R11.1) or a transport's evacuate (EVACUATE: the Riptide ACV's, the IFV's, the bunker's)
--   "basicCommands"          attackMoveButton, reverseMoveButton, forceAttackButton, unitIntroButton
--   "advCommands"            "_closed" / "_open" (its "openAdvancedCommandsButton"); on its "panel" the stances
--                            (aggressive, guard, hold ground, hold fire), stop, force move, planning and waypoint mode
--   a command button         its "imageStage" takes the export "<image>Normal" ("<image>Highlighted": the stance the
--                            selection is in), at "_up" or "_disabled"
--
-- What the player does: the ability's button uses it for every selected object that has it (aimed ones: the next click
-- on the ground, hud/aim.lua); attack move: the next click on the ground; stop; a stance for all of them. (R11.3) Force
-- attack: the next click on an object or the ground; force move, reverse move (on when one of them can drive backwards:
-- CanReverseMove): the next click on the ground; the waypoint mode button: on or off (the right clicks on the ground add
-- waypoints). (R11.3) The planning mode button (CTRL with Z): on, the orders given are kept as a plan (each a step of
-- the units it is for, a line on the ground through their places); off, the plan carried out step by step
-- (GameClient/RA3Plan.h, game.planning); lit while it is on, usable with nothing selected to carry the plan out. The
-- unit profile button ("AssaultMove", as its placement names it): the current subgroup's kind's movie
-- (hud/unitintro.lua), usable when it has one (its UnitIntro).
-- (R11.3) Their keys (Red Alert 3's DefaultHotKeys, by slot: GameClient/RA3HotKeys.h): A attack move, S stop, D reverse
-- move, G force move; ALT with A, S, D, G the stances; CTRL held: force attack (the right click), ALT held: waypoints;
-- F the ability (UnitAbilityButtonSlot1); CTRL with R: the selected buildings' rally point (the next click on the
-- ground); TAB, SHIFT with TAB: the next, the previous subgroup.
-- (R11.3) Subgroups: the kinds selected, the lower SubGroupPriority first (Red Alert 3's data: King Oni 10, the
-- Apocalypse 20, the commandos 210..230 .. the engineers, the MCVs, the ore collectors 820..840; 500 unless given), then
-- as selected. The panel's ability and stance are the current subgroup's first object's; another selection starts at
-- the first subgroup.
--
-- selection.attach(stage, skin); selection.update(ms); selection.detach(); selection.key(name, down, repeated, ctrl, alt,
-- slot) -> whether it took the key; selection.subgroups() -> the kinds (templates) in order, the current one's index.
-- For scripts (tests): selection.state() -> the root's state; selection.ability() -> the ability shown { command,
-- power, ... } or nil; selection.abilityButton(); selection.commandButton(name) -> a command button's object;
-- selection.portrait() -> the portrait's image; selection.name() -> the name shown; selection.health() -> the health
-- bar's frame (1..101), whether its bar is seen.

local aim = require("hud.aim")
local bar = require("hud.commandbar")   -- (E121 11-30, BTN-1) its placing: an Unpack / AssembleStructure places a building
local unitintro = require("hud.unitintro")
local ui = require("ui")                  -- (E182 12-07, the interface package) the ore node's "(Depleted)"
local helpbox = require("hud.helpbox")    -- (E182) the portrait's and the ability's tooltips

local selection = {}

local BASIC = { attackMoveButton = "AttackMove", reverseMoveButton = "ReverseMove", forceAttackButton = "ForceAttack",
                unitIntroButton = "AssaultMove" }
local ADVANCED = { aggressiveStanceButton = "StanceAggressive", guardStanceButton = "StanceGuard",
                   holdGroundStanceButton = "StanceHoldGround", holdFireStanceButton = "StanceHoldFire",
                   stopButton = "Stop", forceMoveButton = "ForceMove", planningModeButton = "PlanningMode",
                   waypointModeButton = "WaypointMode" }
local STANCES = { aggressiveStanceButton = "AGGRESSIVE", guardStanceButton = "GUARD",
                  holdGroundStanceButton = "HOLD_POSITION", holdFireStanceButton = "HOLD_FIRE" }
local WORKING = { attackMoveButton = true, stopButton = true, aggressiveStanceButton = true, guardStanceButton = true,
                  holdGroundStanceButton = true, holdFireStanceButton = true, forceAttackButton = true,
                  forceMoveButton = true, reverseMoveButton = true, waypointModeButton = true,
                  planningModeButton = true, unitIntroButton = true }
-- (R11.3) the orders' keys by their slots (DefaultHotKeys)
local ORDER_SLOTS = { AttackMove = "attackMoveButton", ForceAttackMove = "attackMoveButton",
                      Stop = "stopButton", ReverseMove = "reverseMoveButton",
                      ForceMove = "forceMoveButton", StanceAggressive = "aggressiveStanceButton",
                      StanceGuard = "guardStanceButton", StanceHoldPosition = "holdGroundStanceButton",
                      StanceHoldFire = "holdFireStanceButton" }
local DEFAULT_SUBGROUP_PRIORITY = 500

local s = nil
local NAME_DROP = 3     -- (R10.10) the name's text, lower by this much (the movie's units): in the bar's middle

local function atDepth(obj, depth)
  if not obj or not obj.alive then
    return nil
  end
  for _, c in ipairs(obj:children()) do
    if c.depth == depth then
      return c
    end
  end
  return nil
end

local function tutModule()
  return require("hud.tutorial")
end

local function tutElementDisabled(name)
  local t = tutModule()
  return t ~= nil and t.isElementDisabled ~= nil and t.isElementDisabled(name)
end

local function tutAbilityDisabled(cmd, id)
  local t = tutModule()
  return t ~= nil and t.isAbilityDisabled ~= nil and t.isAbilityDisabled(cmd, id)
end

-- --- the orders ------------------------------------------------------------------------------------

local function order(name)
  local ids = s.ids
  -- (R11.3) the planning mode: on, or off (the plan carried out), whatever is selected
  if name == "planningModeButton" then
    game.planning(not game.planning())
    return
  end
  if #ids == 0 then
    return
  end
  if name == "unitIntroButton" then
    local lead = s.lead and game.object(s.lead)
    if lead then
      unitintro.open(lead.template, lead.displayName, s.faction)
    end
    return
  end
  if STANCES[name] then
    game.stance(ids, STANCES[name])
  elseif name == "stopButton" then
    game.select(ids)
    game.stop()
  elseif name == "attackMoveButton" then
    if aim.what() == "attackMove" then
      s.forceAttackMove = false
      game.commandMode("forceAttack", s.ctrl == true)
      aim.cancel()
    else
      local clearForceAttackMove = nil
      if game.tacticalCmdModes and game.tacticalCmdModes() then
        clearForceAttackMove = function()
          if s then
            s.forceAttackMove = false
            game.commandMode("forceAttack", s.ctrl == true)
          end
        end
      end
      aim.start("attackMove", function(x, y)
        s.forceAttackMove = false
        game.commandMode("forceAttack", s.ctrl == true)
        game.select(ids)
        game.attackMove(x, y)
      end, "attackMove", nil, nil, clearForceAttackMove)
    end
  elseif name == "forceAttackButton" then
    if aim.what() == "forceAttack" then
      aim.cancel()
    else
      aim.start("forceAttack", function(x, y, at)
        game.select(ids)
        if at.object then
          game.forceAttack(at.object)
        else
          game.forceAttackGround(x, y)
        end
      end, "forceAttack")
    end
  elseif name == "forceMoveButton" then
    if aim.what() == "forceMove" then
      aim.cancel()
    else
      aim.start("forceMove", function(x, y)
        game.select(ids)
        game.forceMove(x, y)
      end, "forceMove")
    end
  elseif name == "reverseMoveButton" then
    if aim.what() == "reverseMove" then
      aim.cancel()
    else
      aim.start("reverseMove", function(x, y)
        game.select(ids)
        game.reverseMove(x, y)
      end, "reverseMove")
    end
  elseif name == "waypointModeButton" then
    s.waypoints = not s.waypoints
    game.commandMode("waypoint", s.waypoints or s.alt)
    if s.waypoints and game.triggerTutorialEvent then
      game.triggerTutorialEvent("WAYPOINT_MODE_ENTERED")
    end
  end
end

-- a command button's picture: "<image>Normal" or "<image>Highlighted" in its imageStage, at its state
local function showCommand(b, enabled, highlighted)
  local want = (highlighted and "Highlighted" or "Normal") .. (enabled and "_up" or "_disabled")
  if b.shown == want then
    return
  end
  b.shown = want
  local stage = b.clip:child("imageStage")
  if not stage then
    return
  end
  if b.content and b.content.alive then
    b.content:remove()
  end
  b.content = b.image ~= "" and stage:attach(b.image .. (highlighted and "Highlighted" or "Normal"), "clip") or nil
  if b.content then
    b.content:gotoAndPlay(enabled and "_up" or "_disabled")
  end
  b.clip.enabled = enabled
end

local function setUpCommands(root)
  s.commands = {}
  local function add(holder, names)
    for name, image in pairs(names) do
      local clip = holder and holder:find(name)
      if clip then
        local b = { clip = clip, image = image, name = name }
        s.commands[name] = b
        clip.clickDisabled = true
        clip:on("click", function()
          if clip.enabled then
            order(name)
          elseif not game.ruleSwitch or game.ruleSwitch("CSE_RA3_STORE_FLASH_OLD") then
            ui.sound("GuiFixedButtonClick")
          end
        end)
        clip:on("enter", function()
          if b.content and clip.enabled then
            b.content:gotoAndPlay("_over")
          end
        end)
        clip:on("leave", function()
          if b.content and clip.enabled then
            b.content:gotoAndPlay("_up")
          end
        end)
        showCommand(b, false, false)
      end
    end
  end
  add(root:child("basicCommands"), BASIC)
  local adv = root:child("advCommands")
  s.advanced = adv
  add(adv and adv:child("panel"), ADVANCED)
end

local function toggleAdvanced()
  if tutElementDisabled("OpenAdvancedCommandsButton") then
    return
  end
  if s.advanced and s.advanced.alive then
    s.open = not s.open
    s.advanced:gotoAndPlay(s.open and "_open" or "_closed")
  end
end

-- the button opening and closing the orders panel (a new one at each of its states: listened to again)
local function listenOpenButton()
  local open = s.advanced and s.advanced.alive and s.advanced:child("openAdvancedCommandsButton")
  if open and open.id ~= s.openId then
    s.openId = open.id
    open:on("click", function()
      toggleAdvanced()
    end)
  end
end

-- --- the ability ------------------------------------------------------------------------------------

-- CustomSageEngine (E227 12-11, UI-2) what an object's production queue holds of one thing: { count, first (the first of them heads the
-- queue), held (the first of them on hold) }; nil: none
local function queuedOf(id, name)
  local m = nil
  for i, e in ipairs(game.queue(id)) do
    if e.name == name then
      if not m then
        m = { count = 0, first = i == 1, held = e.held == true }
      end
      m.count = m.count + 1
    end
  end
  return m
end

-- (E227 12-11, UI-2: the playtest 12-09 issues 18 / 36) the ability button's right click: what it makes held, then cancelled, as
-- the build bar's (bar.click: rules 4 by its type, game.holdByType, the game deciding; else the head of the queue held, then the
-- last taken off)
local function abilityRightClick()
  local a = s and s.ability
  local id = s and (s.lead or s.ids[1])
  if not a or not id then
    return
  end
  local byType = game.holdByType and game.holdByType()
  if a.type == "UNIT_BUILD" and a.object then
    local m = queuedOf(id, a.object)
    if not m then
      return
    end
    if byType or (m.first and not m.held) then
      game.hold(id, a.object, true)
    else
      game.cancelProduce(id, a.object)
    end
  elseif a.type == "UPGRADE" and a.queued then
    if (byType or a.first) and not a.held then
      game.hold(id, a.upgrade, true)
    else
      game.cancelResearch(id, a.upgrade)
    end
  end
end

-- RAU 1.0 E2 (0x00B30CE0 + 0x00AEC020 + 0x00B30FF0 + 0x0072B220): SelectionDetails populates UnitAbilityButtonSlot1 in two passes
-- over the selected object's live CommandSet (skipping structures under construction or selling): non-OBJECT_UPGRADE abilities first,
-- then OBJECT_UPGRADE / PLAYER_UPGRADE with a UnitAbilityButtonTemplate (Empire barracks / Mecha Bay / naval yard Tech2 -> Tech3,
-- Allied outpost / construction yard clearance).
local function upgradeAbility(o)
  local gateUnpack = not game.ruleSwitch or game.ruleSwitch("CSE_RA3_UNPACK_PROD_GATE_OLD")
  if o.underConstruction or o.selling or (gateUnpack and o.unpacking) then
    return nil
  end
  local cmds = game.commands(o.id)
  for _, a in ipairs(game.abilities(o.id)) do
    if (a.kind == "ObjectUpgrade" or a.kind == "PlayerUpgrade") and a.upgrade and a.buttons and #a.buttons > 0 then
      for _, c in ipairs(cmds) do
        if c.kind == "upgrade" and c.name == a.upgrade and not c.locked then
          local u = { type = "UPGRADE", command = a.command, upgrade = c.name, buttons = a.buttons, cmd = c }
          for i, e in ipairs(game.queue(o.id)) do
            if e.kind == "upgrade" and e.name == c.name and not u.queued then
              u.queued, u.first, u.held, u.progress = true, i == 1, e.held == true, e.progress or 0
            end
          end
          u.ready = (c.available or u.queued) and 1 or 0
          return u
        end
      end
    end
  end
  return nil
end

local function useAbility()
  local a = s.ability
  if not a or not s.abilityReady then
    if a and (not game.ruleSwitch or game.ruleSwitch("CSE_RA3_STORE_FLASH_OLD")) then
      ui.sound("GuiFixedButtonClick")
    end
    return
  end
  -- (R10.10) a building's own unit (UNIT_BUILD: the refinery's ore collector): made by the first selected one
  if a.type == "UNIT_BUILD" then
    -- (E227 12-11, UI-2: issue 18) the head of the queue held: left goes on with it (rules 4: game.produce sets those on hold
    -- going, as the build bar's)
    local m = queuedOf(s.lead or s.ids[1], a.object)
    if m and m.first and m.held and not (game.holdByType and game.holdByType()) then
      game.hold(s.lead or s.ids[1], a.object, false)
      return
    end
    game.produce(s.lead or s.ids[1], a.object)
    return
  end
  -- (E227 12-11, UI-2: issue 36) an upgrade's button: researched (held: set going again), as the build bar's
  if a.type == "UPGRADE" then
    local id = s.lead or s.ids[1]
    if a.held then
      game.hold(id, a.upgrade, false)
    elseif not a.queued then
      game.research(id, a.upgrade)
    end
    return
  end
  -- (R11.1) a transport's evacuate: the selected ones let their passengers out (the game's evacuate order)
  if a.type == "EVACUATE" then
    game.evacuate()
    return
  end
  -- CustomSageEngine (E121 11-30, the interface package BTN-1; r43_result_A-cont 8-1, R43A-12: AD4500 / AD5510 / AD4B60, E1) an Unpack /
  -- AssembleStructure ability places its building (a.place: hud/commandbar.lua's placing: the ghost, the grid, snapped, turned
  -- by a drag; may it stand there: game.canUnpack), one unit selected and not in a garrison; put down: the command at that place
  -- with its angle. STAND-IN: more selected (the original's E0) aim at a place as before
  local bunkerGridOn = not (game.ruleSwitch and not game.ruleSwitch("CSE_RA3_BUNKER_GRID_ANGLE_OLD"))
  if a.place and (#s.ids == 1 or bunkerGridOn) then
    local leadId = s.lead or s.ids[1]
    local o = leadId and game.object(leadId) or nil
    if o and not o.insideGarrison and bar.placeFrom and bar.placeFrom(leadId, a.place, a.power) then
      return
    end
  end
  -- every selected object that has it
  local users = {}
  for _, id in ipairs(s.ids) do
    for _, other in ipairs(game.abilities(id)) do
      if other.command == a.command and other.power and (other.ready or 0) >= 1 and other.usable ~= false then
        users[#users + 1] = id
      end
    end
  end
  -- (the user's ability fix) "position": the place clicked; "object": the object clicked (a click on the ground keeps
  -- aiming); "either" (the carrier's EMP missile): the object clicked, else the place
  if a.target == "position" or a.target == "object" or a.target == "either" then
    local function aimed(x, y, at)
      -- (B0F7C0, A86C20, E1) an object only if one of them can use it there, else the place; "object": aimed still.
      -- CSE_RA3_ABILITY_TARGET_OLD=1: whatever object is there
      if a.target ~= "position" and at.object and game.powerTakes and game.ownSwitch and game.ownSwitch("CSE_RA3_ABILITY_TARGET_OLD") then
        local taken = false
        for _, id in ipairs(users) do
          if game.powerTakes(a.power, at.object, id) then
            taken = true
            game.power(id, a.power, at.object)
          end
        end
        if taken then
          return
        end
        at = { x = x, y = y }
      end
      if a.target == "object" and not at.object then
        aim.start(a.power, aimed, nil, nil, a)
        return
      end
      local groundTarget = not (a.target ~= "position" and at.object)
      if groundTarget and game.ruleSwitch and game.ruleSwitch("CSE_RA3_SP_MIN_RANGE_CURSOR_OLD") and game.powerLocationValid then
        local validUsers = {}
        for _, id in ipairs(users) do
          if game.powerLocationValid(id, a.power, x, y) then
            validUsers[#validUsers + 1] = id
          end
        end
        if #validUsers == 0 then
          aim.start(a.power, aimed, nil, nil, a)
          return
        end
        for _, id in ipairs(validUsers) do
          game.power(id, a.power, x, y)
        end
        return
      end
      for _, id in ipairs(users) do
        if a.target ~= "position" and at.object then
          game.power(id, a.power, at.object)
        else
          game.power(id, a.power, x, y)
        end
      end
    end
    aim.start(a.power, aimed, nil, nil, a)
  else
    for _, id in ipairs(users) do
      game.power(id, a.power)
    end
  end
end

-- (E121 11-30) for scripts (tests): the ability's button clicked
function selection.useAbility()
  useAbility()
end

local function abilityStage()
  return s.root:find("abilities.0.stage")
end

local ABILITY_EXTRAS = { "numberText", "healthBar", "infiltratedOverlay", "amphibiousOverlay", "selectedOverlay" }

local function hideAbilityExtras(stage)
  for _, name in ipairs(ABILITY_EXTRAS) do
    local extra = stage:child(name)
    if extra then
      extra.visible = false
    end
  end
end

local function showAbility(a)
  s.ability = a
  local stage = abilityStage()
  if not stage then
    return
  end
  stage.visible = a ~= nil
  if not a then
    return
  end
  if not s.abilityLoaded then
    -- Uprising unified UnitSecondaryAbilityCommandButton into StandardCommandButton
    local loaded = stage:loadMovie("unitsecondaryabilitycommandbutton") or stage:loadMovie("standardcommandbutton")
    s.abilityLoaded = loaded ~= nil
    -- (R10.10) the button fills the slot, as the original's: the slot's white rectangle (hidden, at depth 1 beside the
    -- stage) is its size; the movie's own is smaller (45 of 75 pixels)
    local slot = s.abilityLoaded and atDepth(stage.parent, 1)
    if slot then
      local px0, py0, px1, py1 = slot:bounds()
      local bx0, by0, bx1, by1 = stage:bounds()
      if px1 > px0 and py1 > py0 and bx1 > bx0 and by1 > by0 then
        local k = math.min((px1 - px0) / (bx1 - bx0), (py1 - py0) / (by1 - by0))
        stage.scaleX = stage.scaleX * k
        stage.scaleY = stage.scaleY * k
      end
    end
    if not s.abilityLoaded then
      return
    end
    s.skin(stage)
    hideAbilityExtras(stage)
    for _, name in ipairs({ "timerOverlay0", "timerOverlay1" }) do
      local t = stage:child(name)
      if t then
        t.visible = false
      end
    end
    -- (E225 12-11, UI-1: UI6-16; Q42's grey button shows its box, E3) not ready (disabled): its enter and leave still
    stage.hoverDisabled = true
    -- (E227 12-11, UI-2: issue 18) its clicks while disabled too (the original's UnitSecondaryAbilityCommandButton sends OnClicked
    -- whether enabled or not, E2): useAbility takes a click only when it is usable; the right click holds, cancels what it makes
    stage.clickDisabled = true
    stage:on("rightClick", function()
      abilityRightClick()
    end)
    stage:on("click", function()
      useAbility()
    end)
    -- CustomSageEngine (E182 12-07, the interface package: PT6-C1) its tooltip: the ability's button (CommandHelpTitle at its kind), the
    -- unit a building makes itself (UNIT_BUILD: the unit's, with its cost); the box's top right at the panel's helpSite0
    stage:on("enter", function()
      helpbox.enter(stage, function()
        local a = s and s.ability
        if not a then
          return nil
        end
        local spec
        if a.type == "UNIT_BUILD" and a.object then
          spec = helpbox.objectSpec(a.object, { build = true })
        elseif a.type == "UPGRADE" and a.cmd then   -- (E227 12-11, UI-2: issue 36) the build bar's upgrade box (STAND-IN: Q36-2 E0)
          spec = helpbox.upgradeSpec(a.cmd)
        else
          local button = a.buttons and (a.buttons[a.state or 1] or a.buttons[1])
          -- (E225 12-11, UI-1: Q16 "(F)") its hot key: the ability's slot (UIMouseTacticalSelectionDetailsButtonHotKeys, E2)
          spec = helpbox.commandSpec(button, a.toggle and "Toggle" or (a.target and "Targeted") or "Instant",
                                     "UnitAbilityButtonSlot1")
        end
        if spec then
          spec.anchor = helpbox.siteAnchor(s.root:find("abilities.helpSite0"))
        end
        return spec
      end)
    end)
    stage:on("leave", function()
      helpbox.leave(stage)
    end)
  end
  local ready = (a.ready or 0) >= 1 and a.usable ~= false and not tutAbilityDisabled(a.command, s.lead or s.ids[1])
  s.abilityReady = ready
  local state = ready and "_up" or "_disabled"
  if s.abilityState ~= state then
    s.abilityState = state
    stage:gotoAndPlay(state)
    s.skin(stage)
    hideAbilityExtras(stage)
    stage.enabled = ready
  end
  local button = a.buttons and (a.buttons[a.state or 1] or a.buttons[1])
  local pic = stage:child(ready and "image" or "disabledImage")
  if pic and button and button.image and pic.image ~= button.image then
    pic.image = button.image
  end
  for _, name in ipairs({ "timerOverlay0", "timerOverlay1" }) do
    local t = stage:child(name)
    if t then
      -- (R10.11) a unit being made (UNIT_BUILD: the refinery's ore collector): how far it is, the button still usable
      -- (E227 12-11, UI-2: the playtest 12-09 issue 42, Q42 E3) the clock only for what is being made or a power recharging; not
      -- usable otherwise (an empty transport's evacuate, issue 45's paratroopers, a building that cannot make one now): grey alone
      -- (E273 12-18, CLOCK_RUNNING: R52-78 = R52C-19, A86DB0, E2 + E3) paused with progress <= 0 hides the clock; active power has ready = 0
      local hidePausedZero = a.paused and (a.ready or 0) <= 0 and (not game.ruleSwitch or game.ruleSwitch("CSE_RA3_CLOCK_RUNNING_OLD"))
      t.visible = a.progress ~= nil or (a.power ~= nil and (a.ready or 0) < 1 and not hidePausedZero)
      if t.visible then
        local f = math.floor((a.progress or a.ready or 0) * 100 + 0.5) + 1
        if t.frame ~= f then
          t:gotoAndStop(f)
        end
      end
    end
  end
end

-- --- the panel -------------------------------------------------------------------------------------

local function setState(state)
  if s.state ~= state then
    s.state = state
    s.root:gotoAndPlay(state)
  end
  for _, name in ipairs({ "infiltratedOverlay", "oreRemaining", "ammoDisplay" }) do
    local o = s.root:child(name)
    if o and o.visible then
      o.visible = false
    end
  end
end

-- a template's table (game.template), once
local function templateOf(name)
  local t = s.templates[name]
  if t == nil then
    t = game.template(name) or false
    s.templates[name] = t
  end
  return t
end

-- one type selected: its portrait and name
local function showType(o)
  s.shownTemplate = o.template   -- (E182 12-07) the portrait's tooltip
  local t = templateOf(o.template)
  local portrait = atDepth(s.root:child("portrait"), 3)
  if portrait and t and t.portrait and portrait.image ~= t.portrait then
    portrait.image = t.portrait
  end
  local name = atDepth(atDepth(s.root, 103), 1)
  if name and name.kind == "text" and o.displayName and name.text ~= o.displayName then
    name.text = o.displayName
  end
  -- (R10.10) the name in the middle of its bar (the movie's field puts the line's glyphs in its upper part: 0.2 of the
  -- bar's height above its middle; the original's too, a little less); once for each field (a new one each time the
  -- panel's state places it again)
  if name and name.kind == "text" and name.id ~= s.nameId then
    s.nameId = name.id
    name.y = name.y + NAME_DROP
  end
end

local function showSingle(o)
  local bar = s.root:child("healthBar")
  if bar then
    local pct = o.maxHealth > 0 and o.health / o.maxHealth * 100 or 0
    local f = math.max(1, math.min(101, math.floor(pct + 0.5) + 1))
    if bar.frame ~= f then
      bar:gotoAndStop(f)
    end
  end
  local rank = s.root:child("rankInd")
  if rank then
    local want = "_" .. math.min(4, math.max(1, (o.veterancy or 0) + 1))
    if s.rank ~= want then
      s.rank = want
      rank:gotoAndPlay(want)
      local image = rank:child("image")
      if image then
        image:gotoAndPlay(s.faction)
      end
    end
  end
end

-- CustomSageEngine (E182 12-07, the interface package no. 6: claude_docs/pkg_ui_1206.md; PT6-C2 / R47D-10, B207C0 -> AEF420, E2) an ore
-- node selected alone: its ore left of its MaximumGatheredValue, "%d / %d" (money), "(Depleted)" (APT:OreNodeDepleted) at none;
-- anything else hides it (a miner too: the original's panel shows no load; its overhead bar does, 528500)
local function showOre(o)
  local clip = s.root:child("oreRemaining")
  if not clip then
    return
  end
  local ore = o and o.ore
  if clip.visible ~= (ore ~= nil) then
    clip.visible = ore ~= nil
  end
  local field = ore and atDepth(clip, 1)
  if field and field.kind == "text" then
    local text = ore.left > 0 and string.format("%d / %d", ore.left, ore.max) or (ui.string("APT:OreNodeDepleted") or "(Depleted)")
    if field.text ~= text then
      field.text = text
    end
  end
  s.oreText = ore and field and field.text or nil
end

-- (E182 12-07, PT6-C4 / R47D-11; B20DD0 -> B20C90 -> SetAmmo(ClipSize, left), E2; the screenshots 01 / 06, E3) the local player's
-- unit with a weapon of RETURN_TO_BASE reload, selected alone (game.object's ammo): over the panel's health bar, its clip as pips
-- up to UnitOverlayIconSettings' AmmoPipRange (AmmoPipFrame, the shots left with an AmmoPip in; AmmoPipScale, a unit apart: 06),
-- else a grey bar of the shots left (01). The movie's own AmmoPip clip shows nothing (its script drew them, E0): done here, its
-- sizes and the bar's greys measured on 01 / 06 (STAND-IN)
local AMMO_GREYS = { 0x6E6E6E, 0xAFAFAF, 0xABABAB, 0x737373 }
local function showAmmo(o)
  local ammo = o and o.ammo
  local health = s.root:child("healthBar")
  local holder = s.ammoHolder
  if not holder or not holder.alive then
    holder = s.root:attach("AmmoPip", "e182ammo", 400)
    s.ammoHolder, s.ammoKey = holder, nil
  end
  if not holder then
    return
  end
  local icons = game.overlayIcons and game.overlayIcons()
  local key = ammo and health and icons and string.format("%d/%d", ammo.clip, ammo.left) or ""
  if key == s.ammoKey then
    return
  end
  s.ammoKey = key
  holder:clearLines()
  for _, p in ipairs(s.ammoPips or {}) do
    if p.alive then
      p:remove()
    end
  end
  s.ammoPips, s.ammoShown = {}, nil
  holder.visible = key ~= ""
  if key == "" then
    return
  end
  local x0, y0, x1 = health:localBounds()
  if not x0 then
    holder.visible = false
    return
  end
  holder.x, holder.y = x0, y0
  if ammo.clip > (icons.range or 10) then
    local w = (x1 - x0) * math.max(0, math.min(1, ammo.left / ammo.clip))
    for i, c in ipairs(AMMO_GREYS) do
      if w > 0 then
        holder:drawLine({ 0, i - 4.5, w, i - 4.5 }, c, 1)
      end
    end
    s.ammoShown = { clip = ammo.clip, left = ammo.left, kind = "bar" }
    return
  end
  local k = icons.scale or 1
  local fw, fh = (icons.frameWidth or 0) * k, (icons.frameHeight or 0) * k
  local pw, ph = (icons.pipWidth or 0) * k, (icons.pipHeight or 0) * k
  for i = 1, ammo.clip do
    local x = (i - 1) * (math.max(fw, pw) + k)
    local frame = icons.frame and holder:attach("AmmoPip", "frame" .. i, i * 2)
    if frame then
      frame.image = icons.frame
      frame.scaleX, frame.scaleY, frame.x, frame.y = fw / 100, fh / 100, x, -1 - fh
      s.ammoPips[#s.ammoPips + 1] = frame
    end
    local pip = i <= ammo.left and icons.pip and holder:attach("AmmoPip", "pip" .. i, i * 2 + 1)
    if pip then
      pip.image = icons.pip
      pip.scaleX, pip.scaleY = pw / 100, ph / 100
      pip.x, pip.y = x + (fw - pw) / 2, -1 - fh + (fh - ph) / 2
      s.ammoPips[#s.ammoPips + 1] = pip
    end
  end
  s.ammoShown = { clip = ammo.clip, left = ammo.left, kind = "pips", pips = math.min(ammo.left, ammo.clip) }
end

-- (E182 12-07, PT6-C1) the portrait's tooltip (01 / 06): the type shown (UnitTitle, HelpUnitTypeDescription, UnitDescription), the
-- box's top right at the panel's portraitHelpSite; the portrait listened to anew whenever the panel's state places it anew
local function hookPortrait()
  local p = s.root:child("portrait")
  if not p or p.id == s.portraitHooked then
    return
  end
  s.portraitHooked = p.id
  p:on("enter", function()
    helpbox.enter(p, function()
      local spec = s and s.shownTemplate and helpbox.objectSpec(s.shownTemplate)
      if spec then
        spec.anchor = helpbox.siteAnchor(s.root:child("portraitHelpSite"))
      end
      return spec
    end)
  end)
  p:on("leave", function()
    helpbox.leave(p)
  end)
end
function selection.update(ms)
  if not s or not s.root.alive or not game.inGame() then
    return
  end
  local ids = {}
  local objects = {}
  for _, id in ipairs(game.selection()) do
    local o = game.object(id)
    if o and o.owner == game.localPlayer() then
      ids[#ids + 1] = id
      objects[#objects + 1] = o
    end
  end
  s.ids = ids
  listenOpenButton()
  -- (R11.3) a flag at each selected building's rally point (its dashed line: the game draws it)
  local flags = {}
  for _, o in ipairs(objects) do
    if o.rallyX and o.structure then
      flags[#flags + 1] = { o.rallyX, o.rallyY }
    end
  end
  if #flags > 0 or s.flags then
    s.flagCount = game.rallyMarkers(flags)
    s.flags = #flags > 0 or nil
  end
  if #ids == 0 then
    local what = aim.what()
    if what == "attackMove" or what == "forceAttack" or what == "forceMove" or what == "reverseMove" or what == "rallyPoint" then
      aim.cancel()
    end
    s.units = false
    -- CustomSageEngine (E182 12-07, PT6-C2 / R47D-10) an ore node selected alone (nobody's): its portrait, name, health and ore left (B207C0
    -- gives the panel the selected object's, E2); nothing to order
    local selected = game.selection()
    local node = #selected == 1 and game.object(selected[1]) or nil
    if node and node.ore then
      s.subgroups, s.subKey, s.lead = {}, nil, nil
      setState("_singleUnit")
      showType(node)
      showSingle(node)
      showOre(node)
      showAmmo(nil)
      hookPortrait()
      showAbility(nil)
      for _, b in pairs(s.commands) do
        showCommand(b, false, false)
      end
      s.enabled = {}
      return
    end
    s.subgroups, s.subKey, s.lead = {}, nil, nil
    setState("_hide")
    showAmmo(nil)   -- (E182 12-07)
    showAbility(nil)
    for _, b in pairs(s.commands) do
      showCommand(b, false, false)
    end
    s.enabled = {}
    return
  end
  local same = true
  for _, o in ipairs(objects) do
    same = same and o.template == objects[1].template
  end
  setState(#ids == 1 and "_singleUnit" or same and "_multiUnitSingleType" or "_multiUnitMultiType")
  if same then
    showType(objects[1])
  end
  if #ids == 1 then
    showSingle(objects[1])
  end
  -- (R11.3) the subgroups: the current one's first object is the panel's
  local kinds, order = {}, {}
  for i, o in ipairs(objects) do
    if not kinds[o.template] then
      local t = templateOf(o.template)
      kinds[o.template] = { first = o, priority = t and t.subGroupPriority or DEFAULT_SUBGROUP_PRIORITY, at = i }
      order[#order + 1] = o.template
    end
  end
  local subSortOn = not game.ruleSwitch or game.ruleSwitch("CSE_RA3_SUBGROUP_SORT_HIGHLIGHT_OLD")
  table.sort(order, function(a, b)
    local ka, kb = kinds[a], kinds[b]
    if ka.priority ~= kb.priority then
      return ka.priority < kb.priority
    end
    if subSortOn and a ~= b then
      return a < b
    end
    return ka.at < kb.at
  end)
  local subKey = table.concat(order, ",")
  if subKey ~= s.subKey then
    s.subKey, s.sub = subKey, 1
  end
  s.subgroups = order
  s.sub = math.max(1, math.min(#order, s.sub or 1))
  local first = kinds[order[s.sub]].first
  s.lead = first.id
  -- the first selected object's first ability with a button and a power; (R10.10) else the unit it makes itself
  -- (UNIT_BUILD: the refinery's ore collector, the original's button there)
  local ability = nil
  for _, a in ipairs(game.abilities(first.id)) do
    if not ability and a.power and a.buttons and #a.buttons > 0 and (a.type == "SPECIAL_POWER") then
      ability = a
    end
  end
  -- CustomSageEngine (E227 12-11, UI-2: the playtest 12-09 issue 45, E3 the user's) a power that throws the passengers out (game.abilities'
  -- ejects: the Century bomber's paratroopers): grey while none of the selected ones that have it carries anyone (STAND-IN: more
  -- selected, as the evacuate's below)
  if ability and ability.ejects then
    local loaded = false
    for _, o in ipairs(objects) do
      if (o.contained or 0) > 0 then
        for _, other in ipairs(game.abilities(o.id)) do
          loaded = loaded or other.command == ability.command
        end
      end
    end
    if not loaded then
      local copy = {}
      for k, v in pairs(ability) do
        copy[k] = v
      end
      copy.usable = false
      ability = copy
    end
  end
  -- (R11.1) a transport's evacuate (EVACUATE, with its button): usable when one of the selected ones that has it
  -- carries someone and is not on the water (the Riptide ACV's description: on land only)
  local gateUnpack = not game.ruleSwitch or game.ruleSwitch("CSE_RA3_UNPACK_PROD_GATE_OLD")
  if not ability and not (gateUnpack and (first.underConstruction or first.unpacking or first.selling)) then
    for _, a in ipairs(game.abilities(first.id)) do
      if not ability and a.type == "EVACUATE" and a.buttons and #a.buttons > 0 then
        local loaded = false
        for _, o in ipairs(objects) do
          if (o.contained or 0) > 0 and not o.onWater then
            for _, other in ipairs(game.abilities(o.id)) do
              loaded = loaded or other.command == a.command
            end
          end
        end
        ability = { type = "EVACUATE", command = a.command, buttons = a.buttons, ready = loaded and 1 or 0 }
      end
    end
  end
  local gateUnpack = not game.ruleSwitch or game.ruleSwitch("CSE_RA3_UNPACK_PROD_GATE_OLD")
  if not ability and not (gateUnpack and (first.underConstruction or first.unpacking or first.selling)) then
    for _, a in ipairs(game.abilities(first.id)) do
      -- (E227 12-11, UI-2: the playtest 12-09 issue 20) only a BuildUnit button's (UnitAbilityButtonTemplate: the three refineries'
      -- miners alone, E2): a refinery's (KindOf REFINERY; its button data has no StateData, so game.abilities may give no kind for
      -- it: the calibration e227uk2), not a factory's first unit
      if not ability and a.type == "UNIT_BUILD" and a.object and (a.kind == "BuildUnit" or first.refinery) then
        -- (its button: the unit's own picture, BuildUnit; ready when the building can make one now)
        for _, c in ipairs(game.commands(first.id)) do
          if not ability and c.kind == "unit" and c.name == a.object and c.image and not c.locked then
            ability = { type = "UNIT_BUILD", command = a.command, object = a.object, buttons = { { image = c.image } },
                        ready = c.available and 1 or 0 }
            -- (R10.11) the one being made (the build bar has no page for a refinery: commandbar.lua)
            for _, e in ipairs(game.queue(first.id)) do
              if not ability.progress and e.name == a.object then
                ability.progress = e.progress or 0
              end
            end
          end
        end
      end
    end
  end
  if not ability then
    ability = upgradeAbility(first)   -- (E227 12-11, UI-2: issue 36) the outpost's upgrade
  end
  showAbility(ability)
  -- (E182 12-07, the interface package) the panel's ore and ammo, the portrait's tooltip
  showOre(#ids == 1 and objects[1] or nil)
  showAmmo(#ids == 1 and objects[1] or nil)
  hookPortrait()
  -- the orders: for units (what has a stance); (R11.3) reverse move when one of them can drive backwards; the waypoint
  -- mode button lit while it is on
  local stance = first.stance
  local units = stance ~= nil and stance ~= ""
  local reverse = false
  local attackMoves = false
  for _, o in ipairs(objects) do
    attackMoves = attackMoves or o.attackMoves ~= false
    reverse = reverse or o.canReverse == true
  end
  s.units = units
  local aimWhat = aim.what()
  if aimWhat ~= "attackMove" and s.forceAttackMove then
    s.forceAttackMove = false
    game.commandMode("forceAttack", s.ctrl == true or aimWhat == "forceAttack")
  end
  if not units and (aimWhat == "attackMove" or aimWhat == "forceAttack" or aimWhat == "forceMove" or aimWhat == "reverseMove") then
    aim.cancel()
    aimWhat = nil
  end
  s.enabled = {}
  local planning = game.planning()
  local intro = templateOf(first.template)
  intro = intro and intro.unitIntro ~= nil
  for name, b in pairs(s.commands) do
    local enabled = units and WORKING[name] == true and (name ~= "reverseMoveButton" or reverse) and
      (name ~= "attackMoveButton" or attackMoves)
    if enabled and STANCES[name] and first.stances and game.ruleSwitch and game.ruleSwitch("CSE_RA3_DEFENSE_STOP_CLEAR_OLD") then
      enabled = first.stances[STANCES[name]] == true
    end
    if name == "unitIntroButton" then
      enabled = intro
    end
    if tutElementDisabled(name) then
      enabled = false
    end
    local lit = units and (STANCES[name] == stance or (name == "waypointModeButton" and s.waypoints == true) or
                           (name == "planningModeButton" and planning) or
                           (name == "attackMoveButton" and aimWhat == "attackMove") or
                           (name == "forceAttackButton" and (aimWhat == "forceAttack" or s.ctrl == true)) or
                           (name == "forceMoveButton" and aimWhat == "forceMove") or
                           (name == "reverseMoveButton" and aimWhat == "reverseMove"))
    s.enabled[name] = enabled
    showCommand(b, enabled, lit)
  end
end

-- (R11.3) the selected buildings that let out what they make: their rally point at the next click on the ground
local function placeRally()
  local buildings = {}
  for _, id in ipairs(s.ids) do
    local o = game.object(id)
    if o and o.rallies then
      buildings[#buildings + 1] = id
    end
  end
  if #buildings == 0 then
    return
  end
  if game.tacticalCmdModes and game.tacticalCmdModes() then
    if aim.what() == "rallyPoint" then
      aim.cancel()
      return
    end
    aim.start("rallyPoint", function(x, y, at)
      for _, id in ipairs(buildings) do
        game.rally(id, x, y, at and at.object)
      end
    end, "rallyPoint")
    return
  end
  aim.start("rallyPoint", function(x, y)
    for _, id in ipairs(buildings) do
      game.rally(id, x, y)
    end
  end)
end

-- (R11.3) the keys of the orders, by their slots (hud/tactical.lua gives them after the build bar's and the aim's)
function selection.key(name, down, repeated, ctrl, alt, slot)
  if not s then
    return false
  end
  -- the modifiers held (a slot of KEY_NONE with a modifier): ForceAttack (CTRL), WaypointMode (ALT, with the button's
  -- mode); not taken (the game's own key map sees them too)
  if slot == "ForceAttack" then
    s.ctrl = down
    game.commandMode("forceAttack", down or aim.what() == "forceAttack" or (aim.what() == "attackMove" and s.forceAttackMove == true))
    return false
  end
  if slot == "WaypointMode" then
    if tutElementDisabled("WaypointModeButton") then
      return false
    end
    s.alt = down
    game.commandMode("waypoint", down or s.waypoints == true)
    if down and #s.ids > 0 and game.triggerTutorialEvent then
      game.triggerTutorialEvent("WAYPOINT_MODE_ENTERED")
    end
    return false
  end
  -- (R11.3) the planning mode: on and off with nothing selected too
  if slot == "PlanningMode" then
    if down and not repeated then
      order("planningModeButton")
    end
    return true
  end
  if not slot or #s.ids == 0 then
    return false
  end
  local button = ORDER_SLOTS[slot]
  if button then
    if not s.units then
      return false
    end
    if down and not repeated and s.enabled and s.enabled[button] then
      if slot == "ForceAttackMove" then
        s.forceAttackMove = aim.what() ~= "attackMove"
        game.commandMode("forceAttack", s.forceAttackMove or s.ctrl == true)
      end
      order(button)
    end
    return true
  end
  if slot == "UnitAbilityButtonSlot1" then
    if down and not repeated then
      useAbility()
    end
    return true
  elseif slot == "OpenAdvancedCommands" then
    if down and not repeated and s.units then
      toggleAdvanced()
    end
    return true
  elseif slot == "GoToNextSubGroup" or slot == "GoToPriorSubGroup" then
    local n = s.subgroups and #s.subgroups or 0
    if down and not repeated and n > 1 then
      s.sub = (s.sub - 1 + (slot == "GoToNextSubGroup" and 1 or -1)) % n + 1
      selection.update(0)
    end
    return true
  elseif slot == "PlaceRallyPoint" then
    if down and not repeated then
      placeRally()
    end
    return true
  end
  return false
end

function selection.attach(stage, skin, faction)
  selection.detach()
  if not stage then
    return false
  end
  s = { root = stage, skin = skin or function() end, faction = faction or "Allies", templates = {}, ids = {} }
  setUpCommands(stage)
  setState("_hide")
  return true
end

function selection.detach()
  local what = aim.what()
  if s and (what == "attackMove" or what == "forceAttack" or what == "forceMove" or what == "reverseMove") then
    aim.cancel()
  end
  if s and s.waypoints then
    game.commandMode("waypoint", false)
  end
  if s and s.flags and game.rallyMarkers then
    game.rallyMarkers({})
  end
  s = nil
end

-- (R11.3) the subgroups (templates, in order) and the current one's index
function selection.subgroups()
  return s and s.subgroups or {}, s and s.sub or 0
end

function selection.activeSubgroup()
  return s and s.subgroups and s.sub and s.subgroups[s.sub] or nil
end

-- (R11.3) how a command button is shown: "Normal_up", "Highlighted_up" (lit), "Normal_disabled", ...
function selection.commandShown(name)
  local b = s and s.commands[name]
  return b and b.shown
end

-- (R11.3) whether the waypoint mode button is on
function selection.waypointMode()
  return s ~= nil and s.waypoints == true
end

-- (R11.3) whether the advanced orders' panel is open
function selection.advancedOpen()
  return s ~= nil and s.open == true
end

-- (R11.3) how many rally point flags it shows now
function selection.rallyFlags()
  return s and s.flagCount or 0
end

function selection.state()
  return s and s.state
end

function selection.ability()
  return s and s.ability
end

function selection.abilityButton()
  return s and s.ability and abilityStage()
end

function selection.commandButton(name)
  local b = s and s.commands[name]
  return b and b.clip
end

function selection.openButton()
  return s and s.advanced and s.advanced.alive and s.advanced:child("openAdvancedCommandsButton")
end

function selection.portrait()
  local portrait = s and atDepth(s.root:child("portrait"), 3)
  return portrait and portrait.image
end

function selection.health()
  local bar = s and s.root.alive and s.root:child("healthBar")
  if not bar then
    return nil
  end
  local inner = atDepth(bar, 1)
  return bar.frame, inner ~= nil and inner.visible
end

function selection.name()
  local name = s and atDepth(atDepth(s.root, 103), 1)
  return name and name.kind == "text" and name.text or nil
end

-- (E182 12-07, for tests) the panel's ammo shown: { clip, left, kind ("pips" / "bar"), pips }, nil none; the ore text shown, nil none
function selection.ammoShown()
  return s and s.ammoShown
end

function selection.oreText()
  local clip = s and s.root:child("oreRemaining")
  return clip and clip.visible and s.oreText or nil
end
return selection
