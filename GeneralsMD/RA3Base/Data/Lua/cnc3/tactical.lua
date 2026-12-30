-- cnc3/tactical.lua -- C&C3: Tiberium Wars ("cc3") & Kane's Wrath ("kw") in-game TacticalHUD controller.
--
-- Wires CC3/KW's TacticalHUD.apt (`main.*` sub-stages), replicates SetDisplayResolution widescreen anchoring,
-- hides authoring placeholder surfaces / inputShields so 3D world clicks are never intercepted, skins HUD clips
-- to GDI / NOD / Alien (plus KW subfactions where present), and drives:
--   - main.radar                    (TacticalHUDRadar)
--   - main.energyMeter              (TacticalHUDEnergyMeter)
--   - main.commandModeBar           (TacticalHUDCommandModeBar)
--   - main.mainCommandBar           (TacticalHUDMainCommandBar -> cnc3/commandbar.lua)
--   - main.selectionDetails         (TacticalHUDSelectionDetails -> cnc3/selection.lua)
--   - main.commonCommandBar         (TacticalHUDCommonCommandBar -> cnc3/selection.lua)
--   - main.playerPowersBar          (TacticalHUDPlayerPowersBar)
--   - main.specialPowerTimerDisplay (TacticalHUDSpecialPowerTimers)
--   - main.helpBox                  (HelpBox -> cnc3/helpbox.lua)
--   - ESC / Pause                   (TacticalPauseDialog -> cnc3/pausemenu.lua)

local ui = require("ui")
local widgets = require("cnc3.widgets")
local dialogs = require("cnc3.dialogs")
local aim = require("hud.aim")
local helpbox = require("cnc3.helpbox")
local pausemenu = require("cnc3.pausemenu")
local commandbar = require("cnc3.commandbar")
local selection = require("cnc3.selection")
local objectives = require("cnc3.objectives")

local hud = {}

local STAGE_W, STAGE_H = 1024, 768
local HUD_SETTLED_FRAME = 14 -- 1-indexed settled stop frame of `_fadeIn` where `main` has color=ffffffff

local PARTS = {
  { "main.selectionDetails",         "tacticalhudselectiondetails" },
  { "main.mainCommandBar",           "tacticalhudmaincommandbar" },
  { "main.radar",                    "tacticalhudradar" },
  { "main.energyMeter",              "tacticalhudenergymeter" },
  { "main.commandModeBar",           "tacticalhudcommandmodebar" },
  { "main.commonCommandBar",         "tacticalhudcommoncommandbar" },
  { "main.playerPowersBar",          "tacticalhudplayerpowersbar" },
  { "main.specialPowerTimerDisplay", "tacticalhudspecialpowertimers" },
  { "main.helpBox",                  "helpbox" },
}

-- Unused rendering surfaces & input shields that must be hidden so they neither render grey placeholder boxes
-- nor set `hit.content = true` over the 3D tactical viewport.
local HIDDEN = {
  "floatingTextSurface",
  "selectionFeedbackSurface",
  "letterBoxLayer",
  "inputShield",
  "cutSceneStage",
  "dialogStage",
  "subtitlePanelSurface",
  "main.telestratorSurface",
  "main.timerSurface",
  "main.objectiveIndicatorStage",
  "main.ticker",
  "main.militaryCaptionSurface",
  "main.messageSurface",
  "main.voiceChatControl",
  "main.observerControl",
  "main.telestratorControl",
  "main.popUpMetaStage",
  "main.gadgetInputShieldStage",
  "main.gadgetFlashStage",
}

-- Authoring-time coordinates on `main` (character 35 in TacticalHUD.apt, 1024x768) for SetDisplayResolution anchoring:
local LEFT_ANCHORED = {
  { "main.commonCommandBar",         0 },
  { "main.ticker",                   0 },
  { "main.specialPowerTimerDisplay", 0 },
  { "main.playerPowersBar",          0 },
}
local RIGHT_ANCHORED = {
  { "main.selectionDetails",    799 },
  { "main.sidebarFrame",        776 },
  { "main.mainCommandBar",      799 },
  { "main.resourceDisplay",     851 },
  { "main.radar",               811 },
  { "main.energyMeter",         801 },
  { "main.energyMeterHelpSite", 792.95 },
  { "main.commandModeBar",      808.5 },
}
local TOP_ANCHORED = {
  { "main.sidebarFrame",             -1 },
  { "main.mainCommandBar",           244 },
  { "main.resourceDisplay",          220 },
  { "main.radar",                    40 },
  { "main.energyMeter",              41 },
  { "main.energyMeterHelpSite",      41 },
  { "main.commandModeBar",           5 },
  { "main.playerPowersBar",          120 },
  { "main.specialPowerTimerDisplay", 0 },
}
local BOTTOM_ANCHORED = {
  { "main.selectionDetails", 558 },
  { "main.commonCommandBar", 733 },
  { "main.ticker",           737 },
}

local FACTION_SKIN = {
  GDI          = { base = "GDI",   sub = "GDI" },
  SteelTalons  = { base = "GDI",   sub = "SteelTalons" },
  ZOCOM        = { base = "GDI",   sub = "ZOCOM" },
  NOD          = { base = "NOD",   sub = "NOD" },
  Nod          = { base = "NOD",   sub = "NOD" },
  BlackHand    = { base = "NOD",   sub = "BlackHand" },
  MarkedOfKane = { base = "NOD",   sub = "MarkedOfKane", alt = "MarkedofKane" },
  Alien        = { base = "Alien", sub = "Alien" },
  Reaper17     = { base = "Alien", sub = "Reaper17",     alt = "Traveler17" },
  Traveler59   = { base = "Alien", sub = "Traveler59" },
}

local function resolveFactionInfo()
  local p = game.player()
  local side = (p and p.side) or "GDI"
  if FACTION_SKIN[side] then
    return FACTION_SKIN[side]
  end
  local stripped = tostring(side):gsub("^Faction", ""):gsub("^CC3", ""):gsub("^KW", "")
  if FACTION_SKIN[stripped] then
    return FACTION_SKIN[stripped]
  end
  local low = string.lower(stripped)
  if low:find("nod") or low:find("kane") or low:find("hand") then
    return FACTION_SKIN.NOD
  elseif low:find("alien") or low:find("scrin") or low:find("reaper") or low:find("travel") then
    return FACTION_SKIN.Alien
  end
  return FACTION_SKIN.GDI
end

