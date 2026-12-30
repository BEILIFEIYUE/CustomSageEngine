-- cnc3/objectives.lua -- C&C3: Tiberium Wars ("cc3") & Kane's Wrath ("kw") Tactical Mission HUD controller.
--
-- Drives all in-game single-player campaign & tutorial mission presentation layers on TacticalHUD.apt:
--   - subtitlePanelSurface               ("subtitles" canvas -> RA3Tutorial::drawSubtitles)
--   - main.timerSurface                  ("counters" canvas -> RA3Tutorial::drawCounterRows)
--   - main.objectiveIndicatorStage       (TacticalHUDObjectiveIndicatorStage: WaypointIndicator & OffScreenIndicator)
--   - main.radar panel.objectiveStage    (TacticalHUDRadar:ObjectiveIndicator pins via game.worldToRadar)
--   - main.radar movieSurface            ("movie" VP6 radar PIP transmission surface)
--   - main.popUpMetaStage                (TacticalObjectiveIntroPopUp, TacticalObjectiveCompletedPopUp,
--                                         TacticalNewIntelligencePopUp, NotificationPopUp)
--   - letterBoxLayer / inputShield / fade (CAMERA_LETTERBOX_*, DISABLE_INPUT, FADE_*, HIDE_UI / SHOW_UI)
--   - main.gadgetFlashStage              (GadgetFlashStage:GadgetFlash 9-slice "box" pulsing highlight)
--   - tacticalobjectivesdialog           (Modal Primary / Bonus Objectives list, detail pane & HUD arrow checkbox)
--   - inteldatabase (inGame overlay)     (Modal in-game Intelligence Database filtered to player faction)
--   - Queue tab switch & UI propositions (SWITCH_TO_PRODUCTION_QUEUE_TAB, UI_STATE_PROPOSITION_STATE)

local ui = require("ui")
local widgets = require("cnc3.widgets")

local objectives = {}

local STAGE_W, STAGE_H = 1024, 768
local SIDEBAR_STAGE_W = 248 -- 1024 - 776 (main.sidebarFrame right-anchor margin)
local PROMPT_DEPTH = 100
local BANNER_DEPTH = 200
local FLASH_SLICE = 23

local OBJECTIVES_DIALOG_SCREEN = "tacticalobjectivesdialog"
local INTEL_DB_SCREEN = "inteldatabase"

local SLOT_TO_ELEMENTS = {
  SellMode                       = { "sellbutton", "sell_button" },
  ToggleRepairMode               = { "repairbutton", "toggle_repair_button" },
  TogglePowerMode                = { "powerbutton", "toggle_power_button" },
  SideBarSelectionRefinementPage = { "selectionrefinementtab", "selection_refinement_tab" },
  SideBarMainStructurePage       = { "mainstructurestab", "main_structure_tab" },
  SideBarOtherStructurePage      = { "otherstructurestab", "other_structure_tab" },
  SideBarInfantryPage            = { "infantrytab", "infantry_tab" },
  SideBarVehiclePage             = { "vehicletab", "vehicle_tab" },
  SideBarAircraftPage            = { "aircrafttab", "aircraft_tab" },
  AttackMove                     = { "attackmovebutton", "attack_move_button" },
  ForceAttack                    = { "forceattackbutton", "force_attack_button" },
  ForceMove                      = { "forcemovebutton", "force_move_button" },
  ReverseMove                    = { "reversemovebutton", "reverse_move_button" },
  Stop                           = { "stopbutton", "stop_button" },
  PlanningMode                   = { "planningmodebutton", "planning_mode_button" },
  WaypointMode                   = { "waypointmodebutton", "waypoint_mode_button" },
  StanceAggressive               = { "aggressivestancebutton", "aggressive_stance_button" },
  StanceGuard                    = { "guardstancebutton", "guard_stance_button" },
  StanceHoldFire                 = { "holdfirestancebutton", "hold_fire_stance_button" },
  StanceHoldPosition             = { "holdgroundstancebutton", "hold_ground_stance_button" },
}

local s = nil
local dialogState = nil
local intelModalState = nil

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

local function tr(candidates, fallback)
  for _, k in ipairs(candidates) do
    local clean = k:gsub("^%$", "")
    local got = ui.string(clean)
    if got and got ~= "" then
      return (got:gsub("[\r\n]+$", ""))
    end
  end
  return widgets.str(candidates[1], fallback)
end

local function resolveString(keyOrText)
  if not keyOrText or keyOrText == "" then
    return ""
  end
  local clean = tostring(keyOrText):gsub("^%$", "")
  local found = ui.string(clean)
  if found and found ~= "" then
    return (found:gsub("[\r\n]+$", ""))
  end
  if clean:match("^[%w_]+:[%S]+$") then
    return ""
  end
  return tostring(keyOrText)
end

local function normName(name)
  if not name then
    return ""
  end
  local low = string.lower(tostring(name))
  if low:sub(1, 4) == "cc3_" or low:sub(1, 4) == "ra3_" then
    low = low:sub(5)
  elseif low:sub(1, 3) == "kw_" then
    low = low:sub(4)
  end
  return low
end

local function windowToLocal(clip, wx, wy)
  if not clip or not clip.alive then
    return wx, wy
  end
  local bx0, by0, bx1, by1 = clip:bounds()
  local lx0, ly0, lx1, ly1 = clip:localBounds()
  if bx0 and lx0 and (bx1 - bx0) > 1e-3 and (by1 - by0) > 1e-3 then
    local lx = lx0 + (wx - bx0) * (lx1 - lx0) / (bx1 - bx0)
    local ly = ly0 + (wy - by0) * (ly1 - ly0) / (by1 - by0)
    return lx, ly
  end
  local w, h = ui.viewport()
  local scale = math.min(w / STAGE_W, h / STAGE_H)
  if scale <= 0 then
    scale = 1
  end
  local sx = (wx - (w - STAGE_W * scale) * 0.5) / scale
  local sy = (wy - (h - STAGE_H * scale) * 0.5) / scale
  local ox, oy = 0, 0
  local cur = clip
  while cur and cur.parent do
    ox = ox + cur.x
    oy = oy + cur.y
    cur = cur.parent
  end
  return sx - ox, sy - oy
end

local function coverStageViewport(obj, baseW, baseH)
  if not obj or not obj.alive then
    return
  end
  local w, h = ui.viewport()
  local scale = math.min(w / STAGE_W, h / STAGE_H)
  if scale <= 0 then
    return
  end
  obj.x = -(w - STAGE_W * scale) * 0.5 / scale - 2
  obj.y = -(h - STAGE_H * scale) * 0.5 / scale - 2
  obj.scaleX = (w / scale + 4) / (baseW or STAGE_W)
  obj.scaleY = (h / scale + 4) / (baseH or STAGE_H)
end

local function isVisibleChain(obj)
  local cur = obj
  while cur do
    if not cur.alive or not cur.visible or cur.alpha <= 0.01 then
      return false
    end
    cur = cur.parent
  end
  return true
end

