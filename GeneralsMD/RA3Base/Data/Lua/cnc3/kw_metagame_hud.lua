-- cnc3/kw_metagame_hud.lua -- Isolated Kane's Wrath 1.02 In-Game Strategic World HUD (`metagamehud`).
--
-- Mounted ONLY when `game.kwMeta.isStrategic()` is true (zero effect on standard RTS tactical HUD).
-- Implements:
--   1. Top Global Conquest Statistics & 4-Victory Progress Bar (Turn, Phase, Tiberium, Income, Reserved,
--      GDI Territory %, Nod 100%-Unrest Cities %, Scrin Threshold Towers, Save/Load/Events/Exit)
--   2. Right Strategic World Mini-Map / Radar (live bases, StrikeForces, cities, Tiberium nodes, towers,
--      active battles, click-to-pan camera)
--   3. Right Selection Inspector & Strategic Operations Command Bar (Bases, StrikeForces, Cities, Tiberium)
--   4. Build Strike Force Modal Picker + Factional Strategic Powers Modal + `ui.capture` 3D Globe Target-Picker
--   5. Pending Operations Queue with one-click Cancel & 100% Tiberium Refund
--   6. Bottom 5-Phase Turn Pipeline + `END TURN` + Quick Base / StrikeForce / Battle Cyclers
--   7. Battle Resolution Choice Modal (Play Real-Time Tactical Arena Battle vs Auto-Resolve + Live Retreat)
--   8. In-Game Strategic Save/Load Modal & Victory/Defeat Summary Modal

local ui = require("ui")
local widgets = require("cnc3.widgets")

local hud = {}

local s = nil

local PHASE_LABELS = {
  [0] = "1. OPERATIONS",
  [1] = "2. POWERS",
  [2] = "3. MOVEMENT",
  [3] = "4. BATTLE",
  [4] = "5. UPKEEP",
  [5] = "5. UPKEEP",
}

local WEIGHT_SHORT = { [0] = "UL", [1] = "L", [2] = "M", [3] = "H", [4] = "UH" }
local ZONE_NAMES = { [0] = "Green Zone", [1] = "Yellow Zone", [2] = "Red Zone" }
local WORLD_W, WORLD_H = 4000.0, 2600.0 -- metagameworld coordinate span

local HIDDEN_SURFACES = {
  "floatingTextSurface",
  "selectionFeedbackSurface",
  "letterBoxLayer",
  "inputShield",
  "cutSceneStage",
  "dialogStage",
  "subtitlePanelSurface",
  "main.militaryCaptionSurface",
  "main.messageSurface",
  "main.art_fullscreen",
  "main.art_lowerleft",
  "main.art_upperright",
  "main.art_lowerright",
  "main.art_upperleft",
  "main.playerPowersBar",
  "main.specialPowerTimerDisplay",
  "main.gadgetMetaGamePhaseBar",
  "main.gadgetSelectionDetails",
  "main.timerSurface",
  "main.gadgetMetaGameStatisticsBar",
  "main.gadgetRadar",
  "main.helpBox",
  "main.objectiveIndicatorStage",
  "main.popUpMetaStage",
  "main.gadgetInputShieldStage",
  "main.gadgetFlashStage",
  "main.gadgetMainCommandBar",
}

local function makeHudBtn(parent, x, y, w, h, text, onClick, opts)
  opts = opts or {}
  local th = widgets.theme()
  local d = opts.depth or widgets.allocDepth(parent, 18200)
  local root = widgets.container(parent, opts.name, x, y, d)
  if not root then return nil end
  local bg = widgets.rect(root, 0, 0, w, h, opts.accent and th.bgSelected or th.bgAlt, 0.94, 1)
  local fsz = opts.fontSize or 11
  local lbl = widgets.label(root, text, 6, math.max(1, math.floor((h - fsz - 3) * 0.5)), {
    size = fsz,
    color = opts.accent and th.gold or th.textBright,
    width = w - 10,
    maxChars = opts.maxChars,
    depth = 2,
  })
  local hit = widgets.rect(root, 0, 0, w, h, 0x000000, 0.001, 5)
  local handle = { clip = root, enabled = opts.enabled ~= false, active = opts.active == true, over = false }
  local function render()
    if not root.alive then return end
    root:clearLines()
    local bcol = not handle.enabled and th.borderDim or (handle.active and th.gold or (handle.over and th.borderFocus or th.border))
    widgets.drawBorder(root, 0, 0, w, h, bcol, (handle.active or handle.over) and 1.5 or 1)
    if bg and bg.alive then
      local c = not handle.enabled and th.bg or (handle.active and th.bgSelected or (handle.over and th.bgHover or (opts.accent and th.bgSelected or th.bgAlt)))
      bg.image = string.format("color:%06x", c)
      bg.alpha = handle.enabled and 0.95 or 0.45
    end
    if lbl then
      lbl.setColor(not handle.enabled and th.textDim or (handle.active and th.gold or (opts.accent and th.gold or th.textBright)))
    end
  end
  if hit then
    hit:on("enter", function() if handle.enabled then handle.over = true render() end end)
    hit:on("leave", function() handle.over = false render() end)
    hit:on("click", function()
      if handle.enabled and onClick then
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        onClick()
      end
    end)
  end
  function handle.setText(t) if lbl then lbl.setText(t) end end
  function handle.setEnabled(on) handle.enabled = on and true or false render() end
  function handle.setActive(on) handle.active = on and true or false render() end
  render()
  return handle
end