local function toFaction(obj, info, depth)
  if not obj or not obj.alive or depth > 24 or obj.kind ~= "movieclip" then
    return
  end
  obj:gotoAndStop(info.base)
  if info.sub and info.sub ~= info.base then
    if not obj:gotoAndStop(info.sub) and info.alt then
      obj:gotoAndStop(info.alt)
    end
  end
  for _, child in ipairs(obj:children()) do
    toFaction(child, info, depth + 1)
  end
end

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

-- --- Widescreen layout (TacticalHUD.tac SetDisplayResolution) ------------------------------------

local function applyDisplayResolution(screen, force)
  if not screen or not screen.alive then
    return
  end
  local vw, vh = ui.viewport()
  if not vw or not vh or vw <= 0 or vh <= 0 then
    return
  end
  if not force and hud.lastVW == vw and hud.lastVH == vh then
    return
  end
  hud.lastVW, hud.lastVH = vw, vh

  local scale = math.min(vw / STAGE_W, vh / STAGE_H)
  if scale <= 0 then
    return
  end
  local displayWidth = vw / scale
  local displayHeight = vh / scale
  local displayLeft = (STAGE_W - displayWidth) * 0.5
  local displayTop = (STAGE_H - displayHeight) * 0.5

  for _, item in ipairs(LEFT_ANCHORED) do
    local c = screen:find(item[1])
    if c and c.alive then
      c.x = displayLeft + item[2]
    end
  end
  for _, item in ipairs(RIGHT_ANCHORED) do
    local c = screen:find(item[1])
    if c and c.alive then
      local rightMargin = STAGE_W - item[2]
      c.x = displayLeft + displayWidth - rightMargin
    end
  end
  for _, item in ipairs(TOP_ANCHORED) do
    local c = screen:find(item[1])
    if c and c.alive then
      c.y = displayTop + item[2]
    end
  end
  for _, item in ipairs(BOTTOM_ANCHORED) do
    local c = screen:find(item[1])
    if c and c.alive then
      local bottomMargin = STAGE_H - item[2]
      c.y = displayTop + displayHeight - bottomMargin
    end
  end
end

-- --- Money display (`main.resourceDisplay`, text holder at depth 5 -> depth 1) -------------------

local function showMoney(screen, money)
  local display = screen:find("main.resourceDisplay")
  if not display or not display.alive then
    return
  end
  local holder = atDepth(display, 5) or display
  setAllDescendantText(holder, tostring(money or 0))
end

-- --- Radar (`main.radar` -> TacticalHUDRadar) ----------------------------------------------------

local RADAR_EMPTY = {
  "inputCatcher", "taintSurface", "objectsSurface", "shroudSurface",
  "buildQueueStage", "objectiveStage", "pingSurface", "staticSurface", "viewBoxSurface",
}
local RADAR_OPENED_FRAME = 11 -- 1-indexed (0-indexed frame 10 `hide "inputShield" stop`)
local RADAR_CLOSED_FRAME = 20

local radarState = nil

local function radarToWorld(x, y)
  local surf = radarState and radarState.surface
  if not surf or not surf.alive then
    return nil
  end
  local x0, y0, x1, y1 = surf:bounds()
  if not x0 then
    return nil
  end
  return game.radarToWorld(x, y, x0, y0, x1, y1)
end

local function radarEnterable(ids, x, y)
  local best, bestD = nil, nil
  for _, id in ipairs(game.objects({ x = x, y = y, radius = 90 })) do
    local o = game.object(id)
    if o and o.structure and o.shroud ~= "shrouded" then
      local d = (o.x - x) ^ 2 + (o.y - y) ^ 2
      if not bestD or d < bestD then
        for _, u in ipairs(ids) do
          if game.canEnter(u, id) then
            best, bestD = id, d
            break
          end
        end
      end
    end
  end
  return best
end

