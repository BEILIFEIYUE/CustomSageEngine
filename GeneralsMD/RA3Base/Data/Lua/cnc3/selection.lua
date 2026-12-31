-- cnc3/selection.lua -- C&C3: Tiberium Wars & Kane's Wrath Selection Details (TacticalHUDSelectionDetails)
-- and Common Command Bar (TacticalHUDCommonCommandBar).

local ui = require("ui")
local aim = require("hud.aim")
local bar = require("cnc3.commandbar")
local helpbox = require("cnc3.helpbox")
local objectives = require("cnc3.objectives")

local selection = {}

local DEFAULT_SUBGROUP_PRIORITY = 500
local EXTRAS = { "timerOverlay0", "timerOverlay1", "numberText", "healthBar", "selectedOverlay", "OnLoadOverlay" }

local COMMON_BUTTONS = {
  { name = "forceAttackButton",      image = "ForceFire",        bg = "CommandButtonBackground", glow = "0",
    helpSite = "forceAttackHelpSite",      title = "NAME:ForceAttack",      desc = "DESC:ForceAttack",      slot = "ForceAttack",      fallback = "Force Fire" },
  { name = "attackMoveButton",       image = "AttackMove",       bg = "CommandButtonBackground", glow = "1",
    helpSite = "attackMoveHelpSite",       title = "NAME:AttackMove",       desc = "DESC:AttackMove",       slot = "AttackMove",       fallback = "Attack Move" },
  { name = "forceMoveButton",        image = "ForceMove",        bg = "CommandButtonBackground", glow = "2",
    helpSite = "forceMoveHelpSite",        title = "NAME:ForceMove",        desc = "DESC:ForceMove",        slot = "ForceMove",        fallback = "Force Move" },
  { name = "reverseMoveButton",      image = "ReverseMove",      bg = "CommandButtonBackground", glow = "3",
    helpSite = "reverseMoveHelpSite",      title = "NAME:ReverseMove",      desc = "DESC:ReverseMove",      slot = "ReverseMove",      fallback = "Reverse Move" },
  { name = "waypointModeButton",     image = "WaypointMode",     bg = "CommandButtonBackground", glow = "4",
    helpSite = "waypointModeHelpSite",     title = "NAME:WaypointMode",     desc = "DESC:WaypointMode",     slot = "WaypointMode",     fallback = "Waypoint Mode" },
  { name = "planningModeButton",     image = "PlanningMode",     bg = "CommandButtonBackground", glow = "5",
    helpSite = "planningModeHelpSite",     title = "NAME:PlanningMode",     desc = "DESC:PlanningMode",     slot = "PlanningMode",     fallback = "Planning Mode" },
  { name = "aggressiveStanceButton", image = "AggressiveStance", bg = "StanceButtonBackground",  glow = "6", stance = "AGGRESSIVE",
    helpSite = "aggressiveStanceHelpSite", title = "NAME:AggressiveStance", desc = "DESC:AggressiveStance", slot = "StanceAggressive",   fallback = "Aggressive" },
  { name = "guardStanceButton",      image = "GuardStance",      bg = "StanceButtonBackground",  glow = "7", stance = "GUARD",
    helpSite = "guardStanceHelpSite",      title = "NAME:GuardStance",      desc = "DESC:GuardStance",      slot = "StanceGuard",        fallback = "Guard" },
  { name = "holdGroundStanceButton", image = "HoldGroundStance", bg = "StanceButtonBackground",  glow = "8", stance = "HOLD_POSITION",
    helpSite = "holdGroundStanceHelpSite", title = "NAME:HoldGroundStance", desc = "DESC:HoldGroundStance", slot = "StanceHoldPosition", fallback = "Hold Ground" },
  { name = "holdFireStanceButton",   image = "HoldFireStance",   bg = "StanceButtonBackground",  glow = "9", stance = "HOLD_FIRE",
    helpSite = "holdFireStanceHelpSite",   title = "NAME:HoldFireStance",   desc = "DESC:HoldFireStance",   slot = "StanceHoldFire",     fallback = "Hold Fire" },
}

local ORDER_SLOTS = {
  AttackMove         = "attackMoveButton",
  ForceAttackMove    = "attackMoveButton",
  ReverseMove        = "reverseMoveButton",
  ForceMove          = "forceMoveButton",
  PlanningMode       = "planningModeButton",
  WaypointMode       = "waypointModeButton",
  StanceAggressive   = "aggressiveStanceButton",
  StanceGuard        = "guardStanceButton",
  StanceHoldPosition = "holdGroundStanceButton",
  StanceHoldFire     = "holdFireStanceButton",
}

local s = nil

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

local function setAllDescendantText(clip, text)
  if not clip or not clip.alive then
    return
  end
  if clip.kind == "text" then
    if clip.text ~= text then
      clip.text = text
    end
    return
  end
  if clip.kind == "movieclip" then
    for _, ch in ipairs(clip:children()) do
      setAllDescendantText(ch, text)
    end
  end
