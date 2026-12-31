-- hud/tutorial.lua -- CustomSageEngine (Tutorial Module): in-game tutorial UI on TacticalHUD:
--   - NotificationPopUp (main.popUpMetaStage)        DISPLAY_TUTORIAL_TEXT / HIDE_TUTORIAL_TEXT
--   - ig_InfoBox (drawableOverlayStage)              NAMED_SHOW_INFOBOX / NAMED_REMOVE_INFOBOX
--   - igm_GadgetFlashStage (gadgetFlashStage)        9-slice pulsing GadgetFlash on HUD elements & command buttons
--   - TacticalHUDCoOpAIOrderPanel                    Lesson 6 Co-Commander order buttons
--   - letterBoxLayer, fadeSurface, inputShield       CAMERA_LETTERBOX_*, FADE_*, DISABLE_INPUT, HIDE_UI / SHOW_UI
--   - radar movie surface                            MOVIE_PLAY_RADAR ("S00TH01")
--   - UI propositions & player script events         UI_STATE_PROPOSITION_STATE, PLAYER_TRIGGERED_SCRIPT_EVENT.

local ui = require("ui")
local commandbar = require("hud.commandbar")
local selection = require("hud.selection")
local powers = require("hud.powers")
local experience = require("hud.experience")
local techstore = require("hud.techstore")
local commandmodebar = require("hud.commandmodebar")
local radar = require("hud.radar")
local aim = require("hud.aim")
local helpbox = require("hud.helpbox")

local tutorial = {}

local PROMPT_DEPTH = 100
local SUBTITLE_DEPTH = 920
local SUBTITLE_COLOR = 0xFFCC00
local INFOBOX_BASE_DEPTH = 300
local FLASH_SLICE = 23

-- UIMouseHUDElementHotKeyGate (Data/UI/Mouse/Settings.xml)
local SLOT_TO_ELEMENT = {
  SellMode = "sellbutton",
  ToggleRepairMode = "repairbutton",
  SideBarSelectionRefinementPage = "selectionrefinementtab",
  SideBarMainStructurePage = "mainstructurestab",
  SideBarOtherStructurePage = "otherstructurestab",
  SideBarInfantryPage = "infantrytab",
  SideBarVehiclePage = "vehicletab",
  SideBarAircraftPage = "aircrafttab",
  SideBarWatercraftPage = "watercrafttab",
  AttackMove = "attackmovebutton",
  ForceAttack = "forceattackbutton",
  ForceMove = "forcemovebutton",
  ReverseMove = "reversemovebutton",
  Stop = "stopbutton",
  PlanningMode = "planningmodebutton",
  WaypointMode = "waypointmodebutton",
  StanceAggressive = "aggressivestancebutton",
  StanceGuard = "guardstancebutton",
  StanceHoldFire = "holdfirestancebutton",
  StanceHoldPosition = "holdgroundstancebutton",
  OpenPlayerTechStore = "openplayertechstorebutton",
  OpenAdvancedCommands = "openadvancedcommandsbutton",
}