local function attachRadar(stage, skinFn)
  radarState = nil
  if not stage or not stage.alive then
    return
  end
  local panel = stage:child("panel")
  local surface = panel and panel:child("terrainSurface")
  local shield = stage:child("inputShield")
  local jammed = stage:child("jammedMessage")
  local movieSurf = stage:child("movieSurface")
  if movieSurf then
    movieSurf.visible = false
  end
  if jammed then
    jammed.visible = false
  end
  if panel then
    for _, nm in ipairs(RADAR_EMPTY) do
      local c = panel:child(nm)
      if c then c.visible = false end
    end
    panel.visible = false
  end
  if not surface then
    return
  end
  surface.surface = "radar"
  radarState = {
    root = stage,
    panel = panel,
    surface = surface,
    shield = shield,
    jammed = jammed,
    skin = skinFn,
    open = false,
    dragging = false,
    jamSeconds = 0,
  }
  skinFn(stage)

  surface:on("press", function()
    local wx, wy = radarToWorld(ui.mouse())
    if not wx then return end
    if aim.what() then
      if game.tacticalCmdModes and game.tacticalCmdModes() and aim.isOrderMode and aim.isOrderMode() then
        aim.cancel()
      else
        aim.at(wx, wy)
        return
      end
    end
    radarState.dragging = true
    game.lookAt(wx, wy)
  end)
  surface:on("click", function()
    if radarState then radarState.dragging = false end
  end)
  surface:on("releaseOutside", function()
    if radarState then radarState.dragging = false end
  end)
  surface:on("rightClick", function()
    local wx, wy = radarToWorld(ui.mouse())
    if not wx then return end
    if aim.what() and game.tacticalCmdModes and game.tacticalCmdModes() then
      if aim.isOrderMode and aim.isOrderMode() then
        aim.at(wx, wy)
      else
        aim.cancel()
      end
      return
    end
    local ids = {}
    local rallyIds = {}
    for _, id in ipairs(game.selection() or {}) do
      local o = game.object(id)
      if o and o.owner == game.localPlayer() then
        if not o.structure then
          ids[#ids + 1] = id
        elseif o.rallies then
          rallyIds[#rallyIds + 1] = id
        end
      end
    end
    if #ids == 0 then
      if #rallyIds > 0 and game.tacticalCmdModes and game.tacticalCmdModes() then
        for _, bid in ipairs(rallyIds) do
          game.rally(bid, wx, wy)
        end
      end
      return
    end
    local target = radarEnterable(ids, wx, wy)
    if target then
      local enter = {}
      for _, id in ipairs(ids) do
        if game.canEnter(id, target) then
          enter[#enter + 1] = id
        end
      end
      game.select(enter)
      game.enter(target)
      return
    end
    game.select(ids)
    game.move(wx, wy)
  end)
end

local function updateRadar()
  local r = radarState
  if not r or not r.root.alive or not game.inGame() then
    return
  end
  local p = game.player()
  local jam = (p and p.radarJam) or 0
  local wantOpen = (p ~= nil and (p.radar == true or jam > 0))
  if wantOpen ~= r.open then
    r.open = wantOpen
    if wantOpen then
      if r.panel then r.panel.visible = true end
      r.root:gotoAndPlay("_open")
    else
      if r.shield then r.shield.visible = true end
      r.root:gotoAndPlay("_close")
    end
    r.skin(r.root)
  end
  if r.open and r.shield and r.shield.visible and r.root.frame >= RADAR_OPENED_FRAME then
    r.shield.visible = false
  elseif not r.open and r.panel and r.panel.visible and (r.root.frame >= RADAR_CLOSED_FRAME or r.root.frame <= 1) then
    r.panel.visible = false
  end
  if r.jammed and jam ~= r.jamSeconds then
    r.jamSeconds = jam
    r.jammed.visible = (jam > 0)
    if jam > 0 then
      local fmt = ui.string("GUI:RadarJammedMessage") or "Radar Jammed: %s"
      local left = string.format("%d:%02d", math.floor(jam / 60), jam % 60)
      setAllDescendantText(r.jammed, (fmt:gsub("%%s", left)))
    end
  end
  if r.dragging then
    if r.open then
      local wx, wy = radarToWorld(ui.mouse())
      if wx then game.lookAt(wx, wy) end
    else
      r.dragging = false
    end
  end
end

-- --- Energy Meter (`main.energyMeter` -> TacticalHUDEnergyMeter, 198px vertical bar) -------------

local energyState = nil

local function attachEnergy(stage, helpSite, skinFn)
  energyState = nil
  if not stage or not stage.alive then
    return
  end
  skinFn(stage)
  local prodBar = stage:child("productionBar")
  local consInd = stage:child("consumptionIndicator")
  if not prodBar then
    return
  end
  local origScaleY = prodBar.scaleY or 1.98012
  local baseY = prodBar.y or 198
  energyState = {
    stage = stage,
    prodBar = prodBar,
    consInd = consInd,
    origScaleY = origScaleY,
    fullHeight = origScaleY * 100,
    baseY = baseY,
    prod = nil,
    cons = nil,
    alert = nil,
  }
  prodBar.scaleY = 0.001
  local hitBtn = atDepth(stage, 1) or stage
  hitBtn:on("enter", function()
    helpbox.enter(hitBtn, function()
      local spec = helpbox.meterSpec()
      if spec then
        spec.anchor = helpbox.siteAnchor(helpSite)
      end
      return spec
    end)
  end)
  hitBtn:on("leave", function()
    helpbox.leave(hitBtn)
  end)
end

local function updateEnergy()
  local e = energyState
  if not e or not e.stage.alive then
    return
  end
  local p = game.player()
  if not p then
    return
  end
  local prod = p.powerProduced or 0
  local cons = p.powerConsumed or 0
  if prod == e.prod and cons == e.cons then
    return
  end
  e.prod, e.cons = prod, cons
  local range = 100
  local m = math.max(prod, cons)
  while m >= range do
    range = range * 2
  end
  e.prodBar.scaleY = math.max(0.001, e.origScaleY * (prod / range))
  if e.consInd and e.consInd.alive then
    e.consInd.y = e.baseY - e.fullHeight * (cons / range)
  end
  local alert = (cons > prod)
  if alert ~= e.alert then
    e.alert = alert
    e.prodBar:gotoAndPlay(alert and "_alert" or "_normal")
  end
end

-- --- Command Mode Bar (`main.commandModeBar` -> TacticalHUDCommandModeBar) -----------------------

local MODE_BUTTON_DEFS = {
  { name = "sellButton",         btn = "CommandModeButtonButton", bg = "CommandModeButtonBackground", img = "SellButtonImage",
    mode = "sell",   element = "sell_button",          enabled = true,  title = "NAME:SellMode",        desc = "DESC:SellMode",        slot = "SellMode",         fallback = "Sell" },
  { name = "powerButton",        btn = "CommandModeButtonButton", bg = "CommandModeButtonBackground", img = "PowerButtonImage",
    mode = nil,      element = "toggle_power_button",  enabled = false, title = "NAME:TogglePowerMode", desc = "DESC:TogglePowerMode", slot = "TogglePowerMode",  fallback = "Toggle Power" },
  { name = "repairButton",       btn = "CommandModeButtonButton", bg = "CommandModeButtonBackground", img = "RepairButtonImage",
    mode = "repair", element = "toggle_repair_button", enabled = true,  title = "NAME:RepairMode",      desc = "DESC:RepairMode",      slot = "ToggleRepairMode", fallback = "Repair" },
  { name = "intelDBButton",      btn = "ObjectivesButtonButton",  bg = "IDButtonBackground",          img = "IDButtonImage",
    action = "intel", element = "intel_db_button",     enabled = false, title = "NAME:IntelDBButton",   desc = "DESC:IntelDBButton",   slot = nil,                fallback = "Intelligence Database" },
  { name = "objectivesButton",   btn = "ObjectivesButtonButton",  bg = "ObjectivesButtonBackground",  img = "ObjectivesButtonImage",
    action = "objectives", element = "objectives_button", enabled = true, title = "NAME:ObjectivesButton", desc = "DESC:ObjectivesButton", slot = nil,            fallback = "Mission Objectives" },
  { name = "playerStatusButton", btn = "ObjectivesButtonButton",  bg = "ObjectivesButtonBackground",  img = "PlayerStatusButtonImage",
    action = "status", element = "player_status_button", enabled = true, title = "TacticalPlayerStatusDialog:Title", desc = "DESC:PlayerStatusButton", slot = nil, fallback = "Player Status" },
}

local modeState = nil

local function syncModeButton(b)
  if not b or not b.clip or not b.clip.alive then
    return
  end
  local selected = (b.def.mode ~= nil and modeState and modeState.mode == b.def.mode)
  local bgSuffix = selected and (b.def.bg == "IDButtonBackground" and "Highlited" or "Highlighted") or "Normal"
  local imgSuffix = selected and "Highlighted" or "Normal"
  local wantBg = b.def.bg .. bgSuffix
  local wantImg = b.def.img .. imgSuffix

  if not b.hitClip and b.btnStage and b.btnStage.alive then
    b.hitClip = b.btnStage:attach(b.def.btn, "clip")
  end
  if b.attachedBg ~= wantBg and b.bgStage and b.bgStage.alive then
    if b.bgClip and b.bgClip.alive then b.bgClip:remove() end
    b.bgClip = b.bgStage:attach(wantBg, "clip") or b.bgStage:attach(b.def.bg .. "Normal", "clip")
    b.attachedBg = wantBg
    if b.bgClip then modeState.skin(b.bgClip) end
    b.shownLabel = nil
  end
  if b.attachedImg ~= wantImg and b.imgStage and b.imgStage.alive then
    if b.imgClip and b.imgClip.alive then b.imgClip:remove() end
    b.imgClip = b.imgStage:attach(wantImg, "clip") or b.imgStage:attach(b.def.img .. "Normal", "clip")
    b.attachedImg = wantImg
    if b.imgClip then modeState.skin(b.imgClip) end
    b.shownLabel = nil
  end

  local label = "_disabled"
  if b.enabled then
    if b.down and b.over then label = "_down"
    elseif b.over then label = "_over"
    else label = "_up" end
  end
  b.clip.enabled = b.enabled
  if b.shownLabel ~= label then
    b.shownLabel = label
    if b.hitClip and b.hitClip.alive then b.hitClip:gotoAndStop(label) end
    if b.bgClip and b.bgClip.alive then
      b.bgClip:gotoAndStop(label)
      modeState.skin(b.bgClip)
    end
    if b.imgClip and b.imgClip.alive then
      b.imgClip:gotoAndStop(label)
      modeState.skin(b.imgClip)
    end
  end
end

local function modeTargetAt(x, y)
  if not modeState or not modeState.mode then
    return nil, false
  end
  local at = game.pick(x, y)
  local o = at and at.object and game.object(at.object) or nil
  if not o or not o.structure then
    return o, false
  end
  if modeState.mode == "repair" and o.owner ~= game.localPlayer() then
    return o, (o.repairable == true)
  end
  if o.owner ~= game.localPlayer() then
    return o, false
  end
  if modeState.mode == "sell" then
    return o, (o.sellable and not o.underConstruction and not o.selling)
  end
  return o, (not o.selling and (o.health or 0) < (o.maxHealth or 0))
end

local function applyFirstValidCursor(candidates)
  for _, name in ipairs(candidates) do
    if name and ui.cursor(name) then
      return true
    end
  end
  return false
end

local function updateModeCursor(x, y)
  if not modeState or not modeState.mode then
    return
  end
  if (ui.hover and ui.hover()) or (game.mouseOverHud and game.mouseOverHud()) then
    ui.cursor(nil)
    return
  end
  local _, can = modeTargetAt(x, y)
  if game.tacticalCursor then
    local c = game.tacticalCursor(modeState.mode, modeState.baseFaction, can)
    if c and ui.cursor(c) then
      return
    end
  end
  if modeState.mode == "sell" then
    local f = modeState.baseFaction or "GDI"
    if can then
      applyFirstValidCursor({ "Sell" .. f, "Sell", "SellStructure", "SellAllies" })
    else
      applyFirstValidCursor({ "CantSell" .. f, "CantSell", "InvalidSell", "CantSellAllies" })
    end
  else
    if can then
      applyFirstValidCursor({ "DoRepair", "Repair", "RepairStructure" })
    else
      applyFirstValidCursor({ "CantRepair", "InvalidRepair" })
    end
  end
end

local setCommandMode

local function modeRmbScrollAllowed()
  return game ~= nil and game.uiInputCamLetterbox ~= nil and game.uiInputCamLetterbox() == true
end

local function modeRmbDragExceeded(rd, x, y)
  if not rd then
    return false
  end
  local tol = (game and game.dragTolerance and game.dragTolerance()) or 25
  local dx, dy = x - rd.x, y - rd.y
  return dx * dx + dy * dy > tol * tol
end

local function modeCaptureInput(event, x, y)
  if not modeState or not modeState.mode then
    return false
  end
  if event == "move" then
    if modeState.rightDown and modeRmbDragExceeded(modeState.rightDown, x, y) then
      modeState.rightDown.dragged = true
    end
    updateModeCursor(x, y)
    return false
  elseif event == "press" then
    return true
  elseif event == "rightPress" then
    if modeRmbScrollAllowed() then
      modeState.rightDown = { x = x, y = y, dragged = false }
      return false
    end
    return true
  elseif event == "rightRelease" then
    if modeRmbScrollAllowed() then
      local rd = modeState.rightDown
      modeState.rightDown = nil
      if not rd or rd.dragged or modeRmbDragExceeded(rd, x, y) then
        return false
      end
    end
    setCommandMode(nil)
    return true
  elseif event == "release" then
    local o, can = modeTargetAt(x, y)
    if o and can then
      if modeState.mode == "sell" then
        game.sell(o.id)
      else
        game.repair(o.id)
      end
    else
      ui.sound("GuiDisabledCommandButtonClick")
    end
    updateModeCursor(x, y)
    return true
  end
  return false
end

local function modeCaptureLost()
  if modeState then
    modeState.mode = nil
    ui.cursor(nil)
    for _, b in ipairs(modeState.buttons) do
      syncModeButton(b)
    end
  end
end

setCommandMode = function(newMode)
  if not modeState then
    return
  end
  if newMode == modeState.mode then
    newMode = nil
  end
  modeState.mode = newMode
  if newMode then
    ui.capture(modeCaptureInput, modeCaptureLost)
    local mx, my = ui.mouse()
    updateModeCursor(mx, my)
  else
    ui.capture(nil)
    ui.cursor(nil)
  end
  for _, b in ipairs(modeState.buttons) do
    syncModeButton(b)
  end
end

local function attachCommandModeBar(stage, skinFn, baseFaction)
  modeState = nil
  if not stage or not stage.alive then
    return
  end
  skinFn(stage)
  for _, hideName in ipairs({ "messengerButton", "objectivesButtonFlashyThingy", "intelDBButtonFlashyThingy" }) do
    local c = stage:child(hideName)
    if c then
      c:gotoAndStop(1)
      c.visible = false
      c.enabled = false
    end
  end

  local helpSite = stage:child("helpSite")
  modeState = {
    stage = stage,
    skin = skinFn,
    baseFaction = baseFaction,
    mode = nil,
    buttons = {},
    byName = {},
    objFlasher = stage:child("objectivesButtonFlashyThingy"),
    intelFlasher = stage:child("intelDBButtonFlashyThingy"),
    objFlashing = false,
    intelFlashing = false,
  }

  for _, def in ipairs(MODE_BUTTON_DEFS) do
    local clip = stage:child(def.name)
    if clip and clip.alive then
      local b = {
        def = def,
        clip = clip,
        btnStage = clip:child("buttonStage"),
        bgStage = clip:child("backgroundStage"),
        imgStage = clip:child("imageStage"),
        enabled = def.enabled == true,
        over = false,
        down = false,
      }
      clip.hoverDisabled = true
      clip.clickDisabled = true
      clip:on("enter", function()
        b.over = true
        syncModeButton(b)
        helpbox.enter(clip, function()
          local spec = helpbox.panelSpec(def.title, def.desc, def.slot, def.fallback)
          spec.anchor = helpbox.siteAnchor(helpSite)
          return spec
        end)
      end)
      clip:on("leave", function()
        b.over = false
        b.down = false
        syncModeButton(b)
        helpbox.leave(clip)
      end)
      clip:on("press", function()
        if b.enabled then
          b.down = true
          syncModeButton(b)
        end
      end)
      clip:on("releaseOutside", function()
        b.down = false
        b.over = false
        syncModeButton(b)
      end)
      clip:on("click", function()
        b.down = false
        syncModeButton(b)
        if not b.enabled then
          ui.sound("GuiDisabledCommandButtonClick")
          return
        end
        if def.mode then
          setCommandMode(def.mode)
        elseif def.action == "status" then
          pausemenu.toggleStatus()
        elseif def.action == "objectives" then
          objectives.toggleDialog()
        elseif def.action == "intel" then
          objectives.toggleIntel()
        end
      end)
      syncModeButton(b)
      modeState.buttons[#modeState.buttons + 1] = b
      modeState.byName[def.name] = b
    end
  end
end

local function updateCommandModeBar()
  if not modeState or not modeState.stage or not modeState.stage.alive then
    return
  end
  local inMission = objectives.isMissionMode()
  for _, b in ipairs(modeState.buttons) do
    local def = b.def
    local vis = true
    local en = def.enabled == true
    if def.name == "objectivesButton" then
      vis = inMission
      en = inMission
    elseif def.name == "playerStatusButton" then
      vis = not inMission
      en = not inMission
    elseif def.name == "intelDBButton" then
      en = inMission
    end
    if en and def.element and objectives.isElementDisabled(def.element) then
      en = false
    end
    if b.clip and b.clip.alive then
      if b.clip.visible ~= vis then
        b.clip.visible = vis
      end
      if b.enabled ~= en then
        b.enabled = en
        if not en and def.mode and modeState.mode == def.mode then
          setCommandMode(nil)
        end
        syncModeButton(b)
      end
    end
  end

  local wantObjFlash = inMission and objectives.hasUnreadObjectives()
  if modeState.objFlasher and modeState.objFlasher.alive and wantObjFlash ~= modeState.objFlashing then
    modeState.objFlashing = wantObjFlash
    modeState.objFlasher.enabled = false
    modeState.objFlasher.visible = wantObjFlash
    modeState.objFlasher:gotoAndPlay(wantObjFlash and "_play" or "_stop")
  end

  local wantIntelFlash = inMission and objectives.hasUnreadIntel()
  if modeState.intelFlasher and modeState.intelFlasher.alive and wantIntelFlash ~= modeState.intelFlashing then
    modeState.intelFlashing = wantIntelFlash
    modeState.intelFlasher.enabled = false
    modeState.intelFlasher.visible = wantIntelFlash
    modeState.intelFlasher:gotoAndPlay(wantIntelFlash and "_play" or "_stop")
  end
end

-- --- Player Powers Bar (`main.playerPowersBar` -> staggered honeycomb 58x58 buttons) -------------

local POWER_SLOT_SIZE = 58
local POWER_COL_OFFSET = 58 * 0.75 -- 43.5 (from TacticalHUDPlayerPowersBar.tac)
local POWER_FIRST_COL_ROWS = 8
local POWER_REFRESH_MS = 250

local powerState = nil

local function computePowerSlotXY(index0)
  local rowsInCol = POWER_FIRST_COL_ROWS
  local col = 0
  local rem = index0
  while rem >= rowsInCol do
    col = col + 1
    rem = rem - rowsInCol
    if rowsInCol > 1 then
      rowsInCol = rowsInCol - 1
    end
  end
  local vertOffset = POWER_SLOT_SIZE * (POWER_FIRST_COL_ROWS - rowsInCol) * 0.5
  return col * POWER_COL_OFFSET, vertOffset + rem * POWER_SLOT_SIZE
end

local function currentPlayerPowers()
  local out = {}
  local list = game.playerPowers and game.playerPowers()
  if not list then
    local p = game.player()
    local book = p and p.spellBook
    local o = book and book > 0 and game.object(book)
    list = {}
    for _, pw in ipairs((o and o.powers) or {}) do
      list[#list + 1] = { name = pw.name, ready = pw.ready, readyIn = pw.readyIn, paused = pw.paused, usable = pw.usable, source = book }
    end
  end
  local byName = {}
  for _, pw in ipairs(list) do
    byName[pw.name] = pw
  end
  for _, pw in ipairs(list) do
    local shown = (pw.visible ~= nil) and pw.visible or pw.usable
    if shown then
      local b = powerState.buttonDefs[pw.name]
      if b == nil then
        b = game.powerButton(pw.name) or false
        powerState.buttonDefs[pw.name] = b
      end
      if b then
        local ready = pw.ready or 0
        local usable = (pw.usable ~= false)
        for _, step in ipairs(b.steps or {}) do
          local other = byName[step]
          if other then
            ready = math.min(ready, other.ready or 0)
            usable = usable and (other.usable ~= false)
          end
        end
        out[#out + 1] = {
          name = pw.name,
          ready = ready,
          usable = usable,
          button = b,
          source = pw.source,
        }
      end
    end
  end
  return out
end

local function powerAimedAt(powerName, targetType, source, x, y, at)
  if targetType == 2 or targetType == 3 then
    if at and at.object and (not game.powerTakes or game.powerTakes(powerName, at.object, source)) then
      return { object = at.object }
    end
    if targetType == 2 then
      return nil
    end
  end
  return { x = x, y = y }
end

local function sendPlayerPower(source, powerName, t)
  if t.object then
    return game.power(source, powerName, t.object)
  end
  return game.power(source, powerName, t.x, t.y)
end

local function usePlayerPower(pw)
  if not powerState or not pw or not pw.usable or (pw.ready or 0) < 1 or objectives.isPowerDisabled(pw.name) then
    ui.sound("GuiDisabledCommandButtonClick")
    return false
  end
  if (pw.button.targets or 0) == 0 then
    if aim.what() == pw.name then aim.cancel() end
    return game.power(pw.source, pw.name)
  end
  if aim.what() == pw.name then
    aim.cancel()
    return true
  end
  local aimInfo = pw.source and { source = pw.source } or nil
  local steps = pw.button.steps
  if steps and #steps > 1 then
    local step = 1
    local function pickStep(x, y, at)
      local t = powerAimedAt(steps[step], pw.button.stepTypes and pw.button.stepTypes[step], pw.source, x, y, at)
      if t then
        sendPlayerPower(pw.source, steps[step], t)
        step = step + 1
      end
      if step <= #steps then
        aim.start(pw.name, pickStep, nil, step, aimInfo)
      end
    end
    aim.start(pw.name, pickStep, nil, 1, aimInfo)
    return true
  end
  local function pickOne(x, y, at)
    local t = powerAimedAt(pw.name, pw.button.targetType, pw.source, x, y, at)
    if not t then
      aim.start(pw.name, pickOne, nil, nil, aimInfo)
      return
    end
    sendPlayerPower(pw.source, pw.name, t)
  end
  aim.start(pw.name, pickOne, nil, nil, aimInfo)
  return true
end

local function attachPowers(stage, skinFn)
  powerState = nil
  if not stage or not stage.alive then
    return
  end
  powerState = {
    stage = stage,
    skin = skinFn,
    slots = {},
    list = {},
    buttonDefs = {},
    since = POWER_REFRESH_MS,
  }
end

local function syncPowerSlots(n)
  local ps = powerState
  while #ps.slots > n do
    local removed = table.remove(ps.slots)
    if removed.stage and removed.stage.alive then
      helpbox.leave(removed.bttn or removed.stage)
      removed.stage:remove()
    end
  end
  while #ps.slots < n do
    local i = #ps.slots
    local stg = ps.stage:attach("LoadMovieStage", "power" .. i)
    if not stg or not stg:loadMovie("tacticalplayerpowercommandbutton") then
      break
    end
    stg:gotoAndStop(10)
    stg.x, stg.y = computePowerSlotXY(i)
    ps.skin(stg)
    local bttn = stg:child("bttn")
    if bttn then
      bttn.hoverDisabled = true
      bttn.clickDisabled = true
      local qty = bttn:child("quantityText")
      if qty then qty.visible = false end
    end
    local slot = {
      index = i + 1,
      stage = stg,
      bttn = bttn,
      power = nil,
      state = nil,
    }
    local hit = bttn or stg
    hit:on("click", function()
      usePlayerPower(slot.power)
    end)
    hit:on("enter", function()
      if bttn and bttn.enabled then
        for _, nm in ipairs({ "RollOver", "RollOverTop" }) do
          local r = bttn:child(nm)
          if r then r:gotoAndPlay("_show") end
        end
      end
      helpbox.enter(hit, function()
        if not slot.power then return nil end
        local hk = slot.index <= 10 and ("PlayerPowerButtonSlot" .. tostring(slot.index)) or nil
        local spec = helpbox.commandSpec(slot.power.button, hk)
        if spec then
          spec.anchor = helpbox.besideAnchor(hit, "top")
        end
        return spec
      end)
    end)
    hit:on("leave", function()
      if bttn then
        for _, nm in ipairs({ "RollOver", "RollOverTop" }) do
          local r = bttn:child(nm)
          if r then r:gotoAndPlay("_hide") end
        end
      end
      helpbox.leave(hit)
    end)
    ps.slots[#ps.slots + 1] = slot
  end
end

local function updatePowers(ms)
  local ps = powerState
  if not ps or not ps.stage.alive or not game.inGame() then
    return
  end
  ps.since = ps.since + (ms or 0)
  if ps.since >= POWER_REFRESH_MS then
    ps.since = 0
    ps.list = currentPlayerPowers()
    syncPowerSlots(#ps.list)
  end
  for i, slot in ipairs(ps.slots) do
    local pw = ps.list[i]
    local bttn = slot.bttn
    if pw and bttn and bttn.alive then
      slot.power = pw
      local ready = pw.ready or 0
      local enabled = pw.usable and ready >= 1 and not objectives.isPowerDisabled(pw.name)
      local want = enabled and "_up" or "_disabled"
      if slot.state ~= want then
        slot.state = want
        bttn:gotoAndStop(want)
        bttn.enabled = enabled
        ps.skin(bttn)
      end
      local qty = bttn:child("quantityText")
      if qty then qty.visible = false end
      local pic = bttn:child(enabled and "image" or "disabledImage")
      if pic and pw.button.image and pic.image ~= pw.button.image then
        pic.image = pw.button.image
      end
      local charging = (ready < 1)
      for _, nm in ipairs({ "timerOverlay0", "timerOverlay1" }) do
        local t = bttn:child(nm)
        if t then
          t.visible = charging
          if charging then
            local f = math.max(1, math.min(101, math.floor(ready * 100 + 0.5) + 1))
            if t.frame ~= f then t:gotoAndStop(f) end
          end
        end
      end
    end
  end
end

local function powerButtonByNormalized(normPower)
  local ps = powerState
  if not ps or not normPower or normPower == "" then
    return nil
  end
  local want = string.lower(tostring(normPower))
  for _, slot in ipairs(ps.slots or {}) do
    if slot.power and slot.power.name and (slot.bttn or slot.stage) then
      local low = string.lower(tostring(slot.power.name))
      if low:sub(1, 4) == "cc3_" or low:sub(1, 4) == "ra3_" then
        low = low:sub(5)
      elseif low:sub(1, 3) == "kw_" then
        low = low:sub(4)
      end
      if low == want then
        return slot.bttn or slot.stage
      end
    end
  end
  return nil
end

-- --- Special Power Timers (`main.specialPowerTimerDisplay` -> TacticalHUDSpecialPowerTimers) -----

local TIMER_STACK_WIDTH = 42
local TIMER_REFRESH_MS = 250

local timerState = nil

local function attachTimers(stage)
  timerState = nil
  if not stage or not stage.alive then
    return
  end
  timerState = {
    root = stage,
    stacks = {},
    colors = {},
    nextId = 0,
    since = TIMER_REFRESH_MS,
  }
end

local function timerPlayerColor(owner)
  local c = timerState.colors[owner]
  if c == nil then
    local p = game.player(owner)
    c = (p and p.color and (p.color % 0x1000000)) or 0xFFFFFF
    timerState.colors[owner] = c
  end
  return c
end

local function formatTimerText(d)
  if (d.ready or 0) >= 1 then
    return ui.string("APT:READY") or "0:00"
  end
  local secs = math.max(0, math.ceil(d.seconds or 0))
  return string.format("%d:%02d", math.floor(secs / 60), secs % 60)
end

local function rebuildTimerStack(stack)
  if stack.bottom and stack.bottom.alive then
    stack.bottom:remove()
  end
  stack.timers, stack.bottom = {}, nil
  timerState.nextId = timerState.nextId + 1
  local below = nil
  for i, data in ipairs(stack.data) do
    local holder = (below and below.clip:child("childStage")) or timerState.root
    local clip = holder and holder:attach(
      "tacticalhudspecialpowertimers:Timer",
      i == 1 and ("Stack" .. tostring(timerState.nextId)) or "child",
      i == 1 and timerState.nextId or 3
    )
    if not clip then break end
    local tt = clip:child("timerText")
    if tt and (tt.frames or 1) >= 2 then
      tt:gotoAndStop(2)
    end
    local frame = clip:child("innerFrame")
    if frame then
      frame.color = stack.color
    end
    local btn = atDepth(clip, 7) or clip
    local entry = { clip = clip, data = data, text = nil }
    btn:on("click", function()
      local o = entry.data and game.object(entry.data.object)
      if o then game.lookAt(o.x, o.y) end
    end)
    if i == 1 then
      stack.bottom = clip
    end
    stack.timers[#stack.timers + 1] = entry
    below = entry
  end
end

local function updateTimers(ms)
  local ts = timerState
  if not ts or not ts.root.alive or not game.inGame() then
    return
  end
  ts.since = ts.since + (ms or 0)
  if ts.since < TIMER_REFRESH_MS then
    return
  end
  ts.since = 0

  local byOwner, ownerOrder = {}, {}
  for _, d in ipairs(game.timers() or {}) do
    if not byOwner[d.owner] then
      byOwner[d.owner] = {}
      ownerOrder[#ownerOrder + 1] = d.owner
    end
    table.insert(byOwner[d.owner], d)
  end

  local kept = {}
  for _, stack in ipairs(ts.stacks) do
    local now = byOwner[stack.owner]
    if now then
      local same = (#now == #stack.data)
      if same then
        for i = 1, #now do
          if now[i].object ~= stack.data[i].object or now[i].power ~= stack.data[i].power then
            same = false
            break
          end
        end
      end
      stack.data = now
      stack.dirty = not same
      kept[#kept + 1] = stack
      byOwner[stack.owner] = nil
    elseif stack.bottom and stack.bottom.alive then
      stack.bottom:remove()
    end
  end
  for _, owner in ipairs(ownerOrder) do
    local list = byOwner[owner]
    if list then
      kept[#kept + 1] = {
        owner = owner,
        color = timerPlayerColor(owner),
        data = list,
        timers = {},
        dirty = true,
      }
    end
  end
  ts.stacks = kept
  for idx, stack in ipairs(ts.stacks) do
    if stack.dirty then
      rebuildTimerStack(stack)
      stack.dirty = false
    else
      for k, t in ipairs(stack.timers) do
        t.data = stack.data[k]
      end
    end
    if stack.bottom and stack.bottom.alive then
      stack.bottom.x = (idx - 1) * TIMER_STACK_WIDTH
      stack.bottom.y = 42
    end
    for _, t in ipairs(stack.timers) do
      if t.clip.alive and t.data then
        local txt = formatTimerText(t.data)
        if t.text ~= txt then
          t.text = txt
          local tf = t.clip:find("timerText.timeField")
          if tf and tf.kind == "text" then tf.text = txt end
        end
        local img = t.clip:child("image")
        if img and t.data.image and img.image ~= t.data.image then
          img.image = t.data.image
        end
      end
    end
  end
end

-- --- Victory / Defeat end-of-game prompt ---------------------------------------------------------

local endgameState = nil

local function updateEndgame(ms)
  local res = game.inGame() and game.result() or nil
  if not res then
    endgameState = nil
    return
  end
  if not endgameState then
    endgameState = { result = res, elapsed = 0, prompted = false, closed = false }
  end
  endgameState.elapsed = endgameState.elapsed + (ms or 0)
  if not endgameState.prompted and not pausemenu.isOpen() and not dialogs.isOpen() and not objectives.isModalOpen() then
    local cm = game.campaignMission and game.campaignMission() or nil
    if res == "victory" and cm and cm.active then
      if endgameState.elapsed >= 1500 and not (game.endScreenWaits and game.endScreenWaits()) then
        endgameState.prompted = true
        endgameState.closed = true
        game.exitGame()
      end
      return
    end
    if endgameState.elapsed >= 2000 then
      endgameState.prompted = true
      local titleKey = (res == "victory") and "APT:Victorious" or ((res == "defeat") and "APT:Defeat" or "APT:EndGameOver")
      local fallbackTitle = (res == "victory") and "VICTORIOUS" or ((res == "defeat") and "DEFEATED" or "GAME OVER")
      dialogs.confirm({
        title = widgets.str(titleKey, fallbackTitle),
        message = widgets.str("GUI:ReturnToMenu", fallbackTitle),
        yesLabel = "$Continue",
        noLabel = "$Cancel",
        onYes = function()
          if endgameState then endgameState.closed = true end
          game.exitGame()
        end,
      })
    end
  end
end

function hud.endgameState()
  return endgameState
end

-- --- Top-level TacticalHUD lifecycle -------------------------------------------------------------

function hud.faction()
  return resolveFactionInfo().base
end

function hud.onShow(screen)
  hud.screen = screen
  hud.parts = {}
  hud.money = nil
  hud.lastVW, hud.lastVH = nil, nil
  endgameState = nil

  local fInfo = resolveFactionInfo()
  hud.factionInfo = fInfo
  ui.skin(fInfo.base)

  -- Settle TacticalHUD at full-opacity `_fadeIn` stop frame (frame 14, 1-indexed)
  screen:gotoAndStop(HUD_SETTLED_FRAME)
  local main = screen:child("main")
  if main then
    main.visible = true
    main.alpha = 1
  end

  -- Hide all unused rendering surfaces & input shields so world clicks are unobstructed
  for _, path in ipairs(HIDDEN) do
    local o = screen:find(path)
    if o then
      o.visible = false
      o.enabled = false
    end
  end

  applyDisplayResolution(screen, true)

  local skinFn = function(obj)
    toFaction(obj, fInfo, 0)
  end
  hud.skinFn = skinFn

  local frame = screen:find("main.sidebarFrame")
  if frame then
    skinFn(frame)
  end

  for _, part in ipairs(PARTS) do
    local stage = screen:find(part[1])
    if stage then
      local ok, why = stage:loadMovie(part[2])
      if ok then
        hud.parts[part[2]] = stage
        skinFn(stage)
      else
        print("cnc3.tactical: cannot load " .. part[2] .. ": " .. tostring(why))
      end
    else
      print("cnc3.tactical: no stage " .. part[1])
    end
  end

  helpbox.attach(hud.parts["helpbox"], skinFn)
  attachRadar(hud.parts["tacticalhudradar"], skinFn)
  attachEnergy(hud.parts["tacticalhudenergymeter"], screen:find("main.energyMeterHelpSite"), skinFn)
  attachCommandModeBar(hud.parts["tacticalhudcommandmodebar"], skinFn, fInfo.base)
  commandbar.attach(hud.parts["tacticalhudmaincommandbar"], skinFn)
  selection.attach(
    hud.parts["tacticalhudselectiondetails"],
    hud.parts["tacticalhudcommoncommandbar"],
    skinFn,
    fInfo.base
  )
  attachPowers(hud.parts["tacticalhudplayerpowersbar"], skinFn)
  attachTimers(hud.parts["tacticalhudspecialpowertimers"])
  objectives.attach(
    screen,
    hud.parts["tacticalhudradar"],
    radarState and radarState.panel,
    radarState and radarState.surface,
    skinFn,
    fInfo.base,
    {
      hideHelp = function() helpbox.hide() end,
      tab = function(k) return commandbar.tab(k) end,
      selectedTab = function() return commandbar.selected() end,
      selectQueue = function(q) return commandbar.selectQueue(q) end,
      isPlacing = function() return commandbar.placing() ~= nil end,
      buildButton = function(norm) return commandbar.buttonByNormalized(norm) end,
      powerButton = function(norm) return powerButtonByNormalized(norm) end,
      abilityButton = function(ref) return selection.abilityButtonFor(ref) end,
      commonButton = function(nm) return selection.commandButton(nm) end,
      modeButton = function(nm) return hud.modeButton(nm) end,
    }
  )
  updateCommandModeBar()

  local p = game.player()
  if p then
    hud.money = p.money
    showMoney(screen, p.money)
  end
end

function hud.onUpdate(screen, ms)
  applyDisplayResolution(screen, false)
  local p = game.player()
  if p and p.money ~= hud.money then
    hud.money = p.money
    showMoney(screen, p.money)
  end
  commandbar.update(ms)
  updateEnergy()
  updatePowers(ms)
  selection.update(ms)
  updateRadar()
  updateTimers(ms)
  updateCommandModeBar()
  objectives.update(ms)
  if modeState and modeState.mode then
    updateModeCursor(ui.mouse())
  end
  if pausemenu.isOpen() or pausemenu.isStatusOpen() or objectives.isModalOpen() then
    helpbox.hide()
  else
    helpbox.update(ms)
  end
  updateEndgame(ms)
end

function hud.toggle()
  local screen = hud.screen
  if screen and screen.alive then
    screen.visible = not screen.visible
  end
end

function hud.onKey(screen, key, down, repeated, shift, caps, ctrl, alt, slot)
  if pausemenu.isOpen() or pausemenu.isStatusOpen() or dialogs.isOpen() or objectives.isModalOpen() then
    return false
  end

  if objectives.onKey(key, down, repeated, slot) then
    return true
  end

  -- ESC cancels active building placement, targeted aim, or sell/repair mode first; otherwise opens Pause Menu
  if key == "ESC" or key == "ESCAPE" or slot == "OpenPauseScreen" then
    if commandbar.key("ESC", down) or aim.key("ESC", down) then
      return true
    end
    if modeState and modeState.mode then
      if down then
        setCommandMode(nil)
      end
      return true
    end
    if down and not repeated then
      pausemenu.open()
    end
    return true
  end

  if not game.replay() then
    if selection.key(key, down, repeated, ctrl, alt, slot) then
      return true
    end
    if commandbar.hotKey(slot, down, repeated) then
      return true
    end
    if down and not repeated then
      if slot == "SellMode" then
        if not objectives.isElementDisabled("sell_button") then
          setCommandMode("sell")
        end
        return true
      elseif slot == "ToggleRepairMode" then
        if not objectives.isElementDisabled("toggle_repair_button") then
          setCommandMode("repair")
        end
        return true
      elseif slot == "ToggleObjectivesDialog" or slot == "OpenObjectives" then
        if objectives.isMissionMode() then
          objectives.toggleDialog()
        end
        return true
      elseif slot == "ToggleIntelDB" or slot == "OpenIntelDB" then
        if objectives.isMissionMode() and not objectives.isElementDisabled("intel_db_button") then
          objectives.toggleIntel()
        end
        return true
      end
      local pSlot = slot and tonumber(slot:match("^PlayerPowerButtonSlot(%d+)$"))
      if pSlot and powerState and powerState.slots[pSlot] and powerState.slots[pSlot].power then
        usePlayerPower(powerState.slots[pSlot].power)
        return true
      end
    end
  end

  if slot == "ToggleHUD" then
    if down and not repeated then
      hud.toggle()
    end
    return true
  end

  return false
end

function hud.onHide()
  aim.cancel()
  if modeState and modeState.mode then
    setCommandMode(nil)
  end
  pausemenu.close()
  pausemenu.closeStatus()
  objectives.detach()
  commandbar.detach()
  selection.detach()
  helpbox.detach()
  radarState = nil
  energyState = nil
  modeState = nil
  powerState = nil
  timerState = nil
  endgameState = nil
  ui.skin(nil)
  hud.screen = nil
  hud.parts = nil
end

-- --- Introspection helpers for automated UI tests ------------------------------------------------

function hud.commandBar()
  return commandbar
end

function hud.selectionPanel()
  return selection
end

function hud.pauseMenu()
  return pausemenu
end

function hud.objectives()
  return objectives
end

function hud.mode()
  return modeState and modeState.mode or nil
end

function hud.setMode(m)
  setCommandMode(m)
end

function hud.modeButton(name)
  local b = modeState and modeState.byName and modeState.byName[name]
  return b and b.clip or nil
end

function hud.radarSurface()
  return radarState and radarState.surface or nil
end

function hud.radarOpen()
  return radarState ~= nil and radarState.open and radarState.shield ~= nil and not radarState.shield.visible
end

return hud