end

-- --- Common Command Bar orders & button states ---------------------------------------------------

local function playCommonGlow(glowIdx)
  local ge = s and s.common and s.common.alive and s.common:child("GlowEffect")
  local g = ge and glowIdx and ge:child(glowIdx)
  if g and g.alive then
    g:gotoAndPlay("_show")
  end
end

local function triggerOrder(name, def)
  if not s then
    return
  end
  if def and def.glow then
    playCommonGlow(def.glow)
  end
  if name == "planningModeButton" then
    if game.planning then
      game.planning(not game.planning())
    end
    return
  end
  local ids = s.orderIds or {}
  if #ids == 0 then
    return
  end
  if def and def.stance then
    game.stance(ids, def.stance)
  elseif name == "stopButton" then
    game.select(ids)
    game.stop()
  elseif name == "attackMoveButton" then
    if aim.what() == "attackMove" then
      s.forceAttackMove = false
      if game.commandMode then
        game.commandMode("forceAttack", s.ctrl == true)
      end
      aim.cancel()
    else
      local clearForceAttackMove = function()
        if s then
          s.forceAttackMove = false
          if game.commandMode then
            game.commandMode("forceAttack", s.ctrl == true)
          end
        end
      end
      aim.start("attackMove", function(x, y)
        s.forceAttackMove = false
        if game.commandMode then
          game.commandMode("forceAttack", s.ctrl == true)
        end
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
        if at and at.object then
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
    game.commandMode("waypoint", s.waypoints or s.alt == true)
  end
end

local function syncCommonButton(b)
  if not b or not b.clip or not b.clip.alive then
    return
  end
  local suffix = b.selected and "Highlighted" or "Normal"
  local wantBg = b.def.bg .. suffix
  local wantImg = b.def.image .. suffix
  if b.attachedBg ~= wantBg and b.bgStage and b.bgStage.alive then
    if b.bgClip and b.bgClip.alive then
      b.bgClip:remove()
    end
    b.bgClip = b.bgStage:attach(wantBg, "clip")
    b.attachedBg = wantBg
    if b.bgClip and s.skin then
      s.skin(b.bgClip)
    end
    b.shownState = nil
  end
  if b.attachedImg ~= wantImg and b.imgStage and b.imgStage.alive then
    if b.imgClip and b.imgClip.alive then
      b.imgClip:remove()
    end
    b.imgClip = b.imgStage:attach(wantImg, "clip")
    b.attachedImg = wantImg
    if b.imgClip and s.skin then
      s.skin(b.imgClip)
    end
    b.shownState = nil
  end
  local stateLabel = "_disabled"
  if b.enabled then
    if b.down and b.over then
      stateLabel = "_down"
    elseif b.over then
      stateLabel = "_over"
    else
      stateLabel = "_up"
    end
  end
  b.clip.enabled = b.enabled
  if b.shownState ~= stateLabel then
    b.shownState = stateLabel
    if b.bgClip and b.bgClip.alive then
      b.bgClip:gotoAndStop(stateLabel)
      if s.skin then s.skin(b.bgClip) end
    end
    if b.imgClip and b.imgClip.alive then
      b.imgClip:gotoAndStop(stateLabel)
      if s.skin then s.skin(b.imgClip) end
    end
  end
end

local function setupCommonBar(commonStage)
  s.commonButtons = {}
  if not commonStage or not commonStage.alive then
    return
  end
  if s.skin then
    s.skin(commonStage)
  end
  for _, def in ipairs(COMMON_BUTTONS) do
    local clip = commonStage:child(def.name)
    if clip and clip.alive then
      local b = {
        def = def,
        clip = clip,
        bgStage = clip:child("backgroundStage"),
        imgStage = clip:child("imageStage"),
        enabled = false,
        selected = false,
        over = false,
        down = false,
      }
      clip.hoverDisabled = true
      clip.clickDisabled = true
      local site = commonStage:child(def.helpSite)
      clip:on("enter", function()
        b.over = true
        syncCommonButton(b)
        helpbox.enter(clip, function()
          local spec = helpbox.panelSpec(def.title, def.desc, def.slot, def.fallback)
          spec.anchor = helpbox.siteAnchor(site)
          return spec
        end)
      end)
      clip:on("leave", function()
        b.over = false
        b.down = false
        syncCommonButton(b)
        helpbox.leave(clip)
      end)
      clip:on("press", function()
        if b.enabled then
          b.down = true
          syncCommonButton(b)
        end
      end)
      clip:on("releaseOutside", function()
        b.down = false
        b.over = false
        syncCommonButton(b)
      end)
      clip:on("click", function()
        b.down = false
        syncCommonButton(b)
        if b.enabled then
          triggerOrder(def.name, def)
        else
          ui.sound("GuiDisabledCommandButtonClick")
        end
      end)
      syncCommonButton(b)
      s.commonButtons[def.name] = b
    end
  end
end

-- --- Unit Abilities in TacticalHUDSelectionDetails (abilities.0..5.stage) ------------------------

local function queuedOf(id, name)
  local m = nil
  for i, e in ipairs(game.queue(id)) do
    if e.name == name then
      if not m then
        m = { count = 0, first = (i == 1), held = (e.held == true), progress = e.progress or 0 }
      end
      m.count = m.count + 1
    end
  end
  return m
end

local function collectAbilities(leadObj, subgroupIds)
  local out = {}
  if not leadObj or leadObj.underConstruction or leadObj.selling or leadObj.unpacking then
    return out
  end
  local me = game.localPlayer()
  local id = leadObj.id
  if leadObj.owner == me then
  local rawAbilities = game.abilities(id) or {}
  local cmds = game.commands(id) or {}
  local tactModes = (not game.tacticalCmdModes) or game.tacticalCmdModes()

  -- Pass 1: non-upgrade unit/structure abilities
  for _, a in ipairs(rawAbilities) do
    local keep = a.kind ~= "ObjectUpgrade" and a.kind ~= "PlayerUpgrade" and a.buttons and #a.buttons > 0
    if tactModes and keep then
      keep = (a.type ~= "UNIT_BUILD") and (a.power ~= nil or a.type == "EVACUATE")
    end
    if keep then
      local stateIdx = tactModes
        and ((a.state and a.buttons[a.state]) and a.state or 1)
        or ((a.state and a.buttons[a.state + 1]) and (a.state + 1) or 1)
      local btn = a.buttons[stateIdx]
      if btn then
        local ready = a.ready or 0
        local usable = a.usable ~= false
        if tactModes and (a.type == "EVACUATE" or a.ejects) then
          local loaded = false
          for _, uid in ipairs(subgroupIds or {}) do
            local uo = game.object(uid)
            if uo and (uo.contained or 0) > 0 and (a.type ~= "EVACUATE" or not uo.onWater) then
              loaded = true
              break
            end
          end
          if a.type == "EVACUATE" then
            ready = loaded and 1 or 0
            usable = loaded
          elseif not loaded then
            usable = false
          end
        end
        out[#out + 1] = {
          type = "ABILITY",
          raw = a,
          button = btn,
          power = a.power,
          command = a.command,
          kind = a.kind,
          place = a.place,
          ready = ready,
          usable = usable,
          toggled = tactModes and ((a.state or 1) > 1) or ((a.state or 0) > 0),
          ids = subgroupIds,
        }
      end
    end
  end

  -- Pass 2: building-local UNIT_BUILD without build-bar queue (e.g., Refinery -> Harvester)
  if leadObj.structure and leadObj.refinery then
    for _, c in ipairs(cmds) do
      if c.kind == "unit" and c.name then
        local q = queuedOf(id, c.name)
        out[#out + 1] = {
          type = "UNIT_BUILD",
          object = c.name,
          cmd = c,
          image = c.image,
          queued = q,
          ready = (c.available or q ~= nil) and 1 or 0,
          usable = (c.available or q ~= nil),
          leadId = id,
        }
      end
    end
  end

  -- Pass 3: ObjectUpgrade / PlayerUpgrade abilities with button templates
  for _, a in ipairs(rawAbilities) do
    if (a.kind == "ObjectUpgrade" or a.kind == "PlayerUpgrade") and a.upgrade and a.buttons and #a.buttons > 0 then
      for _, c in ipairs(cmds) do
        if c.kind == "upgrade" and c.name == a.upgrade then
          local q = nil
          for i, e in ipairs(game.queue(id)) do
            if e.kind == "upgrade" and e.name == c.name then
              q = { count = 1, first = (i == 1), held = (e.held == true), progress = e.progress or 0 }
              break
            end
          end
          out[#out + 1] = {
            type = "UPGRADE",
            upgrade = c.name,
            cmd = c,
            button = a.buttons[1],
            queued = q,
            ready = (c.available or q ~= nil) and 1 or 0,
            usable = (c.available or q ~= nil),
            leadId = id,
          }
          break
        end
      end
    end
  end
  end

  -- Pass 4: Single-container passenger ExitContainer buttons (KW 1.02 0x00811F0A: up to 4 total slots in abilities.0..3)
  if #(subgroupIds or {}) == 1 and leadObj.passengers and game.exitContainer then
    for _, p in ipairs(leadObj.passengers) do
      if #out >= 4 then
        break
      end
      if p and (me == nil or me < 0 or p.owner == me) then
        local pt = p.template and game.template(p.template) or nil
        out[#out + 1] = {
          type = "EXIT_CONTAINER",
          passengerId = p.id,
          containerId = id,
          template = p.template,
          tmpl = pt,
          image = (pt and (pt.image or pt.portrait)) or p.image,
          health = p.health or 0,
          maxHealth = p.maxHealth or 0,
          ready = 1,
          usable = not leadObj.onWater,
        }
      end
    end
  end

  return out
end

local function activateAbility(entry, rightClick)
  if not entry then
    return
  end
  if rightClick then
    local byType = game.holdByType and game.holdByType()
    if entry.type == "UNIT_BUILD" and entry.leadId and entry.object then
      local q = queuedOf(entry.leadId, entry.object)
      if not q then return end
      if byType or (q.first and not q.held) then
        game.hold(entry.leadId, entry.object, true)
      else
        game.cancelProduce(entry.leadId, entry.object, 1)
      end
    elseif entry.type == "UPGRADE" and entry.leadId and entry.queued then
      if (byType or entry.queued.first) and not entry.queued.held then
        game.hold(entry.leadId, entry.upgrade, true)
      else
        game.cancelResearch(entry.leadId, entry.upgrade)
      end
    end
    return
  end

  if not entry.usable or (entry.ready or 0) < 1 then
    ui.sound("GuiDisabledCommandButtonClick")
    return
  end

  if entry.type == "UNIT_BUILD" then
    local q = queuedOf(entry.leadId, entry.object)
    if q and q.first and q.held and not (game.holdByType and game.holdByType()) then
      game.hold(entry.leadId, entry.object, false)
    else
      game.produce(entry.leadId, entry.object, (ui.input and ui.input.shift) and 5 or 1)
    end
    return
  elseif entry.type == "UPGRADE" then
    if entry.queued and entry.queued.held then
      game.hold(entry.leadId, entry.upgrade, false)
    elseif not entry.queued then
      game.research(entry.leadId, entry.upgrade)
    end
    return
  elseif entry.type == "EXIT_CONTAINER" then
    if game.exitContainer and entry.passengerId then
      game.exitContainer(entry.passengerId, entry.containerId)
    end
    return
  end

  -- ABILITY:
  local raw = entry.raw
  local btn = entry.button
  local tactModes = (not game.tacticalCmdModes) or game.tacticalCmdModes()
  if raw.kind == "Unpack" and raw.place and raw.power then
    local leadId = entry.ids and entry.ids[1]
    if leadId then
      bar.placeFrom(leadId, raw.place, raw.power)
    end
    return
  end
  if raw.evacuate or (tactModes and raw.type == "EVACUATE") then
    game.select(entry.ids)
    if game.evacuate then
      game.evacuate()
    elseif raw.power then
      for _, uid in ipairs(entry.ids) do
        game.power(uid, raw.power)
      end
    end
    return
  end
  local targetKind = tactModes and raw.target
    or (not tactModes and ((btn and btn.targetType == 2 and "object") or (btn and btn.targetType == 3 and "either") or "position"))
    or nil
  local hasTarget = tactModes
    and (targetKind == "position" or targetKind == "object" or targetKind == "either")
    or (((btn and btn.targets) or 0) > 0)
  if hasTarget and raw.power then
    local aimName = tactModes and tostring(raw.power) or ("ability:" .. tostring(raw.power))
    if aim.what() == aimName then
      aim.cancel()
      return
    end
    local castIds = entry.ids or {}
    if tactModes then
      local readyIds = {}
      for _, uid in ipairs(castIds) do
        for _, other in ipairs(game.abilities(uid) or {}) do
          if other.command == raw.command and other.power and (other.ready or 0) >= 1 and other.usable ~= false then
            readyIds[#readyIds + 1] = uid
            break
          end
        end
      end
      if #readyIds > 0 then
        castIds = readyIds
      end
    end
    local aimInfo = {
      target = targetKind,
      relations = tactModes and raw.relations or (btn and btn.relations),
      source = castIds[1],
    }
    local function aimed(x, y, at)
      if tactModes then
        if targetKind ~= "position" and at and at.object and game.powerTakes then
          local taken = false
          for _, uid in ipairs(castIds) do
            if game.powerTakes(raw.power, at.object, uid) then
              taken = true
              game.power(uid, raw.power, at.object)
            end
          end
          if taken then
            return
          end
          at = { x = x, y = y }
        end
        if targetKind == "object" and not (at and at.object) then
          aim.start(aimName, aimed, nil, nil, aimInfo)
          return
        end
        for _, uid in ipairs(castIds) do
          if targetKind ~= "position" and at and at.object then
            game.power(uid, raw.power, at.object)
          else
            game.power(uid, raw.power, x, y)
          end
        end
        return
      end
      for _, uid in ipairs(castIds) do
        if (btn.targetType == 2 or btn.targetType == 3) and at and at.object and (not game.powerTakes or game.powerTakes(raw.power, at.object, uid)) then
          game.power(uid, raw.power, at.object)
        elseif btn.targetType ~= 2 then
          game.power(uid, raw.power, x, y)
        end
      end
    end
    aim.start(aimName, aimed, nil, nil, aimInfo)
    return
  end
  if raw.power then
    for _, uid in ipairs(entry.ids) do
      game.power(uid, raw.power)
    end
  end
end

local function setupAbilitySlots(root)
  s.abilitySlots = {}
  local holder = root:child("abilities")
  if not holder or not holder.alive then
    return
  end
  for idx = 0, 5 do
    local wrap = holder:child(tostring(idx))
    local stg = wrap and wrap:child("stage")
    if stg and stg.alive and stg:loadMovie("standardcommandbutton") then
      if s.skin then
        s.skin(stg)
      end
      for _, nm in ipairs(EXTRAS) do
        local ex = stg:child(nm)
        if ex then ex.visible = false end
      end
      stg.visible = false
      stg.hoverDisabled = true
      stg.clickDisabled = true
      local site = holder:child("helpSite" .. tostring(idx))
      local slot = {
        index = idx + 1,
        stage = stg,
        site = site,
        entry = nil,
        state = nil,
      }
      stg:on("click", function()
        activateAbility(slot.entry, false)
      end)
      stg:on("rightClick", function()
        activateAbility(slot.entry, true)
      end)
      stg:on("enter", function()
        for _, nm in ipairs({ "RollOver", "RollOverTop" }) do
          local r = stg:child(nm)
          if r and stg.enabled then r:gotoAndPlay("_show") end
        end
        helpbox.enter(stg, function()
          local e = slot.entry
          if not e then return nil end
          local hk = "UnitAbilityButtonSlot" .. tostring(slot.index)
          local spec
          if e.type == "UNIT_BUILD" then
            spec = helpbox.objectSpec(e.object, { build = true, cost = e.cmd and e.cmd.cost, producer = e.leadId, hotKeySlot = hk })
          elseif e.type == "UPGRADE" then
            spec = helpbox.upgradeSpec(e.cmd, hk)
          elseif e.type == "EXIT_CONTAINER" then
            local unitName = (e.tmpl and e.tmpl.displayName) or e.template or ""
            local fmt = ui.string("NAME:ExitContainer") or "Evacuate %s"
            local title = fmt:gsub("%%l?s", function() return unitName end, 1)
            local desc = ui.string("DESC:ExitContainer") or ""
            spec = {
              kind = "command",
              title = title,
              description = desc,
              hotKey = helpbox.hotKeyText(hk),
            }
          else
            spec = helpbox.commandSpec(e.button, hk)
          end
          if spec then
            spec.anchor = helpbox.siteAnchor(slot.site)
          end
          return spec
        end)
      end)
      stg:on("leave", function()
        for _, nm in ipairs({ "RollOver", "RollOverTop" }) do
          local r = stg:child(nm)
          if r then r:gotoAndPlay("_hide") end
        end
        helpbox.leave(stg)
      end)
      s.abilitySlots[#s.abilitySlots + 1] = slot
    end
  end
end

local function refreshAbilitySlots(abilities)
  for i, slot in ipairs(s.abilitySlots or {}) do
    local e = abilities[i]
    local b = slot.stage
    if b and b.alive then
      slot.entry = e
      if not e then
        if b.visible then
          helpbox.leave(b)
          b.visible = false
        end
      else
        b.visible = true
        local ready = e.ready or 0
        local enabled = e.usable and ready >= 1
        if e.type == "UPGRADE" and e.queued then
          enabled = true
        elseif e.type == "UNIT_BUILD" and e.queued then
          enabled = true
        end
        if e.command and objectives.isAbilityDisabled(e.command, s and s.lead) then
          enabled = false
        elseif e.type == "UNIT_BUILD" and e.object and objectives.isBuildDisabled(e.object) then
          enabled = false
        end
        local wantState = enabled and "_up" or "_disabled"
        if slot.state ~= wantState then
          slot.state = wantState
          b:gotoAndStop(wantState)
          b.enabled = enabled
          if s.skin then s.skin(b) end
        end
        local onload = b:child("OnLoadOverlay")
        if onload then onload.visible = false end

        local imgName = (e.button and e.button.image) or e.image or (e.cmd and e.cmd.image)
        local pic = b:child(enabled and "image" or "disabledImage")
        if pic and imgName and pic.image ~= imgName then
          pic.image = imgName
        end

        local progress = nil
        if e.type == "ABILITY" and ready < 1 and ready > 0 then
          progress = ready
        elseif (e.type == "UNIT_BUILD" or e.type == "UPGRADE") and e.queued then
          progress = e.queued.progress or 0
        end
        local showTimer = (progress ~= nil)
        for _, nm in ipairs({ "timerOverlay0", "timerOverlay1" }) do
          local t = b:child(nm)
          if t then
            t.visible = showTimer
            if showTimer then
              local f = math.max(1, math.min(101, math.floor(progress * 100 + 0.5) + 1))
              if t.frame ~= f then t:gotoAndStop(f) end
            end
          end
        end

        local selOverlay = b:child("selectedOverlay")
        local highlighted = (e.toggled == true) or (e.raw and e.raw.power and
          (aim.what() == tostring(e.raw.power) or aim.what() == ("ability:" .. tostring(e.raw.power))))
        if selOverlay and slot.highlighted ~= highlighted then
          slot.highlighted = highlighted
          selOverlay.visible = highlighted
          if highlighted then
            selOverlay:gotoAndPlay("_show")
            if s.skin then s.skin(selOverlay) end
          end
        end

        local numClip = b:child("numberText")
        if numClip then
          local qCount = e.type == "UNIT_BUILD" and e.queued and e.queued.count or nil
          numClip.visible = (qCount ~= nil and qCount > 0)
          if qCount and qCount > 0 then
            setAllDescendantText(numClip, tostring(qCount))
          end
        end

        local healthClip = b:child("healthBar")
        if healthClip then
          local showHealth = (e.type == "EXIT_CONTAINER")
          healthClip.visible = showHealth
          if showHealth then
            local pct = (e.maxHealth or 0) > 0 and (e.health / e.maxHealth * 100) or 0
            local f = math.max(1, math.min(101, math.floor(pct + 0.5) + 1))
            if healthClip.frame ~= f then
              healthClip:gotoAndStop(f)
            end
          end
        end
      end
    end
  end
end

-- --- Selection Details Panel update --------------------------------------------------------------

local function updateSelectionAndCommon()
  local rawSel = game.selection() or {}
  local objs = {}
  local groups, byTemplate = {}, {}
  local me = game.localPlayer()

  for idx, id in ipairs(rawSel) do
    local o = game.object(id)
    if o and o.template then
      objs[#objs + 1] = o
      local g = byTemplate[o.template]
      if not g then
        local t = game.template(o.template)
        g = {
          template = o.template,
          tmpl = t,
          ids = {},
          objs = {},
          priority = (t and t.subGroupPriority) or DEFAULT_SUBGROUP_PRIORITY,
          firstIdx = idx,
        }
        byTemplate[o.template] = g
        groups[#groups + 1] = g
      end
      g.ids[#g.ids + 1] = id
      g.objs[#g.objs + 1] = o
    end
  end

  table.sort(groups, function(a, b)
    if a.priority ~= b.priority then
      return a.priority < b.priority
    end
    return a.firstIdx < b.firstIdx
  end)

  local selKey = table.concat(rawSel, ",")
  if selKey ~= s.lastSelKey then
    s.lastSelKey = selKey
    s.subIndex = 1
  end
  if s.subIndex > #groups then
    s.subIndex = 1
  end
  s.groups = groups

  local activeGroup = groups[s.subIndex]
  local lead = activeGroup and activeGroup.objs[1] or nil
  local leadTmpl = activeGroup and activeGroup.tmpl or nil
  s.lead = lead and lead.id or nil

  local root = s.details
  if root and root.alive then
    local wantState
    if #objs == 0 then
      wantState = "_hide"
    elseif #objs == 1 then
      wantState = "_singleUnit"
    elseif #groups == 1 then
      wantState = "_multiUnitSingleType"
    else
      wantState = "_multiUnitMultiType"
    end
    if s.panelState ~= wantState then
      s.panelState = wantState
      root:gotoAndPlay(wantState)
      if s.skin then
        s.skin(root)
      end
      s.portraitBoundId = nil
    end

    if wantState == "_singleUnit" or wantState == "_multiUnitSingleType" then
      local portrait = root:child("portrait")
      if portrait and portrait.alive then
        local pImg = portrait:child("image")
        local pic = (leadTmpl and (leadTmpl.portrait or leadTmpl.image)) or (lead and lead.image) or nil
        if pImg and pic and pImg.image ~= pic then
          pImg.image = pic
        end
        if portrait.id ~= s.portraitBoundId then
          s.portraitBoundId = portrait.id
          local pSite = root:child("portraitHelpSite")
          portrait:on("enter", function()
            helpbox.enter(portrait, function()
              if not s or not s.lead then return nil end
              local lo = game.object(s.lead)
              local spec = lo and helpbox.objectSpec(lo.template)
              if spec then
                spec.anchor = helpbox.siteAnchor(pSite)
              end
              return spec
            end)
          end)
          portrait:on("leave", function()
            helpbox.leave(portrait)
          end)
        end
      end

      -- Unit name clip at depth 28
      local nameClip = atDepth(root, 28)
      if nameClip and leadTmpl then
        setAllDescendantText(nameClip, (leadTmpl.displayName or lead.template or "") .. "&dropshadow")
      end

      if wantState == "_singleUnit" and lead then
        local hb = root:child("healthBar")
        if hb and hb.alive then
          local pct = (lead.maxHealth or 0) > 0 and (lead.health / lead.maxHealth * 100) or 0
          local f = math.max(1, math.min(101, math.floor(pct + 0.5) + 1))
          if hb.frame ~= f then
            hb:gotoAndStop(f)
          end
        end
        local rankInd = root:child("rankInd")
        if rankInd and rankInd.alive then
          local rank = math.max(1, math.min(4, (lead.veterancy or 0) + 1))
          local wantRank = "_" .. tostring(rank)
          if s.lastRank ~= wantRank or s.lastRankId ~= rankInd.id then
            s.lastRank = wantRank
            s.lastRankId = rankInd.id
            rankInd:gotoAndStop(wantRank)
            local rImg = rankInd:child("image")
            if rImg and s.skin then
              s.skin(rImg)
            end
          end
        end
        local upgrades = root:child("upgrades")
        if upgrades and upgrades.alive and s.lastUpgradesId ~= upgrades.id then
          s.lastUpgradesId = upgrades.id
          upgrades:gotoAndStop("_0")
        end
      elseif wantState == "_multiUnitSingleType" then
        -- Unit quantity clip at depth 36
        local qtyClip = atDepth(root, 36)
        if qtyClip then
          setAllDescendantText(qtyClip, tostring(#objs) .. "&dropshadow")
        end
      end
    end

    local abilities = (activeGroup and lead) and collectAbilities(lead, activeGroup.ids) or {}
    refreshAbilitySlots(abilities)
  end

  -- Update Common Command Bar button states
  local ownedMobile = {}
  local anyAttackMoves, anyCanAttack, anyCanMove, anyCanReverse = false, false, false, false
  local anyStance = {}
  local leadStance = lead and lead.owner == me and lead.stance or nil

  for _, o in ipairs(objs) do
    if o.owner == me then
      if not o.structure then
        ownedMobile[#ownedMobile + 1] = o.id
        anyCanMove = true
        if o.attackMoves then anyAttackMoves = true end
        if o.canReverse then anyCanReverse = true end
      end
      if o.weapon or o.attackMoves or (o.stances ~= nil) then
        anyCanAttack = true
      end
      if o.stances then
        for stName, allowed in pairs(o.stances) do
          if allowed then anyStance[stName] = true end
        end
      elseif not o.structure then
        anyStance.AGGRESSIVE = true
        anyStance.GUARD = true
        anyStance.HOLD_POSITION = true
        anyStance.HOLD_FIRE = true
      end
    end
  end
  s.orderIds = (#ownedMobile > 0) and ownedMobile or (activeGroup and lead and lead.owner == me and activeGroup.ids or {})

  local aimNow = aim.what()
  local planningOn = (game.planning and game.planning() == true) or false
  local waypointOn = (s.waypoints == true) or (s.alt == true)

  for name, b in pairs(s.commonButtons or {}) do
    local en, sel = false, false
    if name == "planningModeButton" then
      en = (game.planning ~= nil) and (#s.orderIds > 0 or planningOn)
      sel = planningOn
    elseif name == "waypointModeButton" then
      en = anyCanMove
      sel = anyCanMove and waypointOn
    elseif name == "attackMoveButton" then
      en = anyAttackMoves or anyCanMove
      sel = (aimNow == "attackMove")
    elseif name == "forceAttackButton" then
      en = anyCanAttack or (#s.orderIds > 0 and not (lead and lead.structure and not lead.weapon))
      sel = (aimNow == "forceAttack") or (en and s.ctrl == true)
    elseif name == "forceMoveButton" then
      en = anyCanMove
      sel = (aimNow == "forceMove")
    elseif name == "reverseMoveButton" then
      en = anyCanReverse
      sel = (aimNow == "reverseMove")
    elseif b.def.stance then
      en = (#s.orderIds > 0) and (anyStance[b.def.stance] == true)
      sel = en and (leadStance == b.def.stance)
    end
    if en and objectives.isElementDisabled(name) then
      en = false
    end
    b.enabled = en
    b.selected = sel
    syncCommonButton(b)
  end
end

function selection.attach(detailsStage, commonStage, skinFn, faction)
  selection.detach()
  s = {
    details = detailsStage,
    common = commonStage,
    skin = skinFn,
    faction = faction,
    panelState = nil,
    groups = {},
    subIndex = 1,
    orderIds = {},
    waypoints = false,
    ctrl = false,
    alt = false,
  }
  if detailsStage and detailsStage.alive then
    detailsStage:gotoAndStop("_hide")
    if skinFn then skinFn(detailsStage) end
    setupAbilitySlots(detailsStage)
  end
  if commonStage and commonStage.alive then
    setupCommonBar(commonStage)
  end
  return true
end

function selection.detach()
  if s and game.commandMode then
    game.commandMode("forceAttack", false)
    game.commandMode("waypoint", false)
  end
  s = nil
end

function selection.update(ms)
  if not s or not game.inGame() then
    return
  end
  updateSelectionAndCommon()
end

function selection.key(key, down, repeated, ctrl, alt, slot)
  if not s then
    return false
  end
  if key == "LCTRL" or key == "RCTRL" then
    s.ctrl = down == true
    if game.commandMode then
      game.commandMode("forceAttack", s.ctrl or aim.what() == "forceAttack" or (aim.what() == "attackMove" and s.forceAttackMove == true))
    end
    return false
  elseif key == "LALT" or key == "RALT" then
    s.alt = down == true
    if game.commandMode then
      game.commandMode("waypoint", s.waypoints or s.alt)
    end
    return false
  end

  if not down or repeated then
    return false
  end

  if key == "TAB" and s.groups and #s.groups > 1 then
    if ui.input and ui.input.shift then
      s.subIndex = ((s.subIndex - 2) % #s.groups) + 1
    else
      s.subIndex = (s.subIndex % #s.groups) + 1
    end
    return true
  end

  if slot == "Stop" or (not slot and key == "S" and not ctrl and not alt) then
    if s.orderIds and #s.orderIds > 0 then
      game.select(s.orderIds)
      game.stop()
      return true
    end
  end

  local btnName = slot and ORDER_SLOTS[slot]
  local isForceAttackMove = (slot == "ForceAttackMove")
  if not btnName and not alt then
    if ctrl and key == "A" and (not game.tacticalCmdModes or game.tacticalCmdModes()) then
      btnName = "attackMoveButton"
      isForceAttackMove = true
    elseif not ctrl then
      if key == "A" then btnName = "attackMoveButton"
      elseif key == "D" then btnName = "reverseMoveButton"
      elseif key == "G" then btnName = "forceMoveButton" end
    end
  end
  if btnName then
    local b = s.commonButtons and s.commonButtons[btnName]
    if b and b.enabled then
      if isForceAttackMove then
        s.forceAttackMove = (aim.what() ~= "attackMove")
        if game.commandMode then
          game.commandMode("forceAttack", s.forceAttackMove or s.ctrl == true)
        end
      end
      triggerOrder(btnName, b.def)
      return true
    end
  end

  local abilIdx = slot and tonumber(slot:match("^UnitAbilityButtonSlot(%d+)$"))
  if abilIdx and s.abilitySlots and s.abilitySlots[abilIdx] then
    local aslot = s.abilitySlots[abilIdx]
    if aslot.entry and aslot.stage and aslot.stage.visible then
      activateAbility(aslot.entry, false)
      return true
    end
  end

  if slot == "PlaceRallyPoint" or (ctrl and key == "R") then
    local rallyBuildings = {}
    for _, id in ipairs(game.selection() or {}) do
      local o = game.object(id)
      if o and o.owner == game.localPlayer() and o.rallies then
        rallyBuildings[#rallyBuildings + 1] = id
      end
    end
    if #rallyBuildings > 0 then
      if game.tacticalCmdModes and game.tacticalCmdModes() then
        if aim.what() == "rallyPoint" then
          aim.cancel()
        else
          aim.start("rallyPoint", function(x, y, at)
            for _, bid in ipairs(rallyBuildings) do
              game.rally(bid, x, y, at and at.object)
            end
          end, "rallyPoint")
        end
        return true
      end
      aim.start("rallyPoint", function(x, y, at)
        for _, bid in ipairs(rallyBuildings) do
          game.rally(bid, x, y, at and at.object)
        end
      end)
      return true
    end
  end

  return false
end

function selection.state()
  return s and s.panelState or nil
end

function selection.commandButton(name)
  local b = s and s.commonButtons and s.commonButtons[name]
  return b and b.clip or nil
end

function selection.abilityButtonFor(ref)
  if not s or not ref then
    return nil
  end
  if ref.objectId then
    local matched = false
    for _, id in ipairs(game.selection() or {}) do
      if id == ref.objectId then
        matched = true
        break
      end
    end
    if not matched then
      return nil
    end
  end
  local wantCmd = ref.command and string.lower(tostring(ref.command)) or nil
  for _, slot in ipairs(s.abilitySlots or {}) do
    if slot.stage and slot.stage.alive and slot.stage.visible and slot.entry then
      if not wantCmd or wantCmd == "" or string.lower(tostring(slot.entry.command or "")) == wantCmd then
        return slot.stage
      end
    end
  end
  return nil
end

return selection