local function cancelAimMode()
  if not s then return end
  if s.aimOp then
    s.aimOp = nil
    ui.capture(nil)
    if game.kwMeta and game.kwMeta.setTargetingOp then
      game.kwMeta.setTargetingOp("", 0)
    end
    if s.aimBanner and s.aimBanner.alive then
      s.aimBanner.visible = false
    end
  end
end

local refreshSidebar
local renderModal

function hud.startAim(opSpec)
  if not s or not opSpec then return false end
  cancelAimMode()
  s.aimOp = opSpec
  if game.kwMeta and game.kwMeta.setTargetingOp then
    game.kwMeta.setTargetingOp(opSpec.powerName or opSpec.name or "", opSpec.sourceId or 0)
  end
  if s.aimBanner and s.aimBanner.alive then
    s.aimBanner.visible = true
    if s.aimLbl then
      s.aimLbl.setText(string.format("TARGETING: %s  --  Left-Click on Globe to Confirm, Right-Click / ESC to Cancel",
        tostring(opSpec.name or "Operation")))
    end
  end

  ui.capture(function(ev, mx, my)
    if ev == "rightPress" then
      cancelAimMode()
      return true
    end
    if ev ~= "press" then
      return false
    end
    local picked = game.pick and game.pick(mx, my) or nil
    if not picked then
      return true
    end
    local req = {
      opId = opSpec.opId,
      sourceId = opSpec.sourceId or 0,
      targetId = picked.object or 0,
      x = picked.x or 0,
      y = picked.y or 0,
      templateId = opSpec.templateId,
      stratSlot = opSpec.stratSlot,
    }
    local uid, why = game.kwMeta.enqueueOp(req)
    if not uid then
      s.statusNote = "Cannot execute: " .. tostring(why or "Invalid target")
    else
      s.statusNote = string.format("Queued %s (#%s)", tostring(opSpec.name or "Operation"), tostring(uid))
    end
    cancelAimMode()
    refreshSidebar(true)
    return true
  end, function()
    if s then s.aimOp = nil end
  end)
  return true
end

local function findLocalPlayerState(world)
  if not world or not world.players then return nil end
  for _, p in ipairs(world.players) do
    if p.slot == world.localSlot then
      return p
    end
  end
  return world.players[1]
end

local function currentSelectedId()
  if s and s.pinnedObjectId and s.pinnedObjectId > 0 then
    local info = game.kwMeta.inspectObject(s.pinnedObjectId)
    if info then
      return s.pinnedObjectId
    end
    s.pinnedObjectId = nil
  end
  local sel = game.selection and game.selection() or {}
  if sel and #sel > 0 then
    return sel[1]
  end
  return nil
end

function hud.selectObject(objId, panCamera)
  if not s or not objId or objId <= 0 then return false end
  s.pinnedObjectId = objId
  if game.select then
    pcall(game.select, { objId })
  end
  if panCamera ~= false then
    local info = game.kwMeta.inspectObject(objId)
    if info and info.x and info.y and game.lookAt then
      game.lookAt(info.x, info.y)
    end
  end
  refreshSidebar(true)
  return true
end