local COOP_BUTTONS = {
  { order = "normal", holder = "normalButton", export = "NormalButton", element = "coopainormalorderbutton",
    title = "NAME:CoOpAINormalButton", desc = "DESC:CoOpAINormalButton" },
  { order = "assault", holder = "assaultButton", export = "AssaultButton", element = "coopaiaassaultorderbutton",
    altElement = "coopaiassaultorderbutton", title = "NAME:CoOpAIAssaultButton", desc = "DESC:CoOpAIAssaultButton",
    aimMode = "coopAssault" },
  { order = "holdObject", holder = "holdObjectButton", export = "HoldObjectButton", element = "coopaiholdobjectorderbutton",
    title = "NAME:CoOpAIHoldObjectButton", desc = "DESC:CoOpAIHoldObjectButton", aimMode = "coopHoldObject" },
  { order = "holdPosition", holder = "holdPositionButton", export = "HoldPositionButton", element = "coopaiholdpositionorderbutton",
    title = "NAME:CoOpAIHoldPositionButton", desc = "DESC:CoOpAIHoldPositionButton", aimMode = "coopHoldPosition" },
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

local function resolveString(keyOrText)
  if not keyOrText or keyOrText == "" then
    return ""
  end
  local clean = keyOrText:gsub("^%$", "")
  local found = ui.string(clean)
  if found then
    return found
  end
  if clean:match("^[%w_]+:[%S]+$") then
    return ""
  end
  return keyOrText
end

local function normName(name)
  if not name then
    return ""
  end
  local low = string.lower(name)
  if low:sub(1, 4) == "ra3_" then
    low = low:sub(5)
  end
  return low
end

local function coverViewport(obj)
  if not obj or not obj.alive then
    return
  end
  local w, h = ui.viewport()
  local scale = math.min(w / 1365, h / 768)
  if scale <= 0 then
    return
  end
  obj.x = -(w - 1365 * scale) * 0.5 / scale - 4
  obj.y = -(h - 768 * scale) * 0.5 / scale - 4
  obj.scaleX = (w / scale + 8) / 100
  obj.scaleY = (h / scale + 8) / 100
end

local function coverStageViewport(obj, baseW, baseH)
  if not obj or not obj.alive then
    return
  end
  local w, h = ui.viewport()
  local scale = math.min(w / 1365, h / 768)
  if scale <= 0 then
    return
  end
  obj.x = -(w - 1365 * scale) * 0.5 / scale - 2
  obj.y = -(h - 768 * scale) * 0.5 / scale - 2
  obj.scaleX = (w / scale + 4) / (baseW or 1365)
  obj.scaleY = (h / scale + 4) / (baseH or 768)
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
  local scale = math.min(w / 1365, h / 768)
  if scale <= 0 then
    scale = 1
  end
  local sx = (wx - (w - 1365 * scale) * 0.5) / scale
  local sy = (wy - (h - 768 * scale) * 0.5) / scale
  local ox, oy = 0, 0
  local cur = clip
  while cur and cur.parent do
    ox = ox + cur.x
    oy = oy + cur.y
    cur = cur.parent
  end
  return sx - ox, sy - oy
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

-- --- Disable checks (used by commandbar, selection, powers, commandmodebar, experience, tactical) -------------------

function tutorial.activeState()
  return s and s.cached or (game.tutorial and game.tutorial()) or nil
end

function tutorial.isElementDisabled(elementId)
  local tut = tutorial.activeState()
  if not tut or not tut.active or not tut.disabled or not elementId then
    return false
  end
  return tut.disabled.elements[string.lower(elementId)] == true
end

function tutorial.isBuildDisabled(templateName)
  local tut = tutorial.activeState()
  if not tut or not tut.active or not tut.disabled or not templateName then
    return false
  end
  return tut.disabled.builds[normName(templateName)] == true
end

function tutorial.isAbilityDisabled(commandName, objectId)
  local tut = tutorial.activeState()
  if not tut or not tut.active or not tut.disabled or not commandName then
    return false
  end
  local want = string.lower(commandName)
  for _, entry in ipairs(tut.disabled.abilities or {}) do
    if string.lower(entry.command or "") == want then
      if not entry.objectId or not objectId or entry.objectId == objectId then
        return true
      end
    end
  end
  return false
end

function tutorial.isPowerDisabled(powerName)
  local tut = tutorial.activeState()
  if not tut or not tut.active or not tut.disabled or not powerName then
    return false
  end
  return tut.disabled.powers[normName(powerName)] == true
end

function tutorial.isHotKeySlotDisabled(slot)
  local tut = tutorial.activeState()
  if not tut or not tut.active then
    return false
  end
  if tut.inputDisabled then
    return true
  end
  local elem = slot and SLOT_TO_ELEMENT[slot]
  if elem and tut.disabled and tut.disabled.elements[elem] then
    return true
  end
  return false
end

-- --- Tutorial Text Prompt (NotificationPopUp in main.popUpMetaStage) ------------------------------------------------

local function layoutNotificationBox(box, textStr, measuredHeight)
  if not box or not box.alive then
    return 0
  end
  local baseH = 20
  local msgH = measuredHeight
  if not msgH then
    local lines = 1
    for _ in tostring(textStr):gmatch("\n") do
      lines = lines + 1
    end
    local wrapped = math.max(1, math.ceil(#tostring(textStr) / 56))
    msgH = math.max(lines, wrapped) * 18
  end
  local inc = math.max(0, msgH - baseH)
  local middle = box:child("middleMC")
  if middle then
    middle.y = 18
    -- middleMC's original height is 2 (character 12 bounds 2px high)
    middle.scaleY = (2 + inc) / 2
  end
  local bottom = box:child("bottomMC")
  if bottom then
    bottom.y = 20 + inc
  end
  local bg = box:child("backgroundMC")
  if bg then
    -- character 1 is 100x100, original scaleY 0.38 -> 38px high
    bg.scaleY = (38 + inc) / 100
  end
  return 38 + inc
end

local function updateSubtitle(tut)
  if not s or not s.screen or not s.screen.alive then
    return
  end
  local surf = s.subtitleSurface
  if not surf or not surf.alive then
    return
  end
  -- Hide tactical subtitles while a modal pause/options/confirmation screen is open over TacticalHUD
  if ui.screen("igm_pausemenu") or ui.screen("feg_m_optionssettings") or ui.screen("feg_m_messagebox") then
    surf.visible = false
    return
  end
  local lines = tut and tut.subtitleLines
  -- Retail tacticalhud.apt places subtitlePanelSurface at depth 53 above fadeSurface (depth 49) and letterBoxLayer (depth 39)
  -- so voiceover subtitles remain visible during opening/closing fade-in and fade-out transitions.
  local hasText = (lines and #lines > 0) or (tut and tut.subtitle and tut.subtitle ~= "")
  if not hasText then
    surf.visible = false
    return
  end
  -- Anchor subtitlePanelSurface to the bottom edge on taller-than-16:9 viewports (matching tacticalhud.apt bottomAnchoredClips)
  local w, h = ui.viewport()
  local scale = math.min(w / 1365, h / 768)
  local extraBottom = (scale > 0) and ((h - 768 * scale) * 0.5 / scale) or 0
  surf.x = 386.9
  surf.y = 682.0 + extraBottom
  surf.visible = true
end

local function updateTutorialPrompt(wantKey)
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
    local stage = s.popUpMeta:attach("LoadMovieStage", "tutorialPromptStage", PROMPT_DEPTH)
    if not stage or not stage:loadMovie("notificationpopup") then
      if stage and stage.alive then
        stage:remove()
      end
      return
    end
    s.prompt = { stage = stage, key = nil, measured = false, closing = false }
  end

  local p = s.prompt
  local box = atDepth(p.stage, 1)
  local field = box and box:find("messageMC.field")
  if p.key ~= want then
    p.key = want
    p.measured = false
    local resolved = resolveString(want)
    p.resolved = resolved
    if field and field.kind == "text" then
      field.text = resolved .. "&outline"
    end
    layoutNotificationBox(box, resolved, nil)
    p.stage:gotoAndPlay(1)
  elseif not p.measured and field and field.textHeight and field.textHeight > 0 then
    p.measured = true
    layoutNotificationBox(box, p.resolved or "", field.textHeight)
  end
end

-- --- World Object InfoBoxes (ig_InfoBox in drawableOverlayStage) ----------------------------------------------------

local function layoutInfoBox(boxMC, textStr, hasImage, measuredHeight)
  if not boxMC or not boxMC.alive then
    return
  end
  local topMargin, bottomMargin, imageTopMargin = 9, 9, 5
  local msgH = measuredHeight
  if not msgH then
    local lines = 1
    for _ in tostring(textStr):gmatch("\n") do
      lines = lines + 1
    end
    local wrapped = math.max(1, math.ceil(#tostring(textStr) / 22))
    msgH = math.max(lines, wrapped) * 17
  end
  local imageH = hasImage and 62 or 0
  local totalH = topMargin + msgH + bottomMargin + imageH

  -- bottomMC is at y = -52, height = 18 -> bottom edge r3 = -34
  local bottomY = -52
  local r3 = bottomY + 18
  local topY = r3 - totalH

  local bg = boxMC:child("bgMC")
  if bg then
    bg.y = topY
    bg.scaleY = totalH / 100
  end
  local topMC = boxMC:child("topMC")
  if topMC then
    topMC.y = topY
  end
  local middle = boxMC:child("middleMC")
  if middle then
    local midY = topY + 18
    middle.y = midY
    local midH = math.max(0, bottomY - midY)
    middle.scaleY = midH / 2
  end
  local imgHolder = boxMC:child("imageMC")
  if imgHolder then
    imgHolder.visible = hasImage
    imgHolder.y = topY + imageTopMargin
  end
  local tf = boxMC:child("messageTF")
  if tf then
    tf.y = r3 - bottomMargin - msgH
  end
end

local function clearInfoBoxes()
  if not s then
    return
  end
  for _, entry in pairs(s.infoBoxes or {}) do
    if entry.stage and entry.stage.alive then
      entry.stage:remove()
    end
  end
  s.infoBoxes = {}
end

local function updateInfoBoxes(list)
  if not s or not s.overlayStage or not s.overlayStage.alive then
    return
  end
  local seen = {}
  for i, b in ipairs(list or {}) do
    local key = b.key or tostring(i)
    seen[key] = true
    local entry = s.infoBoxes[key]
    if not entry or not entry.stage or not entry.stage.alive then
      local stage = s.overlayStage:attach("LoadMovieStage", "infobox_" .. tostring(i), INFOBOX_BASE_DEPTH + i)
      if stage and stage:loadMovie("ig_infobox") then
        entry = { key = key, stage = stage, message = nil, image = nil, measured = false }
        s.infoBoxes[key] = entry
      elseif stage and stage.alive then
        stage:remove()
      end
    end

    if entry and entry.stage and entry.stage.alive then
      local boxMC = entry.stage:child("boxMC")
      local tf = boxMC and boxMC:child("messageTF")
      local hasImg = b.image ~= nil and b.image ~= ""
      if entry.message ~= b.message or entry.image ~= (b.image or "") then
        entry.message = b.message
        entry.image = b.image or ""
        entry.measured = false
        local resolved = resolveString(b.message)
        entry.resolved = resolved
        if tf and tf.kind == "text" then
          tf.text = resolved .. "&outline"
        end
        local innerImg = boxMC and boxMC:find("imageMC.imageMC")
        if innerImg then
          innerImg.imageFits = true
          innerImg.image = hasImg and b.image or nil
        end
        layoutInfoBox(boxMC, resolved, hasImg, nil)
      elseif not entry.measured and tf and tf.textHeight and tf.textHeight > 0 then
        entry.measured = true
        layoutInfoBox(boxMC, entry.resolved or "", hasImg, tf.textHeight)
      end

      if b.hasPos and b.x and b.y then
        local wx, wy = game.toScreen(b.x, b.y, b.topZ or b.z)
        if wx and wy then
          entry.stage.visible = true
          local lx, ly = windowToLocal(s.overlayStage, wx, wy)
          entry.stage.x, entry.stage.y = lx, ly
        else
          entry.stage.visible = false
        end
      else
        entry.stage.visible = false
      end
    end
  end

  for key, entry in pairs(s.infoBoxes) do
    if not seen[key] then
      if entry.stage and entry.stage.alive then
        entry.stage:remove()
      end
      s.infoBoxes[key] = nil
    end
  end
end

-- --- 9-Slice HUD Gadget Flashing (igm_GadgetFlashStage) -------------------------------------------------------------

local function resolveFixedElement(elementLower)
  if not s or not s.screen or not s.screen.alive then
    return nil
  end
  if elementLower == "selectionrefinementtab" then
    return commandbar.tab(0)
  elseif elementLower == "mainstructurestab" then
    return commandbar.tab(1)
  elseif elementLower == "otherstructurestab" then
    return commandbar.tab(2)
  elseif elementLower == "infantrytab" then
    return commandbar.tab(3)
  elseif elementLower == "vehicletab" then
    return commandbar.tab(4)
  elseif elementLower == "aircrafttab" then
    return commandbar.tab(5)
  elseif elementLower == "watercrafttab" then
    return commandbar.tab(6)
  elseif elementLower == "sellbutton" then
    return commandmodebar.button("sellButton")
  elseif elementLower == "repairbutton" then
    return commandmodebar.button("repairButton")
  elseif elementLower == "pausebutton" then
    return commandmodebar.button("pauseButton")
  elseif elementLower == "openplayertechstorebutton" then
    return experience.storeButton and experience.storeButton()
  elseif elementLower == "threatmeter" then
    return (experience.threatMeter and experience.threatMeter())
           or s.screen:find("main.expPanel.threatMeter")
  elseif elementLower == "energymeter" then
    return s.screen:find("upperSidebarLayer.upperSidebar.energyMeter")
  elseif elementLower == "radar" then
    local surf = radar.surface()
    if surf and isVisibleChain(surf) then
      return surf
    end
    return s.screen:find("upperSidebarLayer.upperSidebar.radar")
  elseif elementLower == "openadvancedcommandsbutton" then
    return (selection.openButton and selection.openButton())
           or s.screen:find("main.lowerSidebar.selectionDetails.advCommands.openAdvancedCommandsButton")
  elseif elementLower == "attackmovebutton" then
    return selection.commandButton("attackMoveButton")
  elseif elementLower == "forceattackbutton" then
    return selection.commandButton("forceAttackButton")
  elseif elementLower == "forcemovebutton" then
    return selection.commandButton("forceMoveButton")
  elseif elementLower == "reversemovebutton" then
    return selection.commandButton("reverseMoveButton")
  elseif elementLower == "stopbutton" then
    return selection.commandButton("stopButton")
  elseif elementLower == "planningmodebutton" then
    return selection.commandButton("planningModeButton")
  elseif elementLower == "waypointmodebutton" then
    return selection.commandButton("waypointModeButton")
  elseif elementLower == "aggressivestancebutton" then
    return selection.commandButton("aggressiveStanceButton")
  elseif elementLower == "guardstancebutton" then
    return selection.commandButton("guardStanceButton")
  elseif elementLower == "holdgroundstancebutton" then
    return selection.commandButton("holdGroundStanceButton")
  elseif elementLower == "holdfirestancebutton" then
    return selection.commandButton("holdFireStanceButton")
  elseif elementLower == "coopaiorderpanel" then
    return s.coopStage and (s.coopStage:find("coopControl.highlightDummy") or s.coopStage:child("coopControl"))
  elseif elementLower == "coopainormalorderbutton" then
    return s.coopButtons and s.coopButtons.normal and s.coopButtons.normal.holder
  elseif elementLower == "coopaiassaultorderbutton" or elementLower == "coopaiaassaultorderbutton" then
    return s.coopButtons and s.coopButtons.assault and s.coopButtons.assault.holder
  elseif elementLower == "coopaiholdobjectorderbutton" then
    return s.coopButtons and s.coopButtons.holdObject and s.coopButtons.holdObject.holder
  elseif elementLower == "coopaiholdpositionorderbutton" then
    return s.coopButtons and s.coopButtons.holdPosition and s.coopButtons.holdPosition.holder
  end
  return nil
end

local function resolveBuildTarget(normTemplate)
  -- commandbar.button takes the engine template name; check active visible buttons via normName match
  if commandbar.buttonByNormalized then
    return commandbar.buttonByNormalized(normTemplate)
  end
  return commandbar.button("RA3_" .. normTemplate) or commandbar.button(normTemplate)
end

local function resolvePowerTarget(normPower)
  if powers.buttonByNormalized then
    return powers.buttonByNormalized(normPower)
  end
  return powers.button("RA3_" .. normPower) or powers.button(normPower)
end

local function resolveAbilityTarget(entry)
  local ab = selection.ability()
  local btn = selection.abilityButton()
  if not ab or not btn or not btn.alive then
    return nil
  end
  if entry.command and entry.command ~= "" then
    if string.lower(ab.command or "") ~= string.lower(entry.command) then
      return nil
    end
  end
  if entry.objectId then
    local found = false
    for _, id in ipairs(game.selection()) do
      if id == entry.objectId then
        found = true
        break
      end
    end
    if not found then
      return nil
    end
  end
  return btn
end

-- Exact 9-slice TrackTarget() geometry from IGM_GA~1.tac (lines 581-825)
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

  local box = flashClip:child("boxMC")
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
end

local function updateFlashes(flashes)
  if not s or not s.flashStage or not s.flashStage.alive then
    return
  end
  local targets = {}
  if flashes then
    for elem in pairs(flashes.elements or {}) do
      targets["elem:" .. elem] = function() return resolveFixedElement(elem) end
    end
    for bld in pairs(flashes.builds or {}) do
      targets["build:" .. bld] = function() return resolveBuildTarget(bld) end
    end
    for pw in pairs(flashes.powers or {}) do
      targets["power:" .. pw] = function() return resolvePowerTarget(pw) end
    end
    for idx, ab in ipairs(flashes.abilities or {}) do
      targets["ab:" .. tostring(idx) .. ":" .. tostring(ab.command)] = function() return resolveAbilityTarget(ab) end
    end
  end

  for key, getter in pairs(targets) do
    local entry = s.flashes[key]
    if not entry or not entry.clip or not entry.clip.alive then
      s.flashNextDepth = (s.flashNextDepth or 10) + 1
      local clip = s.flashStage:attach("igm_gadgetflashstage:GadgetFlash", "gf_" .. tostring(s.flashNextDepth),
                                       s.flashNextDepth)
      if clip then
        entry = { clip = clip }
        s.flashes[key] = entry
      end
    end
    if entry and entry.clip and entry.clip.alive then
      -- Loop the 31-frame pulse smoothly
      if not entry.clip.playing or entry.clip.frame >= entry.clip.frames then
        entry.clip:gotoAndPlay(1)
      end
      positionGadgetFlash(entry.clip, s.flashStage, getter())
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
end

-- --- Co-Op AI Order Panel (TacticalHUDCoOpAIOrderPanel in main.coOpAIOrderPanel) ------------------------------------

local function showCoopButtonState(b, activeOrder)
  if not b or not b.art or not b.art.alive then
    return
  end
  local disabled = (s and s.coopOff) or tutorial.isElementDisabled(b.def.element)
                   or (b.def.altElement and tutorial.isElementDisabled(b.def.altElement))
  local frame
  if disabled then
    frame = 21 -- _disabled (frames 21..25)
  elseif b.down and b.over then
    frame = 16 -- _pressed / _down (frames 16..20)
  elseif b.over then
    frame = 11 -- _over (frames 11..15)
  elseif activeOrder == b.def.order then
    frame = 6  -- _on / highlighted (frames 6..10)
  else
    frame = 1  -- _off / up (frames 1..5)
  end
  if b.frame ~= frame then
    b.frame = frame
    b.art:gotoAndStop(frame)
    if s and s.skin then
      s.skin(b.art)
    end
  end
end

local function activateCoopButton(b)
  local disabled = (s and s.coopOff) or tutorial.isElementDisabled(b.def.element)
                   or (b.def.altElement and tutorial.isElementDisabled(b.def.altElement))
  if disabled then
    ui.sound("GuiDisabledCommandButtonClick")
    return
  end
  ui.sound("GuiFixedButtonClick")
  if b.def.order == "normal" then
    aim.cancel()
    game.setCoopAIOrder("normal")
  else
    -- (0xB115E0) on what the beacon goes on, else on the ground, if it goes there
    local order, on = b.def.order, nil
    aim.start(b.def.aimMode, function(x, y)
      game.aimBeacon(nil)
      game.setCoopAIOrder(order, x, y, on)
    end, nil, nil, nil, function() game.aimBeacon(nil) end)
    game.aimBeacon(order)
    aim.only(function(at)
      on = at.object and game.beaconTakes(at.object) and at.object or nil
      return on ~= nil or game.beaconTakes()
    end)
  end
end

local function ensureCoopPanel()
  if not s or s.coopLoaded or not s.coopStage or not s.coopStage.alive then
    return
  end
  if not s.coopStage:loadMovie("tacticalhudcoopaiorderpanel") then
    return
  end
  s.coopLoaded = true
  if s.skin then
    s.skin(s.coopStage)
  end
  local ctrl = s.coopStage:child("coopControl")
  s.coopButtons = {}
  if ctrl then
    local monitor = ctrl:child("monitor")
    local monitorText = atDepth(monitor, 3)
    s.coopMonitor = monitorText and monitorText:child("monitorText")
    if s.coopMonitor then
      s.coopMonitor.text = ""
    end
    local portrait = atDepth(ctrl:child("portrait"), 1)
    if portrait then
      portrait.imageFits = true
      s.coopPortraitClip = portrait
    end
    for _, def in ipairs(COOP_BUTTONS) do
      local holder = ctrl:child(def.holder)
      if holder then
        local art = holder:attach("tacticalhudcoopaiorderpanel:" .. def.export, "art", 0)
        if art and s.skin then
          s.skin(art)
        end
        local b = { def = def, holder = holder, art = art, over = false, down = false }
        local hit = holder:child("hitTestButton") or holder
        hit:on("enter", function()
          b.over = true
          showCoopButtonState(b, s.coopOrder)
          helpbox.enter(hit, function()
            local spec = helpbox.panelSpec(def.title, def.desc)
            if spec then
              spec.anchor = helpbox.siteAnchor(ctrl:child("buttonHelpSite"))
            end
            return spec
          end)
        end)
        hit:on("leave", function()
          helpbox.leave(hit)
          b.over = false
          showCoopButtonState(b, s.coopOrder)
        end)
        hit:on("press", function()
          b.down = true
          showCoopButtonState(b, s.coopOrder)
        end)
        hit:on("releaseOutside", function()
          b.down = false
          showCoopButtonState(b, s.coopOrder)
        end)
        hit:on("click", function()
          b.down = false
          activateCoopButton(b)
          showCoopButtonState(b, s.coopOrder)
        end)
        s.coopButtons[def.order] = b
      end
    end
  end
end

-- (0xAB03F0) the beacon of the co-commander's order, on TacticalHUD's beaconStage: TacticalHUDBeaconStage's own indicators
local function updateCoopBeacon(tut)
  if not s then
    return
  end
  local b = tut and tut.active and tut.coopBeacon or nil
  if not b then
    if s.beaconClip and s.beaconClip.alive then
      s.beaconClip:remove()
    end
    s.beaconClip = nil
    return
  end
  local stage = s.beaconStage
  if not stage or not stage.alive then
    return
  end
  if not s.beaconLoaded then
    if not stage:loadMovie("tacticalhudbeaconstage") then
      return
    end
    s.beaconLoaded = true
  end
  local symbol = b.assault and "AIAssaultBeaconIndicator" or "AIHoldBeaconIndicator"
  if not s.beaconClip or not s.beaconClip.alive or s.beaconSymbol ~= symbol then
    if s.beaconClip and s.beaconClip.alive then
      s.beaconClip:remove()
    end
    local holder = stage:child("beacon") or stage
    s.beaconClip = holder:attach("tacticalhudbeaconstage:" .. symbol, "aiBeacon", 1)
    s.beaconSymbol = symbol
    if not s.beaconClip then
      return
    end
  end
  local wx, wy = game.toScreen(b.x, b.y, b.z)
  s.beaconClip.visible = wx ~= nil and wy ~= nil
  if wx and wy then
    s.beaconClip.x, s.beaconClip.y = windowToLocal(stage, wx, wy)
  end
end

local function updateCoopPanel(tut)
  if not s or not s.coopStage or not s.coopStage.alive then
    return
  end
  local want = tut and tut.active and tut.coopAIEnabled == true
  s.coopOff = false
  if want ~= nil and tut and tut.coopAIPresent ~= nil then
    -- a mission's: there while the player has a co-commander; the map's scripts only turn its buttons off
    want = tut.active and tut.coopAIPresent
    s.coopOff = tut.coopAIEnabled ~= true
  end
  if want then
    ensureCoopPanel()
    if s.coopPortraitClip and s.coopPortraitClip.alive then
      local wantImg = tostring(tut.coopCommanderPortrait or "")
      if wantImg ~= "" and wantImg ~= s.coopPortraitImage then
        s.coopPortraitClip.image = wantImg
        s.coopPortraitImage = wantImg
      end
    end
    -- (0xAE8F00) the frame of the portrait in his colour; (0xABBBD0) how he does on the monitor
    if s.coopStage:child("coopControl") and tut.coopColor and tut.coopColor ~= s.coopColor then
      local frame = s.coopStage:find("coopControl.portrait.houseColorMC")
      if frame then
        frame.color = tut.coopColor
        s.coopColor = tut.coopColor
      end
    end
    if tut.coopStatus ~= s.coopStatus and s.coopMonitor and s.coopMonitor.alive then
      s.coopStatus = tut.coopStatus
      s.coopMonitor.text = tut.coopStatus and ui.string("MONITOR:" .. tut.coopStatus) or ""
    end
    if not s.coopShown then
      s.coopShown = true
      s.coopStage.visible = true
      s.coopStage:gotoAndPlay("_opening")
    end
    s.coopOrder = tut.coopAIOrder or "normal"
    for _, b in pairs(s.coopButtons or {}) do
      showCoopButtonState(b, s.coopOrder)
    end
  elseif s.coopShown then
    s.coopShown = false
    s.coopStage.visible = false
  end
end

-- --- Presentation: Letterbox, Fade, InputShield, HIDE_UI/SHOW_UI, Radar Video ---------------------------------------

local UPPER_FADED = 23   -- upperSidebarLayer's frame where its "_fadeOut" is over

local function updatePresentation(tut)
  local screen = s and s.screen
  if not screen or not screen.alive then
    return
  end
  local presAlways = game and game.uiInputCamLetterbox and game.uiInputCamLetterbox() == true
  local active = tut ~= nil and (tut.active == true or presAlways)

  -- 1. Fade to/from black
  local fade = s.fadeSurface
  if fade and fade.alive then
    local alpha = active and (tut.fadeAlpha or 0) or 0
    if alpha > 0.002 then
      coverViewport(fade)
      fade.visible = true
      -- its black is the clip in it, box, which the movie leaves at alpha 0: the screen never went dark
      local box = fade:child("box")
      fade.alpha = box and 1 or math.max(0, math.min(1, alpha))
      if box then
        box.alpha = math.max(0, math.min(1, alpha))
      end
    else
      fade.visible = false
    end
  end

  -- 2. Input shield (DISABLE_INPUT / ENABLE_INPUT)
  local shield = s.inputShield
  if shield and shield.alive then
    local blocked = active and tut.inputDisabled == true
    if blocked ~= s.shieldOn then
      s.shieldOn = blocked
      if blocked then
        coverViewport(shield)
        shield.alpha = 0
      end
      shield.visible = blocked
    end
  end

  -- 3. Letterbox (CAMERA_LETTERBOX_BEGIN / _WITH_RADAR / _END)
  -- In tacticalhud.apt, letterBoxLayer's internal black bars span 1024x768 local units (placed with scaleX=1.3333 on 1365x768).
  local lb = s.letterBox
  local inLetterbox = active and tut.letterbox == true
  if lb and lb.alive then
    if inLetterbox ~= s.letterboxOn then
      s.letterboxOn = inLetterbox
      if inLetterbox then
        coverStageViewport(lb, 1024, 768)
        lb.visible = true
        lb:gotoAndPlay("_fadeIn")
      else
        lb:gotoAndPlay("_fadeOut")
      end
    end
    if lb.visible then
      coverStageViewport(lb, 1024, 768)
    end
    if not inLetterbox and lb.visible and lb.frame <= 2 then
      lb.visible = false
    end
  end

  -- 4. HIDE_UI / SHOW_UI & Letterbox HUD fade (retail 0x00AB5470 calls TacticalHUD.FadeOut() on letterbox entry,
  -- hiding main and upperSidebarLayer unless CAMERA_LETTERBOX_BEGIN_WITH_RADAR or radar movie keeps radar visible)
  local uiHidden = active and (tut.uiHidden == true or (inLetterbox and tut.uiShown ~= true))
  local keepRadar = active and ((inLetterbox and tut.letterboxRadar == true) or tut.radarMoviePlaying == true)
  local main = screen:child("main")
  local upper = screen:child("upperSidebarLayer")
  local upperBar = upper and upper:child("upperSidebar")

  if main and main.alive then
    main.visible = not uiHidden
  end
  -- (Uprising) TOGGLE_RADAR_UI (0xAF5290): FadeOutUpperSidebar, FadeInUpperSidebar; the movie's own code hides the overlay that
  -- comes with "_fadeIn" for every faction but Yuriko
  local upperOff = tut ~= nil and tut.upperSidebarHidden == true
  if upper and upper.alive and upperOff ~= (s.upperOff == true) then
    s.upperOff = upperOff
    upper:gotoAndPlay(upperOff and "_fadeOut" or "_fadeIn")
  end
  if upper and upper.alive and s.faction ~= "Yuriko" then
    for _, c in ipairs(upper:children()) do
      if c.name ~= "upperSidebar" and c.visible then
        c.visible = false
      end
    end
  end
  local showUpper = ((not uiHidden) or keepRadar) and not (upperOff and (upper == nil or upper.frame >= UPPER_FADED))
  if upper and upper.alive then
    upper.visible = showUpper
  end
  if upperBar and upperBar.alive then
    upperBar.visible = showUpper
    for _, partName in ipairs({ "sidebarFrame", "mainCommandBar", "resourceDisplay", "energyMeter", "commandModeBar" }) do
      local c = upperBar:child(partName)
      if c then
        c.visible = showUpper
      end
    end
  end

  -- 5. Radar VP6 movie (MOVIE_PLAY_RADAR, e.g. "S00TH01")
  local playingMovie = tut ~= nil and tut.radarMoviePlaying == true
  if playingMovie ~= s.radarMovieOn then
    s.radarMovieOn = playingMovie
    if radar.setMovieMode then
      radar.setMovieMode(playingMovie)
    else
      local surf = radar.surface()
      if surf and surf.alive then
        surf.surface = playingMovie and "movie" or "radar"
      end
    end
  end
end

-- --- Propositions (UI_STATE_PROPOSITION_STATE) ----------------------------------------------------------------------

local function updatePropositions(tut)
  if not tut or not tut.active or not game.setTutorialProposition then
    return
  end
  local props = {
    AdvancedCommandPanelIsOpen = selection.advancedOpen and selection.advancedOpen() == true or false,
    MainStructureBuildPageIsOpen = commandbar.selected() == 1,
    InfantryBuildPageIsOpen = commandbar.selected() == 3,
    PlacingAStructure = commandbar.placing() ~= nil,
    PlayerTechStoreIsOpen = techstore.isOpen() == true,
  }
  for name, val in pairs(props) do
    if s.props[name] ~= val then
      s.props[name] = val
      game.setTutorialProposition(name, val)
    end
  end
end

-- --- Lifecycle & Keys -----------------------------------------------------------------------------------------------

function tutorial.attach(screen, skin, faction)
  tutorial.detach()
  if not screen or not screen.alive then
    return false
  end
  local flashStage = screen:child("gadgetFlashStage")
  if flashStage then
    flashStage:loadMovie("igm_gadgetflashstage")
  end
  local shield = screen:child("inputShield")
  if shield then
    shield:on("press", function() end)
    shield:on("click", function() end)
    shield:on("rightClick", function() end)
    shield:on("wheel", function() end)
  end

  local subSurf = screen:child("subtitlePanelSurface")
  if subSurf then
    -- In tacticalhud.apt, subtitlePanelSurface (char 50 at 386.9, 682.0) contains sizer (char 49: 506.2 x 93.2 at y=-93.2)
    -- whose onLoad clipaction sets this._visible=false and alpha=0, which caused imageBox() to fall back to 100x100.
    -- Retail GameSubTitles (0x00521E60 + UISubtitleDisplay LineCount=8, 14pt Lucida Sans) draws a 506.2 x 162.0 panel
    -- extending upward from yBottom = 682.0 (760 x 243 px at 1.5x scale, aspect 3.125).
    local sizer = subSurf:child("sizer")
    if sizer then
      sizer.visible = true
      sizer.alpha = 1
      sizer.x = 0
      sizer.y = -162.0
      sizer.scaleX = 1.0
      sizer.scaleY = 162.0 / 93.2006836
    end
    subSurf.imageFits = true
    subSurf.surface = "subtitles"
    subSurf.visible = false
  end
  -- the scripts' countdowns and counters (RA3Tutorial::drawCounterRows)
  local counterSurf = screen:find("main.timerSurface")
  if counterSurf then
    counterSurf.surface = "counters"
  end

  s = {
    screen = screen,
    faction = faction,
    skin = skin,
    popUpMeta = screen:find("main.popUpMetaStage"),
    overlayStage = screen:child("drawableOverlayStage"),
    flashStage = flashStage,
    coopStage = screen:find("main.coOpAIOrderPanel"),
    beaconStage = screen:child("beaconStage"),
    letterBox = screen:child("letterBoxLayer"),
    fadeSurface = screen:child("fadeSurface"),
    subtitleSurface = subSurf,
    inputShield = shield,
    prompt = nil,
    infoBoxes = {},
    flashes = {},
    props = {},
    cached = nil,
    letterboxOn = false,
    shieldOn = false,
    radarMovieOn = false,
    coopLoaded = false,
    coopShown = false,
    coopButtons = nil,
  }
  return true
end

function tutorial.update(ms)
  if not s or not s.screen.alive then
    return
  end
  local tut = game.tutorial and game.tutorial() or nil
  s.cached = tut
  updateSubtitle(tut, tut and tut.fadeAlpha or 0)
  if not tut or not tut.active then
    -- (a skirmish's own scripts: SHOW_MILITARY_CAPTION, MOVIE_PLAY_RADAR; the commanders' films)
    local caption = tut and tut.caption or ""
    if s.prompt or caption ~= "" then
      updateTutorialPrompt(caption)
    end
    if next(s.infoBoxes) then
      clearInfoBoxes()
    end
    if next(s.flashes) then
      clearFlashes()
    end
    updateCoopPanel(nil)
    updateCoopBeacon(nil)
    updatePresentation(tut)
    return
  end

  -- (0xAC4CB0) SHOW_MILITARY_CAPTION: the same box, on the same stage
  local prompt = tut.tutorialText
  if not prompt or prompt == "" then
    prompt = tut.caption
  end
  updateTutorialPrompt(prompt)
  updateInfoBoxes(tut.infoBoxes)
  updateCoopPanel(tut)
  updateCoopBeacon(tut)
  updateFlashes(tut.flashes)
  updatePresentation(tut)
  updatePropositions(tut)
end

function tutorial.onKey(key, down, repeated, slot)
  local tut = tutorial.activeState()
  if not tut or not tut.active then
    return false
  end
  -- Always allow ESC / OpenPauseScreen so the player can pause or exit even during cutscenes
  if key == "ESC" or slot == "OpenPauseScreen" then
    return false
  end
  if tut.inputDisabled then
    return true
  end
  if slot and tutorial.isHotKeySlotDisabled(slot) then
    return true
  end
  -- Detect control group creation (CTRL+0..9 / SHIFT+0..9 -> CreateGroup0..9 / AddToGroup0..9)
  if down and not repeated and slot then
    if slot:match("^CreateGroup%d$") or slot:match("^AddToGroup%d$") then
      if #game.selection() > 0 and game.triggerTutorialEvent then
        game.triggerTutorialEvent("CONTROL_GROUP_CREATED")
      end
    end
  end
  return false
end

function tutorial.detach()
  if s then
    if s.prompt and s.prompt.stage and s.prompt.stage.alive then
      s.prompt.stage:remove()
    end
    if s.subtitleSurface and s.subtitleSurface.alive then
      s.subtitleSurface.visible = false
      s.subtitleSurface.surface = nil
    end
    clearInfoBoxes()
    clearFlashes()
    if s.radarMovieOn and radar.setMovieMode then
      radar.setMovieMode(false)
    end
  end
  s = nil
end

-- Inspection helpers for automated tests
function tutorial.coopParts()
  return s and { portrait = s.coopPortraitClip, beacon = s.beaconClip, beaconSymbol = s.beaconSymbol } or {}
end

function tutorial.promptStage()
  return s and s.prompt and s.prompt.stage or nil
end

function tutorial.subtitleStage()
  if s and s.subtitleSurface and s.subtitleSurface.alive and s.subtitleSurface.visible then
    return s.subtitleSurface
  end
  return nil
end

function tutorial.infoBoxStage(key)
  return s and s.infoBoxes and s.infoBoxes[key] and s.infoBoxes[key].stage or nil
end

function tutorial.flashClips()
  local out = {}
  for k, v in pairs(s and s.flashes or {}) do
    if v.clip and v.clip.alive then
      out[k] = v.clip
    end
  end
  return out
end

function tutorial.coopPanel()
  return s and s.coopStage or nil
end

function tutorial.coopButton(order)
  return s and s.coopButtons and s.coopButtons[order] and s.coopButtons[order].holder or nil
end

return tutorial