-- Expand objectives across live linked positions; if links exist, only emit live links so destroyed targets vanish cleanly
local function perPlace(list)
  local out = {}
  for _, obj in ipairs(list or {}) do
    local links = obj.links or {}
    if #links > 0 then
      local n = 0
      for _, place in ipairs(links) do
        if place.hasPos and place.x and place.y then
          n = n + 1
          out[#out + 1] = setmetatable({
            id = n == 1 and obj.id or (obj.id .. "_place" .. tostring(n)),
            target = obj.id,
            hasPos = true,
            objectId = place.objectId,
            x = place.x,
            y = place.y,
            z = place.z,
            topZ = place.topZ,
          }, { __index = obj })
        end
      end
    elseif obj.hasPos and obj.x and obj.y then
      out[#out + 1] = obj
    end
  end
  return out
end

local function firstLivePosOf(obj)
  if not obj then
    return nil
  end
  for _, place in ipairs(obj.links or {}) do
    if place.hasPos and place.x and place.y then
      return place
    end
  end
  if obj.hasPos and obj.x and obj.y then
    return obj
  end
  return nil
end

-- --- Tutorial / Script Disable Queries -----------------------------------------------------------

function objectives.activeState()
  return (s and s.cached) or (game.tutorial and game.tutorial()) or nil
end

function objectives.isMissionMode()
  local cm = game.campaignMission and game.campaignMission() or nil
  if cm and cm.active then
    return true
  end
  local tut = objectives.activeState()
  return tut ~= nil and tut.active == true
end

function objectives.isElementDisabled(elementId)
  local tut = objectives.activeState()
  if not tut or not tut.active or not tut.disabled or not tut.disabled.elements or not elementId then
    return false
  end
  local low = string.lower(tostring(elementId))
  if tut.disabled.elements[low] == true then
    return true
  end
  local noUnderscore = low:gsub("_", "")
  if noUnderscore ~= low and tut.disabled.elements[noUnderscore] == true then
    return true
  end
  return false
end

function objectives.isBuildDisabled(templateName)
  local tut = objectives.activeState()
  if not tut or not tut.active or not tut.disabled or not tut.disabled.builds or not templateName then
    return false
  end
  return tut.disabled.builds[normName(templateName)] == true
end

function objectives.isAbilityDisabled(commandName, objectId)
  local tut = objectives.activeState()
  if not tut or not tut.active or not tut.disabled or not commandName then
    return false
  end
  local want = string.lower(tostring(commandName))
  for _, entry in ipairs(tut.disabled.abilities or {}) do
    if string.lower(entry.command or "") == want then
      if not entry.objectId or not objectId or entry.objectId == objectId then
        return true
      end
    end
  end
  return false
end

function objectives.isPowerDisabled(powerName)
  local tut = objectives.activeState()
  if not tut or not tut.active or not tut.disabled or not tut.disabled.powers or not powerName then
    return false
  end
  return tut.disabled.powers[normName(powerName)] == true
end

function objectives.isHotKeySlotDisabled(slot)
  local tut = objectives.activeState()
  if not tut or not tut.active then
    return false
  end
  if tut.inputDisabled then
    return true
  end
  local elems = slot and SLOT_TO_ELEMENTS[slot]
  if elems and tut.disabled and tut.disabled.elements then
    for _, e in ipairs(elems) do
      if tut.disabled.elements[e] then
        return true
      end
    end
  end
  return false
end

function objectives.hasUnreadObjectives()
  return s ~= nil and s.unreadObjectives == true
end

function objectives.hasUnreadIntel()
  return s ~= nil and s.unreadIntel == true
end

-- --- TacticalObjectivesDialog Modal ("tacticalobjectivesdialog") ---------------------------------

local function stretchDialogDim(dialog)
  if not dialog or not dialog.alive then
    return
  end
  local vw, vh = ui.viewport()
  if not vw or not vh or vw <= 0 or vh <= 0 then
    return
  end
  local sc = math.min(vw / STAGE_W, vh / STAGE_H)
  if sc <= 0 then
    return
  end
  local displayW = vw / sc
  local displayH = vh / sc
  local displayL = (STAGE_W - displayW) * 0.5
  local displayT = (STAGE_H - displayH) * 0.5
  local dim = atDepth(dialog, 1)
  if dim and dim.kind == "movieclip" then
    dim.x = displayL - dialog.x
    dim.y = displayT - dialog.y
    dim.scaleX = displayW / 100
    dim.scaleY = displayH / 100
  end
end

local function setupObjectiveIconStage(iconHolder, isBonus, ordinal)
  if not iconHolder or not iconHolder.alive then
    return
  end
  if iconHolder:loadMovie("tacticalobjectiveicon") then
    local ic = iconHolder:child("icon")
    if ic then
      ic:gotoAndStop(isBonus and "_bonus" or "_primary")
    end
    local ord = iconHolder:child("ordinal")
    if ord then
      setAllDescendantText(ord, tostring(ordinal or ""))
    end
  end
end

local function updateDialogDetail(ds, obj)
  if not ds or not ds.detail or not ds.detail.alive then
    return
  end
  local detail = ds.detail
  if not obj then
    detail:gotoAndStop(1) -- "_hide"
    return
  end
  -- Settled frames verified from TacticalObjectivesDialog.apt char 105: _primary = 30, _bonus = 49
  local wantFrame = obj.bonus and 49 or 30
  if not detail:gotoAndStop(wantFrame) then
    detail:gotoAndStop(obj.bonus and "_bonus" or "_primary")
  end
  local titleClip = detail:child("titleText")
  if titleClip then
    setAllDescendantText(titleClip, tr({ "GUI:TacticalObjectivesDialogObjectiveDetailTitle" }, "OBJECTIVE DESCRIPTION"))
  end
  local ordClip = atDepth(detail, 14)
  if ordClip then
    setAllDescendantText(ordClip, string.format("%02d", tonumber(obj.ordinal) or 1))
  end
  local iconClip = atDepth(detail, 16)
  if iconClip then
    setupObjectiveIconStage(iconClip, obj.bonus == true, obj.ordinal)
  end
  local descContainer = atDepth(detail, 4)
  if descContainer then
    for _, nm in ipairs({ "scrollBarPlaceholder", "scrollBar" }) do
      local sb = descContainer:child(nm)
      if sb then
        sb.visible = false
      end
    end
    local txtHolder = descContainer:child("text")
    local descStr = resolveString((obj.description and obj.description ~= "") and obj.description or obj.title)
    if txtHolder then
      txtHolder.y = 5
      setAllDescendantText(txtHolder, descStr)
    end
  end
end

local function populateObjectivesDialog(ds)
  local dialog = ds and ds.dialog
  if not dialog or not dialog.alive then
    return
  end
  local listBox = dialog:child("objectiveListBox")
  local items = listBox and listBox:child("items")
  if listBox then
    for _, nm in ipairs({ "scrollBarPlaceholder", "scrollBar" }) do
      local sb = listBox:child(nm)
      if sb then
        sb.visible = false
      end
    end
  end
  if not items or not items.alive then
    return
  end

  local tut = (game.tutorial and game.tutorial()) or (s and s.cached) or {}
  local primaryList, bonusList = {}, {}
  for _, obj in ipairs(tut.objectives or {}) do
    if obj.status ~= "hidden" and ((obj.title and obj.title ~= "") or (obj.description and obj.description ~= "")) then
      if obj.bonus then
        bonusList[#bonusList + 1] = obj
      else
        primaryList[#primaryList + 1] = obj
      end
    end
  end
  local function byOrd(a, b)
    return (tonumber(a.ordinal) or 999) < (tonumber(b.ordinal) or 999)
  end
  table.sort(primaryList, byOrd)
  table.sort(bonusList, byOrd)

  ds.rows = {}
  local curY = 0
  local nextDepth = 10

  local function refreshSelectionVisuals()
    for _, r in ipairs(ds.rows) do
      if r.bg and r.bg.alive then
        local lbl = (ds.selected and ds.selected.id == r.obj.id) and "_selected"
          or (r.over and "_over" or "_normal")
        r.bg:gotoAndStop(lbl)
      end
    end
  end

  local function selectRowObj(obj)
    ds.selected = obj
    refreshSelectionVisuals()
    updateDialogDetail(ds, obj)
  end

  local function addGroup(list, isBonus)
    if #list == 0 then
      return
    end
    nextDepth = nextDepth + 1
    local hdr = items:attach("tacticalobjectivesdialog:ObjectiveItemHeading",
      isBonus and "hdrBonus" or "hdrPrimary", nextDepth)
    if hdr then
      hdr.x = 0
      hdr.y = curY
      hdr:gotoAndStop(isBonus and "_bonus" or "_primary")
      local hTitle = isBonus
        and tr({ "GUI:TacticalObjectivesDialogBonusObjectives", "APT:BonusObjectivesTitle" }, "Bonus Objectives")
        or  tr({ "GUI:TacticalObjectivesDialogPrimaryObjectives", "APT:PrimaryObjectivesTitle" }, "Primary Objectives")
      local hCap = isBonus
        and tr({ "GUI:TacticalObjectivesDialogBonusObjectivesCaption" }, "(optional)")
        or  tr({ "GUI:TacticalObjectivesDialogPrimaryObjectivesCaption" }, "(required)")
      setAllDescendantText(atDepth(hdr, 5), hTitle .. "&dropshadow")
      setAllDescendantText(atDepth(hdr, 3), hCap .. "&dropshadow")
      curY = curY + 30
    end

    for _, obj in ipairs(list) do
      nextDepth = nextDepth + 1
      local row = items:attach("tacticalobjectivesdialog:ObjectiveItem", "item_" .. tostring(obj.id), nextDepth)
      if row then
        row.x = 0
        row.y = curY
        curY = curY + 34

        local chk = row:child("checkbox")
        if chk then
          chk:gotoAndStop(isBonus and "_bonus" or "_primary")
        end
        local compIcon = row:child("completedIcon")
        if compIcon then
          compIcon.visible = (obj.status == "completed")
        end
        local failIcon = row:child("failedIcon")
        if failIcon then
          failIcon.visible = (obj.status == "failed")
        end
        local icon = row:child("icon")
        if icon then
          setupObjectiveIconStage(icon, isBonus, obj.ordinal)
        end
        local ordTxt = row:child("ordinalText")
        if ordTxt then
          setAllDescendantText(ordTxt, string.format("%02d", tonumber(obj.ordinal) or 1) .. "&dropshadow")
        end
        local itemTxt = row:child("itemText")
        if itemTxt then
          local tStr = resolveString((obj.title and obj.title ~= "") and obj.title or obj.description)
          setAllDescendantText(itemTxt, tStr .. "&dropshadow")
        end

        local bg = row:child("backgroundClip")
        local rEntry = { clip = row, bg = bg, obj = obj, over = false, lastClickMs = 0 }
        ds.rows[#ds.rows + 1] = rEntry

        local hit = row:child("buttonClip") or row
        hit:on("enter", function()
          rEntry.over = true
          widgets.playSound("Gui_ShellButtonHover", "GuiShellButtonHover")
          refreshSelectionVisuals()
        end)
        hit:on("leave", function()
          rEntry.over = false
          refreshSelectionVisuals()
        end)
        hit:on("click", function()
          widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
          local nowMs = ui.time and ui.time() or 0
          local wasSelected = (ds.selected and ds.selected.id == obj.id)
          selectRowObj(obj)
          if wasSelected and (nowMs - rEntry.lastClickMs) <= 450 then
            local pos = firstLivePosOf(obj)
            if pos then
              objectives.closeDialog()
              game.lookAt(pos.x, pos.y)
              return
            end
          end
          rEntry.lastClickMs = nowMs
        end)
      end
    end
    curY = curY + 6
  end

  addGroup(primaryList, false)
  addGroup(bonusList, true)

  ds.contentH = curY
  ds.scrollY = 0
  local maxScroll = math.max(0, curY - 344)
  if listBox and maxScroll > 0 then
    listBox:on("wheel", function(_, notches)
      local delta = ((tonumber(notches) or 0) > 0) and -34 or 34
      ds.scrollY = math.max(0, math.min(maxScroll, (ds.scrollY or 0) + delta))
      if items.alive then
        items.y = -ds.scrollY
      end
    end)
  end

  local initial = nil
  if ds.wantObjectiveId then
    for _, r in ipairs(ds.rows) do
      if tostring(r.obj.id) == tostring(ds.wantObjectiveId) then
        initial = r.obj
        break
      end
    end
  end
  if not initial and ds.rows[1] then
    for _, r in ipairs(ds.rows) do
      if r.obj.status == "active" then
        initial = r.obj
        break
      end
    end
    initial = initial or ds.rows[1].obj
  end
  selectRowObj(initial)
end

local objectivesDialogController = {
  onShow = function(screen, args)
    if s and s.callbacks and s.callbacks.hideHelp then
      s.callbacks.hideHelp()
    end
    if s then
      s.unreadObjectives = false
    end
    -- Frame 4 (1-indexed) settles dialog at color=ffffffff before _close (frame 12)
    screen:gotoAndStop(4)
    local dialog = screen:child("dialog")

    local pausedHere = false
    if not (game.network and game.network()) and game.paused and not game.paused() then
      game.pause(true)
      pausedHere = true
    end

    dialogState = {
      screen = screen,
      dialog = dialog,
      paused = pausedHere,
      detail = dialog and dialog:child("objectiveDetail") or nil,
      wantObjectiveId = type(args) == "table" and args.selectObjectiveId or nil,
      selected = nil,
      rows = {},
    }

    if dialog then
      dialog.alpha = 1
      stretchDialogDim(dialog)
      local hdrClip = atDepth(dialog, 113)
      if hdrClip then
        setAllDescendantText(hdrClip, tr({ "GUI:TacticalObjectivesDialogTitle", "APT:Objectives" }, "OBJECTIVES") .. "&dropshadow")
      end

      local closeBtn = dialog:child("closeButton")
      if closeBtn then
        widgets.button(closeBtn, tr({ "GUI:TacticalObjectivesDialogClose", "APT:Close" }, "CLOSE"), function()
          objectives.closeDialog()
        end)
      end

      local arrowChk = dialog:child("arrowCheckbox")
      if arrowChk then
        setAllDescendantText(atDepth(arrowChk, 1),
          tr({ "GUI:TacticalObjectivesDialogArrowCheckbox" }, "Show Objective arrows in HUD"))
        local chkStage = arrowChk:child("checkbox")
        local function syncChk()
          if chkStage and chkStage.alive then
            local show = (not s) or (s.showArrows ~= false)
            chkStage:gotoAndStop(show and "_checked" or "_unchecked")
          end
        end
        if chkStage and chkStage:loadMovie("ingamecheckbox") then
          syncChk()
        end
        arrowChk:on("click", function()
          widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
          if s then
            s.showArrows = not (s.showArrows ~= false)
          end
          syncChk()
        end)
      end

      populateObjectivesDialog(dialogState)
    end
  end,

  onHide = function()
    local wasPaused = dialogState and dialogState.paused
    dialogState = nil
    if wasPaused and game.inGame and game.inGame() then
      game.pause(false)
    end
  end,

  onKey = function(_, key, down, repeated)
    if key == "ESC" or key == "ESCAPE" then
      if down and not repeated then
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        objectives.closeDialog()
      end
      return true
    end
    return true
  end,
}

function objectives.isDialogOpen()
  return dialogState ~= nil and ui.screen(OBJECTIVES_DIALOG_SCREEN) ~= nil
end

function objectives.openDialog(selectObjectiveId)
  if objectives.isIntelOpen() then
    objectives.closeIntel()
  end
  if objectives.isDialogOpen() then
    if selectObjectiveId and dialogState then
      dialogState.wantObjectiveId = selectObjectiveId
      for _, r in ipairs(dialogState.rows or {}) do
        if tostring(r.obj.id) == tostring(selectObjectiveId) then
          dialogState.selected = r.obj
          updateDialogDetail(dialogState, r.obj)
          break
        end
      end
    end
    return true
  end
  return ui.show(OBJECTIVES_DIALOG_SCREEN, { selectObjectiveId = selectObjectiveId }, objectivesDialogController) ~= nil
end

function objectives.closeDialog()
  if ui.screen(OBJECTIVES_DIALOG_SCREEN) then
    ui.hide(OBJECTIVES_DIALOG_SCREEN)
  end
  dialogState = nil
end

function objectives.toggleDialog()
  if objectives.isDialogOpen() then
    objectives.closeDialog()
    return false
  end
  return objectives.openDialog()
end

-- --- In-Game Intelligence Database Modal ("inteldatabase") ---------------------------------------

function objectives.isIntelOpen()
  return intelModalState ~= nil and ui.screen(INTEL_DB_SCREEN) ~= nil
end

function objectives.closeIntel()
  local wasPaused = intelModalState and intelModalState.paused
  intelModalState = nil
  if ui.screen(INTEL_DB_SCREEN) then
    ui.hide(INTEL_DB_SCREEN)
  end
  if wasPaused and game.inGame and game.inGame() then
    game.pause(false)
  end
end

function objectives.openIntel(selectEntryId)
  if objectives.isDialogOpen() then
    objectives.closeDialog()
  end
  if s then
    s.unreadIntel = false
  end
  if objectives.isIntelOpen() then
    return true
  end
  local ok, archives = pcall(require, "cnc3.archives")
  if not ok or not archives then
    return false
  end
  if s and s.callbacks and s.callbacks.hideHelp then
    s.callbacks.hideHelp()
  end
  local pausedHere = false
  if not (game.network and game.network()) and game.paused and not game.paused() then
    game.pause(true)
    pausedHere = true
  end
  local cm = game.campaignMission and game.campaignMission() or nil
  local defaultFac = widgets.isKW() and "NOD" or "GDI"
  local fac = (cm and cm.active and cm.faction ~= "" and cm.faction) or (s and s.faction) or defaultFac
  intelModalState = { paused = pausedHere }
  local shown = ui.show(INTEL_DB_SCREEN, {
    inGame = true,
    faction = fac,
    selectEntryId = selectEntryId,
    onBack = function()
      objectives.closeIntel()
    end,
  }, archives)
  if not shown then
    intelModalState = nil
    if pausedHere and game.inGame and game.inGame() then
      game.pause(false)
    end
    return false
  end
  return true
end

function objectives.toggleIntel()
  if objectives.isIntelOpen() then
    objectives.closeIntel()
    return false
  end
  return objectives.openIntel()
end

function objectives.isModalOpen()
  return objectives.isDialogOpen() or objectives.isIntelOpen()
end

function objectives.closeModals()
  if objectives.isDialogOpen() then
    objectives.closeDialog()
  end
  if objectives.isIntelOpen() then
    objectives.closeIntel()
  end
end

-- --- Popups on main.popUpMetaStage (Intro / Completed / New Intel / NotificationPopUp) -----------

local function closeBanner()
  if not s or not s.banner then
    return
  end
  local b = s.banner
  s.banner = nil
  if b.stage and b.stage.alive then
    b.stage:remove()
  end
  if b.kind == "intel" then
    if b.serial and game.ackNewIntelPopup then
      game.ackNewIntelPopup(b.serial)
    end
  elseif b.serial and game.ackTutorialPopup then
    game.ackTutorialPopup(b.serial)
  end
end

local function findOrdinalForObjective(tut, objId)
  for _, o in ipairs((tut and tut.objectives) or {}) do
    if tostring(o.id) == tostring(objId) then
      return o.ordinal
    end
  end
  return nil
end

local function showObjectiveBanner(pop, tut)
  if not s or not s.popUpMeta or not s.popUpMeta.alive then
    if pop.serial and game.ackTutorialPopup then
      game.ackTutorialPopup(pop.serial)
    end
    return
  end
  local isCompleted = (pop.title == "GUI:TACTICALOBJECTIVECOMPLETE")
  local movieName = isCompleted and "tacticalobjectivecompletedpopup" or "tacticalobjectiveintropopup"
  local stage = s.popUpMeta:attach("LoadMovieStage", "cc3ObjBannerStage", BANNER_DEPTH)
  if not stage or not stage:loadMovie(movieName) then
    if stage and stage.alive then
      stage:remove()
    end
    if pop.serial and game.ackTutorialPopup then
      game.ackTutorialPopup(pop.serial)
    end
    return
  end

  s.popUpMeta.visible = true
  local detail = stage:child("detail")
  local ordinal = findOrdinalForObjective(tut, pop.objectiveId) or 1
  local objTitle = resolveString(pop.text)

  if not isCompleted then
    s.unreadObjectives = true
  end

  if detail then
    if isCompleted then
      local frameClip = detail:child("frame")
      if frameClip then
        frameClip:gotoAndPlay(pop.bonus and "_bonus" or "_primary")
      end
      local hdr = tr({ "GUI:TacticalObjectiveComplete", "HUD:BonusObjectiveCompletedNotificationTitle" }, "OBJECTIVE COMPLETE")
      setAllDescendantText(atDepth(detail, 17), hdr .. "&dropshadow")
      setAllDescendantText(atDepth(detail, 19), objTitle .. "&dropshadow")
      setupObjectiveIconStage(detail:child("icon"), pop.bonus == true, ordinal)
    else
      local hdr = pop.bonus
        and tr({ "GUI:NewBonusTacticalObjective", "HUD:NewBonusObjectiveNotificationTitle" }, "NEW BONUS OBJECTIVE")
        or  tr({ "GUI:NewPrimaryTacticalObjective" }, "NEW OBJECTIVE")
      local prompt = tr({ "GUI:TacticalObjectiveIntroPrompt" }, "Click here to view")
      setAllDescendantText(atDepth(detail, 27), hdr .. "&dropshadow")
      setAllDescendantText(atDepth(detail, 23), objTitle .. "&dropshadow")
      setAllDescendantText(atDepth(detail, 21), prompt .. "&dropshadow")
      setupObjectiveIconStage(detail:child("icon"), pop.bonus == true, ordinal)
    end

    local objId = pop.objectiveId
    detail:on("click", function()
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      closeBanner()
      objectives.openDialog(objId)
    end)
  end

  s.banner = { kind = "objective", stage = stage, serial = pop.serial }
  stage:on("frame", function(_, frame)
    if s and s.banner and s.banner.stage == stage and frame >= stage.frames then
      ui.after(0, closeBanner)
    end
  end)
end

local function showNewIntelBanner(serial, entryId)
  if not s or not s.popUpMeta or not s.popUpMeta.alive then
    if game.ackNewIntelPopup then
      game.ackNewIntelPopup(serial)
    end
    return
  end
  local stage = s.popUpMeta:attach("LoadMovieStage", "cc3IntelBannerStage", BANNER_DEPTH)
  if not stage or not stage:loadMovie("tacticalnewintelligencepopup") then
    if stage and stage.alive then
      stage:remove()
    end
    if game.ackNewIntelPopup then
      game.ackNewIntelPopup(serial)
    end
    return
  end

  s.popUpMeta.visible = true
  s.unreadIntel = true

  local panel = stage:child("panel")
  if panel then
    local frameClip = panel:child("frame")
    if frameClip then
      frameClip:gotoAndStop(s.faction or (widgets.isKW() and "NOD" or "GDI"))
    end
    local msg = tr({ "GUI:AcquiredNewIntelligenceNotification", "APT:NewIntelGathered" },
      "You have acquired new intelligence.  Click here to view.")
    setAllDescendantText(atDepth(panel, 7), msg)
    panel:on("click", function()
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      closeBanner()
      objectives.openIntel(entryId)
    end)
  end

  s.banner = { kind = "intel", stage = stage, serial = serial }
  stage:on("frame", function(_, frame)
    if s and s.banner and s.banner.stage == stage and frame >= stage.frames then
      ui.after(0, closeBanner)
    end
  end)
end

local function updateBanners(tut)
  if s.banner then
    if not s.banner.stage or not s.banner.stage.alive then
      closeBanner()
    else
      return
    end
  end
  local popups = tut and tut.popups
  if popups and #popups > 0 then
    showObjectiveBanner(popups[1], tut)
    return
  end
  local intelSerial = tut and tonumber(tut.newIntelPopupSerial) or 0
  if intelSerial > (s.lastIntelSerial or 0) then
    s.lastIntelSerial = intelSerial
    showNewIntelBanner(intelSerial, tut.lastNewIntelEntryId)
  end
end

local function updatePrompt(wantKey)
  if not s or not s.popUpMeta or not s.popUpMeta.alive then
    return
  end
  local want = wantKey or ""
  if want == "" then
    if s.prompt and s.prompt.stage and s.prompt.stage.alive then
      if not s.prompt.closing then
        s.prompt.closing = true
        s.prompt.stage:gotoAndPlay("_close")
      elseif s.prompt.stage.frame >= s.prompt.stage.frames then
        s.prompt.stage:remove()
        s.prompt = nil
      end
    else
      s.prompt = nil
    end
    return
  end

  if s.prompt and (not s.prompt.stage or not s.prompt.stage.alive or s.prompt.closing) then
    if s.prompt.stage and s.prompt.stage.alive then
      s.prompt.stage:remove()
    end
    s.prompt = nil
  end

  if not s.prompt then
    local stage = s.popUpMeta:attach("LoadMovieStage", "cc3PromptStage", PROMPT_DEPTH)
    if not stage or not stage:loadMovie("notificationpopup") then
      if stage and stage.alive then
        stage:remove()
      end
      return
    end
    stage.enabled = false
    s.popUpMeta.visible = true
    s.prompt = { stage = stage, key = nil, closing = false, adjusted = false }
  end

  local p = s.prompt
  -- Frame 6 (1-indexed) in CC3 notificationpopup.apt is full-opacity settled frame right before _close
  if not p.closing and p.stage.frame >= 6 then
    p.stage:gotoAndStop(6)
  end

  local box = atDepth(p.stage, 1)
  local field = box and box:find("message.field")
  local bg = box and box:child("background")
  if p.key ~= want then
    p.key = want
    p.adjusted = false
    local resolved = resolveString(want)
    p.resolved = resolved
    if field and field.kind == "text" then
      field.text = resolved
    end
    if bg then
      local estLines = math.max(1, math.ceil(#resolved / 58))
      bg.scaleY = math.max(0.305, (estLines * 18 + 12) / 100.0)
    end
    p.stage:gotoAndPlay(1)
  elseif not p.adjusted and field and field.textHeight and field.textHeight > 0 then
    p.adjusted = true
    if bg then
      bg.scaleY = math.max(0.305, (field.textHeight + 12) / 100.0)
    end
  end
end

-- --- World & Off-Screen Objective Indicators + Radar Objective Markers ---------------------------

local function clearIndicators()
  if not s then
    return
  end
  for _, entry in pairs(s.indicators or {}) do
    if entry.onClip and entry.onClip.alive then
      entry.onClip:remove()
    end
    if entry.offClip and entry.offClip.alive then
      entry.offClip:remove()
    end
    if entry.radarClip and entry.radarClip.alive then
      entry.radarClip:remove()
    end
  end
  s.indicators = {}
end

local function updateIndicators(tut)
  if not s then
    return
  end
  local showHudArrows = (s.showArrows ~= false)
  local indStage = s.indStage
  local wpContainer = indStage and indStage.alive and (indStage:child("wp") or indStage) or nil
  local offContainer = indStage and indStage.alive and (indStage:child("offScreen") or indStage) or nil
  local radarObjStage = s.radarObjStage
  local radarSurf = s.radarSurface

  local w, h = ui.viewport()
  local scale = math.min(w / STAGE_W, h / STAGE_H)
  if scale <= 0 then
    scale = 1
  end
  local sidebarPx = math.floor(SIDEBAR_STAGE_W * scale)
  local viewMaxX = math.max(100, w - sidebarPx)

  if offContainer and indStage and offContainer ~= indStage then
    local ocx, ocy = windowToLocal(indStage, viewMaxX * 0.5, h * 0.5)
    offContainer.x, offContainer.y = ocx, ocy
  end

  local rx0, ry0, rx1, ry1 = nil, nil, nil, nil
  if radarSurf and radarSurf.alive and isVisibleChain(radarSurf) then
    rx0, ry0, rx1, ry1 = radarSurf:bounds()
  end
  local radarReady = (radarObjStage and radarObjStage.alive and rx0 and rx1 and rx1 > rx0 and ry1 > ry0 and game.worldToRadar ~= nil)

  local seen = {}
  local anyHudArrow = false
  local anyRadarPin = false
  local list = perPlace(tut and tut.objectives)

  for i, obj in ipairs(list) do
    if obj.status == "active" and obj.hasPos and obj.x and obj.y then
      seen[obj.id] = true
      local entry = s.indicators[obj.id]
      if not entry then
        entry = { id = obj.id, depth = 100 + i * 2 }
        s.indicators[obj.id] = entry
      end
      entry.data = obj
      local stateLbl = obj.bonus and "_bonus" or "_primary"
      local ordText = tostring(obj.ordinal or i)

      if showHudArrows and wpContainer and offContainer then
        local wx, wy = game.toScreen(obj.x, obj.y, obj.topZ or obj.z)
        local inView = (wx ~= nil and wy ~= nil and wx >= 24 and wx <= (viewMaxX - 24) and wy >= 32 and wy <= (h - 32))

        if inView then
          anyHudArrow = true
          if entry.offClip and entry.offClip.alive then
            entry.offClip.visible = false
          end
          if not (entry.onClip and entry.onClip.alive) then
            entry.onClip = wpContainer:attach("tacticalhudobjectiveindicatorstage:WaypointIndicator",
              "wp_" .. tostring(obj.id), entry.depth)
            if entry.onClip then
              entry.onClip:on("click", function()
                if entry.data and entry.data.hasPos then
                  game.lookAt(entry.data.x, entry.data.y)
                end
              end)
            end
          end
          local on = entry.onClip
          if on and on.alive then
            on.visible = true
            local arrow = on:child("arrow")
            if arrow then
              arrow:gotoAndStop(stateLbl)
            end
            setAllDescendantText(atDepth(on, 5), ordText)
            local lx, ly = windowToLocal(wpContainer, wx, wy)
            on.x, on.y = lx, ly
          end
        else
          anyHudArrow = true
          if entry.onClip and entry.onClip.alive then
            entry.onClip.visible = false
          end
          if not (entry.offClip and entry.offClip.alive) then
            entry.offClip = offContainer:attach("tacticalhudobjectiveindicatorstage:OffScreenIndicator",
              "off_" .. tostring(obj.id), entry.depth + 1)
            if entry.offClip then
              entry.offClip:on("click", function()
                if entry.data and entry.data.hasPos then
                  game.lookAt(entry.data.x, entry.data.y)
                end
              end)
            end
          end
          local off = entry.offClip
          if off and off.alive then
            off.visible = true
            off:gotoAndStop(stateLbl)
            local arrow = off:child("arrow")
            if arrow then
              arrow:gotoAndStop(stateLbl)
            end
            local ordClip = off:child("ordinal")
            if ordClip then
              setAllDescendantText(ordClip, ordText)
            end
            local cx, cy = viewMaxX * 0.5, h * 0.5
            local dx, dy
            if wx and wy then
              dx, dy = wx - cx, wy - cy
            else
              local cw = game.pick(cx, cy)
              if type(cw) == "table" and cw.x and cw.y then
                dx, dy = obj.x - cw.x, -(obj.y - cw.y)
              else
                dx, dy = 1, 0
              end
            end
            local deg = math.atan(dy, dx) * (180 / math.pi)
            off.x, off.y = 0, 0
            off.rotation = deg
            if ordClip then
              ordClip.rotation = -deg
            end
          end
        end
      else
        if entry.onClip and entry.onClip.alive then entry.onClip.visible = false end
        if entry.offClip and entry.offClip.alive then entry.offClip.visible = false end
      end

      -- Radar ObjectiveIndicator (export 33 in TacticalHUDRadar.apt)
      if radarReady then
        local rwx, rwy = game.worldToRadar(obj.x, obj.y, rx0, ry0, rx1, ry1)
        if rwx and rwy then
          anyRadarPin = true
          if not (entry.radarClip and entry.radarClip.alive) then
            entry.radarClip = radarObjStage:attach("tacticalhudradar:ObjectiveIndicator",
              "rad_" .. tostring(obj.id), entry.depth)
            if entry.radarClip then
              entry.radarClip:on("click", function()
                if entry.data and entry.data.hasPos then
                  game.lookAt(entry.data.x, entry.data.y)
                end
              end)
            end
          end
          local rc = entry.radarClip
          if rc and rc.alive then
            rc.visible = true
            rc:gotoAndStop(stateLbl)
            setAllDescendantText(atDepth(rc, 3), ordText)
            local rlx, rly = windowToLocal(radarObjStage, rwx, rwy)
            rc.x, rc.y = rlx, rly
          end
        elseif entry.radarClip and entry.radarClip.alive then
          entry.radarClip.visible = false
        end
      elseif entry.radarClip and entry.radarClip.alive then
        entry.radarClip.visible = false
      end
    end
  end

  for id, entry in pairs(s.indicators) do
    if not seen[id] then
      if entry.onClip and entry.onClip.alive then entry.onClip:remove() end
      if entry.offClip and entry.offClip.alive then entry.offClip:remove() end
      if entry.radarClip and entry.radarClip.alive then entry.radarClip:remove() end
      s.indicators[id] = nil
    end
  end

  if indStage and indStage.alive then
    indStage.visible = anyHudArrow
  end
  if radarObjStage and radarObjStage.alive then
    radarObjStage.visible = anyRadarPin
  end
end

-- --- 9-Slice HUD Gadget Flashing (`main.gadgetFlashStage` -> `gadgetflashstage:GadgetFlash`) -----

local function resolveFixedElement(elemLower)
  if not s or not s.screen or not s.screen.alive then
    return nil
  end
  local cb = s.callbacks or {}
  local clean = elemLower:gsub("_", "")
  if clean == "selectionrefinementtab" then
    return cb.tab and cb.tab(0) or nil
  elseif clean == "mainstructuretab" or clean == "mainstructurestab" then
    return cb.tab and cb.tab(1) or nil
  elseif clean == "otherstructuretab" or clean == "otherstructurestab" then
    return cb.tab and cb.tab(2) or nil
  elseif clean == "infantrytab" then
    return cb.tab and cb.tab(3) or nil
  elseif clean == "vehicletab" then
    return cb.tab and cb.tab(4) or nil
  elseif clean == "aircrafttab" then
    return cb.tab and cb.tab(5) or nil
  elseif clean == "sellbutton" then
    return cb.modeButton and cb.modeButton("sellButton") or nil
  elseif clean == "repairbutton" or clean == "togglerepairbutton" then
    return cb.modeButton and cb.modeButton("repairButton") or nil
  elseif clean == "powerbutton" or clean == "togglepowerbutton" then
    return cb.modeButton and cb.modeButton("powerButton") or nil
  elseif clean == "objectivesbutton" then
    return cb.modeButton and cb.modeButton("objectivesButton") or nil
  elseif clean == "inteldbbutton" then
    return cb.modeButton and cb.modeButton("intelDBButton") or nil
  elseif clean == "energymeter" then
    return s.screen:find("main.energyMeter")
  elseif clean == "radar" then
    if s.radarSurface and isVisibleChain(s.radarSurface) then
      return s.radarSurface
    end
    return s.screen:find("main.radar")
  elseif clean == "attackmovebutton" then
    return cb.commonButton and cb.commonButton("attackMoveButton") or nil
  elseif clean == "forceattackbutton" then
    return cb.commonButton and cb.commonButton("forceAttackButton") or nil
  elseif clean == "forcemovebutton" then
    return cb.commonButton and cb.commonButton("forceMoveButton") or nil
  elseif clean == "reversemovebutton" then
    return cb.commonButton and cb.commonButton("reverseMoveButton") or nil
  elseif clean == "planningmodebutton" then
    return cb.commonButton and cb.commonButton("planningModeButton") or nil
  elseif clean == "waypointmodebutton" then
    return cb.commonButton and cb.commonButton("waypointModeButton") or nil
  elseif clean == "aggressivestancebutton" then
    return cb.commonButton and cb.commonButton("aggressiveStanceButton") or nil
  elseif clean == "guardstancebutton" then
    return cb.commonButton and cb.commonButton("guardStanceButton") or nil
  elseif clean == "holdgroundstancebutton" then
    return cb.commonButton and cb.commonButton("holdGroundStanceButton") or nil
  elseif clean == "holdfirestancebutton" then
    return cb.commonButton and cb.commonButton("holdFireStanceButton") or nil
  end
  return nil
end

local function positionGadgetFlash(flashClip, stage, targetClip)
  if not targetClip or not isVisibleChain(targetClip) then
    flashClip.visible = false
    return
  end
  local wx0, wy0, wx1, wy1 = targetClip:bounds()
  if not wx0 or wx1 <= wx0 or wy1 <= wy0 then
    flashClip.visible = false
    return
  end
  local x0, y0 = windowToLocal(stage, wx0, wy0)
  local x1, y1 = windowToLocal(stage, wx1, wy1)
  local w, h = x1 - x0, y1 - y0
  if w <= 1 or h <= 1 then
    flashClip.visible = false
    return
  end

  -- CC3 gadgetflashstage.apt char 20 names its 9-slice sprite "box" (RA3 named it "boxMC")
  local box = flashClip:child("box") or flashClip:child("boxMC")
  if not box then
    flashClip.visible = false
    return
  end

  local inner, outer = 9, 14
  local minDim = math.min(w, h)
  if minDim < 18 then
    inner = 0.5 * minDim
    outer = 14 * inner / 9
  end
  local corner = outer + inner
  local midW = math.max(0, w - 2 * inner)
  local midH = math.max(0, h - 2 * inner)

  flashClip.visible = true
  flashClip.enabled = false
  flashClip.x = x0
  flashClip.y = y0

  local function placeSlice(name, sx, sy, sw, sh)
    local c = box:child(name)
    if c then
      c.x, c.y = sx, sy
      c.scaleX = sw / FLASH_SLICE
      c.scaleY = sh / FLASH_SLICE
    end
  end

  placeSlice("tl", -outer, -outer, corner, corner)
  placeSlice("top", inner, -outer, midW, corner)
  placeSlice("tr", w - inner, -outer, corner, corner)
  placeSlice("left", -outer, inner, corner, midH)
  placeSlice("right", w - inner, inner, corner, midH)
  placeSlice("bl", -outer, h - inner, corner, corner)
  placeSlice("bottom", inner, h - inner, midW, corner)
  placeSlice("br", w - inner, h - inner, corner, corner)
end

local function clearFlashes()
  if not s then
    return
  end
  for _, f in pairs(s.flashes or {}) do
    if f.clip and f.clip.alive then
      f.clip:remove()
    end
  end
  s.flashes = {}
  if s.flashStage and s.flashStage.alive then
    s.flashStage.visible = false
  end
end

local function updateFlashes(flashes)
  if not s or not s.flashStage or not s.flashStage.alive then
    return
  end
  local cb = s.callbacks or {}
  local targets = {}
  if flashes then
    for elem in pairs(flashes.elements or {}) do
      local el = string.lower(tostring(elem))
      targets["elem:" .. el] = function() return resolveFixedElement(el) end
    end
    for bld in pairs(flashes.builds or {}) do
      local nb = normName(bld)
      targets["build:" .. nb] = function()
        return cb.buildButton and cb.buildButton(nb) or nil
      end
    end
    for pw in pairs(flashes.powers or {}) do
      local np = normName(pw)
      targets["power:" .. np] = function()
        return cb.powerButton and cb.powerButton(np) or nil
      end
    end
    for idx, ab in ipairs(flashes.abilities or {}) do
      targets["ab:" .. tostring(idx) .. ":" .. tostring(ab.command)] = function()
        return cb.abilityButton and cb.abilityButton(ab) or nil
      end
    end
  end

  local anyVisible = false
  for key, getter in pairs(targets) do
    local entry = s.flashes[key]
    if not entry or not entry.clip or not entry.clip.alive then
      s.flashNextDepth = (s.flashNextDepth or 10) + 1
      local clip = s.flashStage:attach("gadgetflashstage:GadgetFlash", "gf_" .. tostring(s.flashNextDepth),
        s.flashNextDepth)
      if clip then
        clip.enabled = false
        entry = { clip = clip }
        s.flashes[key] = entry
      end
    end
    if entry and entry.clip and entry.clip.alive then
      if not entry.clip.playing or entry.clip.frame >= entry.clip.frames then
        entry.clip:gotoAndPlay(1)
      end
      positionGadgetFlash(entry.clip, s.flashStage, getter())
      if entry.clip.visible then
        anyVisible = true
      end
    end
  end

  for key, entry in pairs(s.flashes) do
    if not targets[key] then
      if entry.clip and entry.clip.alive then
        entry.clip:remove()
      end
      s.flashes[key] = nil
    end
  end

  s.flashStage.visible = anyVisible
end

-- --- Presentation: Subtitles, Counters, Letterbox, Black Fade, InputShield, Radar PIP Video ------

local MAIN_NON_RADAR_CHILDREN = {
  "selectionDetails",
  "sidebarFrame",
  "mainCommandBar",
  "resourceDisplay",
  "energyMeter",
  "energyMeterHelpSite",
  "commandModeBar",
  "commonCommandBar",
  "specialPowerTimerDisplay",
  "playerPowersBar",
  "helpBox",
}

local function updatePresentation(tut)
  if not s or not s.screen or not s.screen.alive then
    return
  end
  local screen = s.screen
  local modalOpen = objectives.isModalOpen()
    or ui.screen("tacticalpausedialog") ~= nil
    or ui.screen("tacticalplayerstatusdialog") ~= nil
    or ui.screen("options") ~= nil

  -- 1. Subtitles (`subtitlePanelSurface` at root depth 69, 540x100 at 242, 628)
  local subSurf = s.subtitleSurface
  if subSurf and subSurf.alive then
    local lines = tut and tut.subtitleLines
    local hasSub = (not modalOpen) and tut ~= nil
      and ((lines and #lines > 0) or (tut.subtitle and tut.subtitle ~= ""))
    if hasSub then
      local w, h = ui.viewport()
      local sc = math.min(w / STAGE_W, h / STAGE_H)
      local extraBottom = (sc > 0) and ((h - STAGE_H * sc) * 0.5 / sc) or 0
      subSurf.x = 242
      subSurf.y = 628 + extraBottom
      subSurf.visible = true
    else
      subSurf.visible = false
    end
  end

  -- 2. Countdown timers & script counters (`main.timerSurface` at 10, 703)
  if s.timerSurface and s.timerSurface.alive then
    s.timerSurface.visible = (not modalOpen) and (tut ~= nil)
  end

  -- 3. Black fade overlay (`FADE_OUT_TO_BLACK` / `FADE_IN_FROM_BLACK`)
  if s.fadeOverlay and s.fadeOverlay.alive then
    local alpha = (tut and tonumber(tut.fadeAlpha)) or 0
    if alpha > 0.002 then
      coverStageViewport(s.fadeOverlay, 100, 100)
      s.fadeOverlay.alpha = math.max(0, math.min(1, alpha))
      s.fadeOverlay.visible = true
    else
      s.fadeOverlay.visible = false
    end
  end

  -- 4. Input shield (`DISABLE_INPUT` / `ENABLE_INPUT`)
  if s.inputShield and s.inputShield.alive then
    local blocked = (tut ~= nil and tut.inputDisabled == true)
    if blocked ~= s.shieldOn then
      s.shieldOn = blocked
      if blocked then
        coverStageViewport(s.inputShield, 100, 100)
        s.inputShield.alpha = 0.001
      end
      s.inputShield.visible = blocked
      s.inputShield.enabled = blocked
    end
  end

  -- 5. Letterbox (`CAMERA_LETTERBOX_BEGIN` / `_WITH_RADAR` / `_END`)
  local inLetterbox = (tut ~= nil and tut.letterbox == true)
  local lb = s.letterBox
  if lb and lb.alive then
    if inLetterbox ~= s.letterboxOn then
      s.letterboxOn = inLetterbox
      if inLetterbox then
        coverStageViewport(lb, STAGE_W, STAGE_H)
        lb.visible = true
        lb:gotoAndPlay("_fadeIn")
      else
        lb:gotoAndPlay("_fadeOut")
      end
    end
    if lb.visible then
      coverStageViewport(lb, STAGE_W, STAGE_H)
      if inLetterbox and lb.frame >= 13 then
        lb:gotoAndStop(13)
      elseif not inLetterbox and (lb.frame >= lb.frames or lb.frame <= 2) then
        lb.visible = false
      end
    end
  end

  -- 6. Radar PIP movie (`MOVIE_PLAY_RADAR`)
  local playingRadarMovie = (tut ~= nil and tut.radarMoviePlaying == true)
  if s.radarMovieSurface and s.radarMovieSurface.alive and playingRadarMovie ~= s.radarMovieOn then
    s.radarMovieOn = playingRadarMovie
    if playingRadarMovie then
      s.radarMovieSurface.surface = "movie"
      s.radarMovieSurface.visible = true
    else
      s.radarMovieSurface.visible = false
      s.radarMovieSurface.surface = nil
    end
  end

  -- 7. HIDE_UI / SHOW_UI & letterbox HUD visibility (preserving `main.radar` when `letterboxRadar` or PIP movie plays)
  local uiHidden = (tut ~= nil) and (tut.uiHidden == true or (inLetterbox and tut.uiShown ~= true))
  local keepRadar = (tut ~= nil) and ((inLetterbox and tut.letterboxRadar == true) or playingRadarMovie)
  local main = screen:child("main")
  if main and main.alive then
    if uiHidden and not keepRadar then
      main.visible = false
      if s.radarOnlyMode then
        s.radarOnlyMode = false
        for _, nm in ipairs(MAIN_NON_RADAR_CHILDREN) do
          local c = main:child(nm)
          if c and s.savedVis[nm] ~= nil then
            c.visible = s.savedVis[nm]
          end
        end
        s.savedVis = {}
      end
    elseif uiHidden and keepRadar then
      main.visible = true
      if not s.radarOnlyMode then
        s.radarOnlyMode = true
        s.savedVis = {}
        for _, nm in ipairs(MAIN_NON_RADAR_CHILDREN) do
          local c = main:child(nm)
          if c then
            s.savedVis[nm] = c.visible
            c.visible = false
          end
        end
      end
    else
      main.visible = true
      if s.radarOnlyMode then
        s.radarOnlyMode = false
        for _, nm in ipairs(MAIN_NON_RADAR_CHILDREN) do
          local c = main:child(nm)
          if c and s.savedVis[nm] ~= nil then
            c.visible = s.savedVis[nm]
          end
        end
        s.savedVis = {}
      end
    end
  end
end

-- --- Queue Tab Switch (`SWITCH_TO_PRODUCTION_QUEUE_TAB`) & UI Propositions -----------------------

local function updateQueueRequestsAndPropositions(tut)
  if not s or not tut then
    return
  end
  local cb = s.callbacks or {}

  local reqSerial = tonumber(tut.requestedQueueTabSerial) or 0
  if reqSerial > (s.lastQueueTabSerial or 0) then
    s.lastQueueTabSerial = reqSerial
    if tut.requestedQueueTab and tut.requestedQueueTab ~= "" and cb.selectQueue then
      cb.selectQueue(tut.requestedQueueTab)
    end
  end

  if tut.active and game.setTutorialProposition then
    local selTab = cb.selectedTab and cb.selectedTab() or nil
    local props = {
      SelectionRefinementPageIsOpen = (selTab == 0),
      MainStructureBuildPageIsOpen  = (selTab == 1),
      OtherStructureBuildPageIsOpen = (selTab == 2),
      InfantryBuildPageIsOpen       = (selTab == 3),
      VehicleBuildPageIsOpen        = (selTab == 4),
      AircraftBuildPageIsOpen       = (selTab == 5),
      PlacingAStructure             = (cb.isPlacing and cb.isPlacing() == true) or false,
      ObjectivesDialogIsOpen        = objectives.isDialogOpen(),
      IntelDBIsOpen                 = objectives.isIntelOpen(),
    }
    for name, val in pairs(props) do
      if s.props[name] ~= val then
        s.props[name] = val
        game.setTutorialProposition(name, val)
      end
    end
  end
end

-- --- Lifecycle & Keyboard Hooks ------------------------------------------------------------------

function objectives.attach(screen, radarStage, radarPanel, radarSurface, skinFn, baseFaction, callbacks)
  objectives.detach()
  if not screen or not screen.alive then
    return false
  end

  local indStage = screen:find("main.objectiveIndicatorStage")
  if indStage then
    indStage:loadMovie("tacticalhudobjectiveindicatorstage")
    indStage.visible = false
  end

  local flashStage = screen:find("main.gadgetFlashStage")
  if flashStage then
    flashStage:loadMovie("gadgetflashstage")
    flashStage.enabled = false
    flashStage.visible = false
  end

  local subSurf = screen:child("subtitlePanelSurface")
  if subSurf then
    subSurf.enabled = false
    subSurf.imageFits = true
    subSurf.surface = "subtitles"
    subSurf.visible = false
  end

  local timerSurf = screen:find("main.timerSurface")
  if timerSurf then
    timerSurf.enabled = false
    timerSurf.surface = "counters"
    timerSurf.visible = false
  end

  local letterBox = screen:child("letterBoxLayer")
  if letterBox then
    letterBox.enabled = false
    letterBox.visible = false
  end

  local shield = screen:child("inputShield")
  if shield then
    shield.visible = false
    shield.enabled = false
    shield:on("press", function() end)
    shield:on("click", function() end)
    shield:on("rightClick", function() end)
    shield:on("wheel", function() end)
  end

  local fadeOverlay = widgets.rect(screen, 0, 0, 100, 100, 0x000000, 1.0, 62, "cc3FadeOverlay")
  if fadeOverlay then
    fadeOverlay.enabled = false
    fadeOverlay.visible = false
  end

  local radarMovieSurf = radarStage and radarStage:child("movieSurface") or nil
  if radarMovieSurf then
    radarMovieSurf.enabled = false
    radarMovieSurf.visible = false
  end

  local radarObjStage = radarPanel and radarPanel:child("objectiveStage") or nil
  if radarObjStage then
    radarObjStage.visible = false
  end

  local initTut = game.tutorial and game.tutorial() or nil

  s = {
    screen = screen,
    faction = baseFaction or (widgets.isKW() and "NOD" or "GDI"),
    skin = skinFn,
    callbacks = callbacks or {},
    indStage = indStage,
    popUpMeta = screen:find("main.popUpMetaStage"),
    flashStage = flashStage,
    subtitleSurface = subSurf,
    timerSurface = timerSurf,
    letterBox = letterBox,
    inputShield = shield,
    fadeOverlay = fadeOverlay,
    radarMovieSurface = radarMovieSurf,
    radarObjStage = radarObjStage,
    radarSurface = radarSurface,
    banner = nil,
    prompt = nil,
    indicators = {},
    flashes = {},
    props = {},
    savedVis = {},
    cached = initTut,
    showArrows = true,
    unreadObjectives = false,
    unreadIntel = false,
    letterboxOn = false,
    shieldOn = false,
    radarMovieOn = false,
    radarOnlyMode = false,
    lastQueueTabSerial = (initTut and tonumber(initTut.requestedQueueTabSerial)) or 0,
    lastIntelSerial = (initTut and tonumber(initTut.newIntelPopupSerial)) or 0,
  }
  return true
end

function objectives.update(ms)
  if not s or not s.screen or not s.screen.alive then
    return
  end
  local tut = game.tutorial and game.tutorial() or nil
  s.cached = tut

  updatePresentation(tut)

  if not tut or not tut.active then
    local caption = tut and tut.caption or ""
    if s.prompt or caption ~= "" then
      updatePrompt(caption)
    end
    if s.banner then
      closeBanner()
    end
    if next(s.indicators) then
      clearIndicators()
    end
    if next(s.flashes) then
      clearFlashes()
    end
    return
  end

  local prompt = (tut.tutorialText and tut.tutorialText ~= "") and tut.tutorialText or (tut.caption or "")
  updatePrompt(prompt)
  updateBanners(tut)
  updateIndicators(tut)
  updateFlashes(tut.flashes)
  updateQueueRequestsAndPropositions(tut)
end

function objectives.onKey(key, down, repeated, slot)
  if objectives.isModalOpen() then
    return true
  end
  local tut = objectives.activeState()
  if not tut or not tut.active then
    return false
  end
  -- Always allow ESC / OpenPauseScreen so the player can pause or quit even during cutscenes
  if key == "ESC" or key == "ESCAPE" or slot == "OpenPauseScreen" then
    return false
  end
  if tut.inputDisabled then
    return true
  end
  if slot and objectives.isHotKeySlotDisabled(slot) then
    return true
  end
  if down and not repeated and slot then
    if slot:match("^CreateGroup%d$") or slot:match("^AddToGroup%d$") then
      if #(game.selection() or {}) > 0 and game.triggerTutorialEvent then
        game.triggerTutorialEvent("CONTROL_GROUP_CREATED")
      end
    end
  end
  return false
end

function objectives.detach()
  objectives.closeModals()
  if s then
    closeBanner()
    if s.prompt and s.prompt.stage and s.prompt.stage.alive then
      s.prompt.stage:remove()
    end
    if s.subtitleSurface and s.subtitleSurface.alive then
      s.subtitleSurface.visible = false
      s.subtitleSurface.surface = nil
    end
    if s.timerSurface and s.timerSurface.alive then
      s.timerSurface.visible = false
      s.timerSurface.surface = nil
    end
    if s.radarMovieSurface and s.radarMovieSurface.alive then
      s.radarMovieSurface.visible = false
      s.radarMovieSurface.surface = nil
    end
    if s.fadeOverlay and s.fadeOverlay.alive then
      s.fadeOverlay:remove()
    end
    clearIndicators()
    clearFlashes()
  end
  s = nil
end

-- --- Introspection helpers for automated tests ---------------------------------------------------

function objectives.banner()
  return s and s.banner and s.banner.stage or nil
end

function objectives.promptStage()
  return s and s.prompt and s.prompt.stage or nil
end

function objectives.indicator(id)
  return s and s.indicators and s.indicators[id] or nil
end

function objectives.dialogState()
  return dialogState
end

return objectives