local function cycleOwnedObjects(list)
  if not s or not list or #list == 0 then return false end
  local curId = currentSelectedId()
  local nextIdx = 1
  for i, item in ipairs(list) do
    if item.id == curId then
      nextIdx = (i % #list) + 1
      break
    end
  end
  return hud.selectObject(list[nextIdx].id, true)
end

-- --- Modals: Build StrikeForce, Factional Powers, Battle Resolution, Save/Load, Pause/GameOver -----

renderModal = function()
  if not s or not s.screen or not s.screen.alive then return end
  widgets.resetScreenState("metagamehud")
  if s.saveInput then
    s.saveInput:destroy()
    s.saveInput = nil
  end
  if s.modalClip and s.modalClip.alive then
    s.modalClip:remove()
    s.modalClip = nil
  end
  if not s.modalKind then
    return
  end

  local th = widgets.theme()
  local ov = widgets.container(s.screen, "kw_mg_hud_modal", 0, 0, 19300)
  s.modalClip = ov
  widgets.rect(ov, 0, 0, 1024, 768, 0x000000, 0.68, 1)

  if s.modalKind == "build_sf" then
    if game.kwMeta.setDialogState then game.kwMeta.setDialogState(1, 1) end
    local baseInfo = s.modalData
    local bx, by, bw, bh = 212, 130, 600, 470
    widgets.rect(ov, bx, by, bw, bh, th.popupBg, 0.97, 2)
    widgets.drawBorder(ov, bx, by, bw, bh, th.borderFocus, 1.5)
    widgets.label(ov, "CONSTRUCT STRIKE FORCE -- " .. tostring(baseInfo and baseInfo.name or "Base"),
      bx + 18, by + 14, { size = 15, color = th.gold, depth = 3 })

    local list = (baseInfo and baseInfo.buildableStrikeForces) or {}
    local rows = {}
    for i, t in ipairs(list) do
      rows[i] = {
        cols = {
          (t.isCustom and "[Custom] " or "") .. tostring(t.name or t.id),
          string.format("T%d %s", t.requiredTier or 1, WEIGHT_SHORT[t.weightClass or 1] or "M"),
          string.format("%d units", t.unitCount or 0),
          string.format("$%d", t.totalCost or 0),
        },
        raw = t,
      }
    end
    local selIdx = (#rows > 0) and 1 or nil
    local lb = widgets.listbox(nil, {
      name = "kw_mg_build_sf_lb",
      depth = 12,
      rowHeight = 26,
      fontSize = 12,
      columns = { { width = 250 }, { width = 76 }, { width = 94 }, { width = 90 } },
      rect = { parent = ov, x = bx + 18, y = by + 48, w = bw - 36, h = 348, screenName = "metagamehud" },
      onSelect = function(idx) selIdx = idx end,
    })
    if lb then lb:setItems(rows, selIdx) end

    makeHudBtn(ov, bx + 18, by + bh - 52, 220, 36, "Deploy Near Base", function()
      local picked = selIdx and list[selIdx]
      if not picked or not baseInfo then return end
      local uid, why = game.kwMeta.enqueueOp({
        opId = 89, -- MGOP_BUILD_STRIKEFORCE
        sourceId = baseInfo.id,
        x = (baseInfo.x or 1000) + 48,
        y = (baseInfo.y or 1000) - 26,
        templateId = picked.id,
      })
      s.statusNote = uid and ("Building Strike Force: " .. tostring(picked.name or picked.id)) or ("Build failed: " .. tostring(why))
      s.modalKind = nil
      renderModal()
      refreshSidebar(true)
    end, { accent = true, enabled = (#list > 0), fontSize = 12, depth = 30 })

    makeHudBtn(ov, bx + 252, by + bh - 52, 190, 36, "Pick Drop Point...", function()
      local picked = selIdx and list[selIdx]
      if not picked or not baseInfo then return end
      s.modalKind = nil
      renderModal()
      hud.startAim({
        opId = 89, -- MGOP_BUILD_STRIKEFORCE
        name = "Deploy " .. tostring(picked.name or picked.id),
        sourceId = baseInfo.id,
        templateId = picked.id,
      })
    end, { enabled = (#list > 0), fontSize = 12, depth = 32 })

    makeHudBtn(ov, bx + bw - 138, by + bh - 52, 120, 36, "Close", function()
      if game.kwMeta.setDialogState then game.kwMeta.setDialogState(1, 0) end
      s.modalKind = nil
      renderModal()
    end, { fontSize = 12, depth = 34 })

  elseif s.modalKind == "powers" then
    local powers = s.modalData or {}
    local bx, by, bw, bh = 212, 130, 600, 470
    widgets.rect(ov, bx, by, bw, bh, th.popupBg, 0.97, 2)
    widgets.drawBorder(ov, bx, by, bw, bh, th.borderFocus, 1.5)
    widgets.label(ov, "FACTIONAL STRATEGIC POWERS", bx + 18, by + 14, { size = 15, color = th.gold, depth = 3 })

    local rows = {}
    for i, pw in ipairs(powers) do
      rows[i] = {
        cols = {
          pw.name,
          string.format("$%d", pw.cost or 0),
          pw.canCast and "READY" or (pw.why or "Locked"),
        },
        raw = pw,
      }
    end
    local selIdx = (#rows > 0) and 1 or nil
    local lb = widgets.listbox(nil, {
      name = "kw_mg_powers_lb",
      depth = 12,
      rowHeight = 26,
      fontSize = 12,
      columns = { { width = 228 }, { width = 84 }, { width = 212 } },
      rect = { parent = ov, x = bx + 18, y = by + 48, w = bw - 36, h = 348, screenName = "metagamehud" },
      onSelect = function(idx) selIdx = idx end,
    })
    if lb then lb:setItems(rows, selIdx) end

    makeHudBtn(ov, bx + 18, by + bh - 52, 220, 36, "Activate Power", function()
      local pw = selIdx and powers[selIdx]
      if not pw or not pw.canCast then return end
      s.modalKind = nil
      renderModal()
      local srcId = currentSelectedId() or 0
      if pw.targetMode == "none" then
        local uid, why = game.kwMeta.enqueueOp({ opId = pw.opId, sourceId = srcId })
        s.statusNote = uid and ("Activated: " .. pw.name) or ("Failed: " .. tostring(why))
        refreshSidebar(true)
      else
        hud.startAim({ opId = pw.opId, name = pw.name, sourceId = srcId })
      end
    end, { accent = true, enabled = (#powers > 0), fontSize = 12, depth = 30 })

    makeHudBtn(ov, bx + bw - 138, by + bh - 52, 120, 36, "Close", function()
      s.modalKind = nil
      renderModal()
    end, { fontSize = 12, depth = 34 })

  elseif s.modalKind == "battle" then
    local b = s.modalData
    if not b then s.modalKind = nil renderModal() return end
    local bx, by, bw, bh = 192, 150, 640, 420
    widgets.rect(ov, bx, by, bw, bh, th.popupBg, 0.98, 2)
    widgets.drawBorder(ov, bx, by, bw, bh, th.accentBright, 2)
    widgets.label(ov, string.format("STRATEGIC ENGAGEMENT -- %s (%s)",
      tostring(b.mapZone ~= "" and b.mapZone or "World Sector"),
      ZONE_NAMES[b.tiberiumZone or 0] or "Green Zone"), bx + 20, by + 16, { size = 16, color = th.gold, depth = 3 })
    widgets.label(ov, "Tactical Arena: " .. tostring(b.arenaMap or "bamap"), bx + 20, by + 40, { size = 11, color = th.textDim, depth = 4 })

    for idx, c in ipairs(b.combatants or {}) do
      local cy = by + 74 + (idx - 1) * 58
      if cy < by + bh - 110 then
        widgets.rect(ov, bx + 20, cy, bw - 40, 50, th.bgAlt, 0.92, 10 + idx * 4)
        local kindTag = c.isBase and "[BASE]" or "[STRIKE FORCE]"
        widgets.label(ov, string.format("%s %s (%s)%s", kindTag, tostring(c.name), tostring(c.side),
          c.retreating and " -- RETREATING" or ""), bx + 30, cy + 6, { size = 13, color = c.isHuman and th.gold or th.textBright, depth = 11 + idx * 4 })
        widgets.label(ov, string.format("Strength: $%d / $%d  (%.0f%%)", c.currentValue or 0, c.initialValue or 0, c.healthPct or 0),
          bx + 30, cy + 26, { size = 11, color = th.text, depth = 12 + idx * 4 })
        local barW = 220
        widgets.rect(ov, bx + bw - 260, cy + 22, barW, 12, th.track, 1.0, 12 + idx * 4)
        local fill = math.max(0, math.min(barW, math.floor(barW * ((c.healthPct or 0) / 100.0))))
        if fill > 0 then
          widgets.rect(ov, bx + bw - 260, cy + 22, fill, 12, c.isHuman and th.gold or th.accent, 1.0, 13 + idx * 4)
        end
      end
    end

    local restrict = b.restrictionMode or 0
    if b.awaitingHumanChoice then
      makeHudBtn(ov, bx + 20, by + bh - 56, 230, 38, "PLAY TACTICAL BATTLE", function()
        game.kwMeta.resolveBattle(b.uid, "tactical")
      end, { accent = true, enabled = (restrict ~= 1), fontSize = 13, depth = 60 })

      makeHudBtn(ov, bx + 266, by + bh - 56, 180, 38, "AUTO-RESOLVE", function()
        game.kwMeta.resolveBattle(b.uid, "autoresolve")
        refreshSidebar(true)
      end, { enabled = (restrict ~= 2), fontSize = 13, depth = 62 })

      makeHudBtn(ov, bx + 462, by + bh - 56, 158, 38, "INSTANT RESOLVE", function()
        game.kwMeta.resolveBattle(b.uid, "instant")
        s.modalKind = nil
        renderModal()
        refreshSidebar(true)
      end, { enabled = (restrict ~= 2), fontSize = 12, depth = 64 })
    elseif b.autoResolving and not b.resolved then
      widgets.label(ov, string.format("Auto-Resolving Combat -- Round %d...", b.round or 1), bx + 24, by + bh - 48, {
        size = 14, color = th.gold, depth = 60,
      })
      makeHudBtn(ov, bx + bw - 220, by + bh - 56, 200, 38, "RETREAT (+30% DMG)", function()
        game.kwMeta.retreatBattle(b.uid)
      end, { accent = true, fontSize = 12, depth = 62 })
    end

  elseif s.modalKind == "saveload" then
    local bx, by, bw, bh = 222, 140, 580, 460
    widgets.rect(ov, bx, by, bw, bh, th.popupBg, 0.98, 2)
    widgets.drawBorder(ov, bx, by, bw, bh, th.borderFocus, 1.5)
    widgets.label(ov, "GLOBAL CONQUEST SAVE / LOAD / MENU", bx + 20, by + 16, { size = 15, color = th.gold, depth = 3 })

    s.saveInput = widgets.textinput(nil, string.format("Turn%d_Conquest", (s.lastWorld and s.lastWorld.turn) or 1), nil, {
      name = "kw_mg_save_name",
      depth = 10,
      maxLength = 32,
      rect = { parent = ov, x = bx + 20, y = by + 50, w = 360, h = 30, screenName = "metagamehud" },
    })
    makeHudBtn(ov, bx + 394, by + 50, 166, 30, "Save Conquest", function()
      local nm = s.saveInput and s.saveInput:text() or "GlobalConquest"
      local ok, res = game.kwMeta.saveGame(nm)
      s.statusNote = ok and ("Saved: " .. tostring(res)) or ("Save failed: " .. tostring(res))
      renderModal()
    end, { accent = true, fontSize = 12, depth = 12 })

    local saves = game.kwMeta.listSaves() or {}
    local rows = {}
    for i, sv in ipairs(saves) do
      rows[i] = { cols = { sv.name or sv.file, (sv.date or "") .. " " .. (sv.time or "") }, raw = sv }
    end
    local selIdx = (#rows > 0) and 1 or nil
    local lb = widgets.listbox(nil, {
      name = "kw_mg_hud_saves_lb",
      depth = 18,
      rowHeight = 25,
      fontSize = 12,
      columns = { { width = 350 }, { width = 160 } },
      rect = { parent = ov, x = bx + 20, y = by + 94, w = bw - 40, h = 290, screenName = "metagamehud" },
      onSelect = function(idx) selIdx = idx end,
    })
    if lb then lb:setItems(rows, selIdx) end

    makeHudBtn(ov, bx + 20, by + bh - 54, 150, 36, "Load Selected", function()
      local sv = selIdx and saves[selIdx]
      if sv then game.kwMeta.loadSave(sv.file) end
    end, { enabled = (#saves > 0), fontSize = 12, depth = 30 })

    makeHudBtn(ov, bx + 184, by + bh - 54, 180, 36, "Exit to Main Menu", function()
      s.modalKind = nil
      game.exitGame()
    end, { fontSize = 12, depth = 32 })

    makeHudBtn(ov, bx + bw - 140, by + bh - 54, 120, 36, "Resume", function()
      s.modalKind = nil
      renderModal()
    end, { accent = true, fontSize = 12, depth = 34 })

  elseif s.modalKind == "gameover" then
    local w = s.lastWorld or {}
    local won = (w.winningSlot == w.localSlot)
    local bx, by, bw, bh = 262, 220, 500, 270
    widgets.rect(ov, bx, by, bw, bh, th.popupBg, 0.98, 2)
    widgets.drawBorder(ov, bx, by, bw, bh, won and th.gold or th.accentBright, 2)
    widgets.label(ov, won and "GLOBAL CONQUEST VICTORY!" or "GLOBAL CONQUEST DEFEAT", bx + 24, by + 24, {
      size = 20, color = won and th.gold or th.accentBright, depth = 3,
    })
    widgets.label(ov, tostring(w.victoryReason or "Campaign concluded"), bx + 24, by + 68, {
      size = 13, color = th.textBright, width = bw - 48, depth = 4,
    })
    widgets.label(ov, string.format("Completed on Strategic Turn %d", w.turn or 1), bx + 24, by + 104, {
      size = 12, color = th.text, depth = 5,
    })
    makeHudBtn(ov, bx + 130, by + bh - 62, 240, 40, "Return to Main Menu", function()
      s.modalKind = nil
      game.exitGame()
    end, { accent = true, fontSize = 14, depth = 20 })
  end
end

-- --- Strategic Radar & Right Sidebar Refresh -------------------------------------------------------

local function redrawRadarPins(world)
  if not s or not s.radarLayer or not s.radarLayer.alive or not world or not world.mapObjects then
    return
  end
  s.radarLayer:remove()
  s.radarLayer = widgets.container(s.sidebarBase, "kw_mg_radar_pins", 796, 46, 18350)
  local rw, rh = 216, 132
  local mo = world.mapObjects
  local function toRX(wx) return math.max(3, math.min(rw - 5, math.floor((tonumber(wx) or 0) / WORLD_W * rw))) end
  local function toRY(wy) return math.max(3, math.min(rh - 5, rh - math.floor((tonumber(wy) or 0) / WORLD_H * rh))) end

  for _, t in ipairs(mo.tiberiumNodes or {}) do
    widgets.rect(s.radarLayer, toRX(t.x), toRY(t.y), 3, 3, 0x00CC44, 0.85, 2)
  end
  for _, c in ipairs(mo.cities or {}) do
    widgets.rect(s.radarLayer, toRX(c.x), toRY(c.y), 3, 3, 0x90CAF9, 0.9, 3)
  end
  for _, b in ipairs(mo.bases or {}) do
    local col = (b.ownerSlot == world.localSlot) and 0xFFCC00 or 0xFF3B30
    widgets.rect(s.radarLayer, toRX(b.x) - 2, toRY(b.y) - 2, 6, 6, col, 1.0, 5)
  end
  for _, sf in ipairs(mo.strikeForces or {}) do
    local col = (sf.ownerSlot == world.localSlot) and 0x00FFAA or 0xFF6655
    widgets.rect(s.radarLayer, toRX(sf.x) - 1, toRY(sf.y) - 1, 4, 4, col, 1.0, 6)
  end
end

refreshSidebar = function(force)
  if not s or not s.screen or not s.screen.alive or not game.kwMeta then
    return
  end
  local world = game.kwMeta.worldState()
  if not world then
    return
  end
  s.lastWorld = world
  local me = findLocalPlayerState(world)

  -- Update Top Statistics Bar
  if s.lblTurn then
    s.lblTurn.setText(string.format("TURN %d  |  %s", world.turn or 1, PHASE_LABELS[world.phase or 0] or world.phaseName or "OPERATIONS"))
  end
  if s.lblTib and me then
    s.lblTib.setText(string.format("%s  |  Tiberium: $%d / $%d  (+%d/turn, Rsv $%d)",
      tostring(me.factionLabel or me.side), me.availableTiberium or 0, me.maxTiberium or 30000,
      me.lastTurnIncome or me.freeTiberiumPerTurn or 0, me.reservedTiberium or 0))
  end
  if s.lblVictory then
    local gdiPct, scrinTwr = 0.0, 0
    for _, p in ipairs(world.players or {}) do
      if p.parentFaction == 0 and (p.worldOwnershipPct or 0) > gdiPct then gdiPct = p.worldOwnershipPct end
      if p.parentFaction == 2 and (p.alienTowersCount or 0) > scrinTwr then scrinTwr = p.alienTowersCount end
    end
    s.lblVictory.setText(string.format("GDI Territory: %.0f%%/%.0f%%  |  Nod Unrest: %.0f%%/%.0f%%  |  Scrin Towers: %d/%d",
      gdiPct, world.gdiVictoryTargetPct or 85,
      world.citiesAtFullUnrestPct or 0, world.nodVictoryTargetPct or 85,
      scrinTwr, world.scrinVictoryTargetTowers or 9))
  end
  if s.lblStatus then
    local evs = game.kwMeta.events() or {}
    local lastEv = (#evs > 0) and evs[#evs].message or ""
    s.lblStatus.setText(s.statusNote ~= "" and s.statusNote or lastEv)
  end
  if s.btnEndTurn then
    s.btnEndTurn.setEnabled((world.phase == 0) and not world.gameOver)
  end

  redrawRadarPins(world)

  -- Auto-pop Battle Resolution or GameOver modals
  if world.gameOver and s.modalKind ~= "gameover" then
    s.modalKind = "gameover"
    renderModal()
  elseif world.phase == 3 then
    local battles = game.kwMeta.battles() or {}
    local activeB = nil
    for _, b in ipairs(battles) do
      if not b.resolved and (b.awaitingHumanChoice or b.autoResolving) then
        activeB = b
        break
      end
    end
    if activeB then
      s.modalKind = "battle"
      s.modalData = activeB
      renderModal()
    elseif s.modalKind == "battle" then
      s.modalKind = nil
      renderModal()
    end
  elseif s.modalKind == "battle" then
    s.modalKind = nil
    renderModal()
  end

  -- Check if selection or pending ops changed before rebuilding dynamic inspector buttons
  local selId = currentSelectedId() or 0
  local pending = game.kwMeta.pendingOps() or {}
  local sig = string.format("%d:%d:%d:%d", selId, world.turn or 1, world.phase or 0, #pending)
  if not force and s.lastInspectorSig == sig then
    return
  end
  s.lastInspectorSig = sig

  if s.inspector and s.inspector.alive then
    s.inspector:remove()
  end
  local th = widgets.theme()
  local insp = widgets.container(s.sidebarBase, "kw_mg_inspector", 792, 188, 18400)
  s.inspector = insp

  local info = (selId > 0) and game.kwMeta.inspectObject(selId) or nil
  local ops = game.kwMeta.availableOps(selId > 0 and selId or nil) or {}
  local powers = {}
  local directOps = {}
  for _, op in ipairs(ops) do
    if op.category == "power" then
      powers[#powers + 1] = op
    else
      directOps[#directOps + 1] = op
    end
  end

  local cy = 0
  if not info then
    widgets.label(insp, "NO OBJECT SELECTED", 6, cy, { size = 13, color = th.gold, depth = 2 })
    widgets.label(insp, "Click a Base, Strike Force, City, or", 6, cy + 20, { size = 11, color = th.textDim, depth = 3 })
    widgets.label(insp, "use Next Base / Next SF below.", 6, cy + 35, { size = 11, color = th.textDim, depth = 4 })
    cy = cy + 62
  elseif info.kind == "base" then
    widgets.label(insp, string.format("%s (Tier %d)", tostring(info.name), info.tier or 1), 6, cy, { size = 13, color = th.gold, width = 214, depth = 2 })
    widgets.label(insp, string.format("%s | AOI %.0f | Pwr:%s Def:%s",
      tostring(info.side), info.influenceRadius or 100,
      info.hasPower and "Y" or (info.queuedPower and "Q" or "N"),
      info.hasDefenses and "Y" or (info.queuedDefenses and "Q" or "N")), 6, cy + 18, { size = 10, color = th.text, depth = 3 })
    cy = cy + 38

    if info.isLocal then
      -- 5 Strategic Building slots
      for _, sb in ipairs(info.stratBuildings or {}) do
        if sb.objectName and sb.objectName ~= "" then
          local stTag = sb.built and "[BUILT] " or (sb.queued and "[QUEUED] " or string.format("[$%d] ", sb.cost or 0))
          makeHudBtn(insp, 4, cy, 216, 22, stTag .. tostring(sb.displayName or sb.objectName), function()
            local uid, why = game.kwMeta.enqueueOp({
              opId = 20, -- MGOP_CONSTRUCT_STRATEGIC_BUILDING
              sourceId = info.id,
              targetId = info.id,
              stratSlot = sb.slot,
            })
            s.statusNote = uid and ("Queued Strategic Building: " .. tostring(sb.displayName)) or ("Blocked: " .. tostring(why))
            refreshSidebar(true)
          end, {
            enabled = (world.phase == 0 and not sb.built and not sb.queued and not sb.restricted),
            active = sb.built,
            fontSize = 10,
            depth = 10 + sb.slot * 2,
          })
          cy = cy + 24
        end
      end
    end
  elseif info.kind == "strikeforce" then
    widgets.label(insp, string.format("%s [%s]", tostring(info.name), WEIGHT_SHORT[info.weightClass or 1] or "M"), 6, cy, {
      size = 13, color = th.gold, width = 214, depth = 2,
    })
    widgets.label(insp, string.format("Units: %d/%d | HP %.0f%% | Val $%d",
      info.aliveUnits or 0, info.totalUnits or 0, info.avgHealthPct or 0, info.currentValue or 0), 6, cy + 18, {
      size = 10, color = th.text, depth = 3,
    })
    cy = cy + 36
    -- Compact unit summary (up to 4 grouped rows)
    local grouped, order = {}, {}
    for _, u in ipairs(info.units or {}) do
      if (u.healthPct or 0) > 0.1 then
        local k = u.displayName or u.objectName
        if not grouped[k] then
          grouped[k] = { count = 0, hp = 0 }
          order[#order + 1] = k
        end
        grouped[k].count = grouped[k].count + 1
        grouped[k].hp = grouped[k].hp + (u.healthPct or 100)
      end
    end
    for i = 1, math.min(4, #order) do
      local k = order[i]
      local g = grouped[k]
      widgets.label(insp, string.format("- %s x%d (%.0f%%)", k, g.count, g.hp / g.count), 8, cy, {
        size = 10, color = th.textBright, width = 210, depth = 5 + i,
      })
      cy = cy + 15
    end
    cy = cy + 4
  elseif info.kind == "city" then
    widgets.label(insp, "CITY: " .. tostring(info.name), 6, cy, { size = 13, color = th.gold, depth = 2 })
    widgets.label(insp, string.format("Population: %.0f / %.0f (%.0f%%)", info.population or 0, info.maxPopulation or 100, info.populationPct or 0),
      6, cy + 20, { size = 11, color = th.textBright, depth = 3 })
    widgets.label(insp, string.format("Civil Unrest: %.0f%%  |  Tax: +$%d", info.unrestPct or 0, info.incomeForLocal or 0),
      6, cy + 38, { size = 11, color = th.gold, depth = 4 })
    cy = cy + 62
  elseif info.kind == "tiberium" then
    widgets.label(insp, tostring(info.name), 6, cy, { size = 13, color = th.gold, depth = 2 })
    widgets.label(insp, string.format("Yield: %.0f / %.0f (%.0f%%)", info.amount or 0, info.maxAmount or 100, info.amountPct or 0),
      6, cy + 20, { size = 11, color = th.textBright, depth = 3 })
    widgets.label(insp, ZONE_NAMES[info.zone or 0] or "Green Zone", 6, cy + 38, { size = 11, color = th.gold, depth = 4 })
    cy = cy + 62
  end

  -- Direct Operations for selected Base / StrikeForce
  for idx, op in ipairs(directOps) do
    if cy > 365 then break end
    local label = (op.cost and op.cost > 0) and string.format("%s ($%d)", op.name, op.cost) or op.name
    makeHudBtn(insp, 4, cy, 216, 24, label, function()
      if op.opId == 89 and info then
        s.modalKind = "build_sf"
        s.modalData = info
        renderModal()
      elseif op.targetMode == "none" then
        local uid, why = game.kwMeta.enqueueOp({ opId = op.opId, sourceId = selId, targetId = selId })
        s.statusNote = uid and ("Executed: " .. op.name) or ("Blocked: " .. tostring(why))
        refreshSidebar(true)
      else
        hud.startAim({ opId = op.opId, name = op.name, sourceId = selId })
      end
    end, {
      enabled = (world.phase == 0) and (op.opId == 89 or op.canCast),
      accent = (op.opId == 89 or op.opId == 0),
      fontSize = 11,
      depth = 40 + idx * 2,
    })
    cy = cy + 26
  end

  -- Factional Strategic Powers Launcher Button
  makeHudBtn(insp, 4, 394, 216, 26, string.format("Factional Strategic Powers (%d)...", #powers), function()
    s.modalKind = "powers"
    s.modalData = powers
    renderModal()
  end, { accent = true, enabled = (world.phase == 0 and #powers > 0), fontSize = 11, depth = 110 })

  -- Pending Operations Queue (with one-click Cancel & Refund)
  widgets.label(insp, string.format("PENDING QUEUE (%d)", #pending), 6, 426, { size = 11, color = th.gold, depth = 115 })
  for i = 1, math.min(3, #pending) do
    local pop = pending[i]
    local py = 442 + (i - 1) * 24
    makeHudBtn(insp, 4, py, 216, 22, string.format("[Cancel +$%d] %s (%dt)", pop.reservedCost or 0, pop.name, pop.turnsToComplete or 0), function()
      game.kwMeta.cancelOp(pop.uid)
      s.statusNote = "Cancelled operation & refunded $" .. tostring(pop.reservedCost or 0)
      refreshSidebar(true)
    end, { enabled = (world.phase == 0), fontSize = 10, depth = 120 + i * 2 })
  end
end

-- --- Public & Test Helpers -------------------------------------------------------------------------

function hud.state()
  return s
end

function hud.endTurn()
  if not game.kwMeta then return false end
  cancelAimMode()
  local ok = game.kwMeta.endTurn()
  refreshSidebar(true)
  return ok
end

function hud.openBuildModal()
  if not s then return false end
  local selId = currentSelectedId()
  local info = selId and game.kwMeta.inspectObject(selId) or nil
  if not info or info.kind ~= "base" then
    local world = game.kwMeta.worldState()
    for _, b in ipairs((world and world.mapObjects and world.mapObjects.bases) or {}) do
      if b.ownerSlot == world.localSlot then
        hud.selectObject(b.id, false)
        info = game.kwMeta.inspectObject(b.id)
        break
      end
    end
  end
  if not info or info.kind ~= "base" then return false end
  s.modalKind = "build_sf"
  s.modalData = info
  renderModal()
  return true
end

function hud.openSaveModal()
  if not s then return false end
  s.modalKind = "saveload"
  renderModal()
  return true
end

-- --- Lifecycle -------------------------------------------------------------------------------------

function hud.onShow(screen)
  screen:gotoAndStop(screen.frames or 21)
  for _, path in ipairs(HIDDEN_SURFACES) do
    local clip = screen:find(path) or screen:child(path)
    if clip and clip.alive then
      clip.visible = false
      clip.enabled = false
    end
  end

  local th = widgets.theme()
  s = {
    screen = screen,
    statusNote = "Select a Base or Strike Force to issue strategic operations.",
    pinnedObjectId = nil,
    modalKind = nil,
    lastUpdateMs = 0,
  }

  -- Top Bar (0..1024 x 0..40)
  local top = widgets.container(screen, "kw_mg_topbar", 0, 0, 18100)
  widgets.rect(top, 0, 0, 1024, 40, th.bg, 0.92, 1)
  widgets.drawBorder(top, 0, 0, 1024, 40, th.border, 1)
  s.lblTurn = widgets.label(top, "TURN 1  |  1. OPERATIONS", 12, 4, { size = 13, color = th.gold, depth = 3 })
  s.lblVictory = widgets.label(top, "", 12, 22, { size = 10, color = th.text, depth = 4 })
  s.lblTib = widgets.label(top, "", 420, 4, { size = 12, color = th.textBright, depth = 5 })
  s.lblStatus = widgets.label(top, s.statusNote, 420, 22, { size = 10, color = th.gold, width = 450, depth = 6 })

  makeHudBtn(top, 888, 6, 124, 28, "Save / Menu", function()
    hud.openSaveModal()
  end, { fontSize = 11, depth = 10 })

  -- Aiming Banner (center top, hidden unless targeting)
  local aimB = widgets.container(screen, "kw_mg_aim_banner", 160, 46, 18900)
  widgets.rect(aimB, 0, 0, 610, 30, th.bgSelected, 0.95, 1)
  widgets.drawBorder(aimB, 0, 0, 610, 30, th.gold, 1.5)
  s.aimLbl = widgets.label(aimB, "", 12, 7, { size = 11, color = th.gold, width = 586, depth = 2 })
  aimB.visible = false
  s.aimBanner = aimB

  -- Right Sidebar (788..1024 x 40..768)
  local sb = widgets.container(screen, "kw_mg_sidebar", 0, 0, 18200)
  s.sidebarBase = sb
  widgets.rect(sb, 788, 40, 236, 728, th.bg, 0.91, 1)
  widgets.drawBorder(sb, 788, 40, 236, 728, th.border, 1)

  -- Strategic Radar Box (796..1012 x 46..178)
  widgets.rect(sb, 796, 46, 216, 132, 0x09131A, 0.96, 2)
  widgets.drawBorder(sb, 796, 46, 216, 132, th.borderDim, 1)
  s.radarLayer = widgets.container(sb, "kw_mg_radar_pins", 796, 46, 18350)
  local radarHit = widgets.rect(sb, 796, 46, 216, 132, 0x000000, 0.001, 20)
  if radarHit then
    radarHit:on("click", function()
      local x0, y0, x1, y1 = radarHit:bounds()
      local mx, my = ui.mouse()
      if x0 and x1 > x0 and y1 > y0 and game.lookAt then
        local fx = math.max(0, math.min(1, (mx - x0) / (x1 - x0)))
        local fy = math.max(0, math.min(1, 1.0 - (my - y0) / (y1 - y0)))
        game.lookAt(fx * WORLD_W, fy * WORLD_H)
      end
    end)
  end

  -- Bottom Action & Turn Bar (0..788 x 720..768)
  local bot = widgets.container(screen, "kw_mg_bottombar", 0, 720, 18250)
  widgets.rect(bot, 0, 0, 788, 48, th.bg, 0.92, 1)
  widgets.drawBorder(bot, 0, 0, 788, 48, th.border, 1)

  makeHudBtn(bot, 12, 8, 130, 32, "Next Own Base", function()
    local w = game.kwMeta.worldState()
    local list = {}
    for _, b in ipairs((w and w.mapObjects and w.mapObjects.bases) or {}) do
      if b.ownerSlot == w.localSlot then list[#list + 1] = b end
    end
    cycleOwnedObjects(list)
  end, { fontSize = 11, depth = 10 })

  makeHudBtn(bot, 150, 8, 150, 32, "Next Strike Force", function()
    local w = game.kwMeta.worldState()
    local list = {}
    for _, sf in ipairs((w and w.mapObjects and w.mapObjects.strikeForces) or {}) do
      if sf.ownerSlot == w.localSlot then list[#list + 1] = sf end
    end
    cycleOwnedObjects(list)
  end, { fontSize = 11, depth = 12 })

  makeHudBtn(bot, 308, 8, 130, 32, "Next City", function()
    local w = game.kwMeta.worldState()
    cycleOwnedObjects((w and w.mapObjects and w.mapObjects.cities) or {})
  end, { fontSize = 11, depth = 14 })

  makeHudBtn(bot, 446, 8, 136, 32, "Build Strike Force", function()
    hud.openBuildModal()
  end, { fontSize = 11, depth = 16 })

  s.btnEndTurn = makeHudBtn(bot, 596, 6, 180, 36, "END TURN  >>", function()
    hud.endTurn()
  end, { accent = true, fontSize = 14, depth = 20 })

  -- Auto-focus local player's first base on initial load
  local w0 = game.kwMeta and game.kwMeta.worldState and game.kwMeta.worldState()
  if w0 and w0.mapObjects and w0.mapObjects.bases then
    for _, b in ipairs(w0.mapObjects.bases) do
      if b.ownerSlot == w0.localSlot then
        hud.selectObject(b.id, true)
        break
      end
    end
  end
  refreshSidebar(true)
end

function hud.onUpdate(_, ms)
  if not s then return end
  if ms - (s.lastUpdateMs or 0) >= 120 then
    s.lastUpdateMs = ms
    refreshSidebar(false)
  end
end

function hud.onHide()
  cancelAimMode()
  widgets.resetScreenState("metagamehud")
  if s and s.saveInput then s.saveInput:destroy() end
  s = nil
end

function hud.onKey(screen, key, down, repeated, shift, caps)
  if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
    return true
  end
  if down and (key == "ESC" or key == "ESCAPE") then
    if s and s.aimOp then
      cancelAimMode()
      return true
    end
    if s and s.modalKind and s.modalKind ~= "battle" and s.modalKind ~= "gameover" then
      s.modalKind = nil
      renderModal()
      return true
    end
    hud.openSaveModal()
    return true
  end
  if down and (key == "ENTER" or key == "RETURN") and s and not s.modalKind then
    hud.endTurn()
    return true
  end
  return false
end

return hud
