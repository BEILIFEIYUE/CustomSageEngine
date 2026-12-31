-- hud/objectives.lua -- CustomSageEngine (Tutorial Module): in-game mission objectives, banners, radar markers, and mission
-- hotspots on TacticalHUD:
--   - main.objectiveIndicatorStage -> TacticalHUDObjectiveIndicatorStage ("OnScreenIndicator", "OffScreenIndicator",
--     and hover/click TacticalObjectiveIndicatorPopUp)
--   - main.popUpMetaStage          -> TacticalObjectiveIntroPopUp (intro & completion banners at top-center)
--   - radar's panel.objectiveStage -> ig_RadarObjectivesLayer ("ObjectiveIndicator" pulsing pins)
--   - drawableOverlayStage         -> TacticalMissionHotSpotPopUp ("EXECUTE" hotspot popups, e.g. Lesson 6 Twinblades).

local ui = require("ui")

local objectives = {}

-- one entry for each place of an objective or a hot spot (obj.links); the first keeps the id, one without a place stays as it is
local function perPlace(list)
  local out = {}
  for _, obj in ipairs(list or {}) do
    local n = 0
    for _, place in ipairs(obj.links or {}) do
      if place.hasPos and place.x and place.y then
        n = n + 1
        out[#out + 1] = setmetatable({
          id = n == 1 and obj.id or (obj.id .. "_place" .. n), target = obj.id, hasPos = true,
          x = place.x, y = place.y, z = place.z, topZ = place.topZ,
        }, { __index = obj })
      end
    end
    if n == 0 then
      out[#out + 1] = obj
    end
  end
  return out
end
objectives.perPlace = perPlace

local COLOR_PRIMARY = 0xB6FEFA -- 11993018
local COLOR_BONUS = 0xFFF282   -- 16772674
local BANNER_DEPTH = 200
local RADAR_W, RADAR_H = 180.5, 181.8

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

-- Convert window pixel coordinates (wx, wy) to a target clip's local coordinate space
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

local function setFirstText(holder, value)
  if not holder or not holder.alive then
    return nil
  end
  if holder.kind == "text" then
    holder.text = value
    return holder
  end
  for _, c in ipairs(holder:children()) do
    if c.kind == "text" then
      c.text = value
      return c
    end
  end
  return nil
end

-- --- Intro / Completed Banner (TacticalObjectiveIntroPopUp) ---------------------------------------------------------

local function adjustOuterFrameHeight(frameMC, delta)
  if not frameMC or not frameMC.alive or delta <= 0 then
    return
  end
  for _, name in ipairs({ "bl", "bottom", "br" }) do
    local c = frameMC:child(name)
    if c then
      c.y = c.y + delta
    end
  end
  for _, name in ipairs({ "left", "right", "bg" }) do
    local c = frameMC:child(name)
    if c then
      local _, y0, _, y1 = c:localBounds()
      local h = (y0 and y1 > y0) and (y1 - y0) or 100
      local curH = h * c.scaleY
      if h > 0 then
        c.scaleY = (curH + delta) / h
      end
    end
  end
end

local function adjustInnerFrameHeight(frameMC, delta)
  if not frameMC or not frameMC.alive or delta <= 0 then
    return
  end
  local bottom = frameMC:child("bottom")
  if bottom then
    bottom.y = bottom.y + delta
  end
  for _, name in ipairs({ "left", "right", "bg" }) do
    local c = frameMC:child(name)
    if c then
      local _, y0, _, y1 = c:localBounds()
      local h = (y0 and y1 > y0) and (y1 - y0) or 100
      local curH = h * c.scaleY
      if h > 0 then
        c.scaleY = (curH + delta) / h
      end
    end
  end
end

local function setFrameState(frameMC, stateLabel, parts)
  if not frameMC or not frameMC.alive then
    return
  end
  for _, name in ipairs(parts) do
    local c = frameMC:child(name)
    if c then
      c:gotoAndPlay(stateLabel)
    end
  end
end

local function closeBanner()
  if not s or not s.banner then
    return
  end
  local b = s.banner
  s.banner = nil
  if b.stage and b.stage.alive then
    b.stage:remove()
  end
  if b.serial and game.ackTutorialPopup then
    game.ackTutorialPopup(b.serial)
  end
end

local function showBanner(pop)
  if not s or not s.popUpMeta or not s.popUpMeta.alive then
    if pop.serial and game.ackTutorialPopup then
      game.ackTutorialPopup(pop.serial)
    end
    return
  end
  local stage = s.popUpMeta:attach("LoadMovieStage", "objBannerStage", BANNER_DEPTH)
  if not stage or not stage:loadMovie("tacticalobjectiveintropopup") then
    if stage and stage.alive then
      stage:remove()
    end
    if pop.serial and game.ackTutorialPopup then
      game.ackTutorialPopup(pop.serial)
    end
    return
  end

  local mc = stage:child("popUpMC")
  local suffix = pop.bonus and "_bonus" or "_primary"
  local color = pop.bonus and COLOR_BONUS or COLOR_PRIMARY
  local cat = pop.category or "Attack"

  if mc then
    local titleTF = mc:child("titleTF")
    if titleTF and titleTF.kind == "text" then
      titleTF.textColor = color
      titleTF.text = resolveString(pop.title) .. "&outline"
    end
    local divider = mc:child("dividerMC")
    if divider then
      divider.color = color
    end
    setFrameState(mc:child("outerFrameMC"), suffix, { "tl", "top", "tr", "right", "br", "bottom", "bl", "left" })
    setFrameState(mc:child("innerFrameMC"), suffix, { "top", "right", "bottom", "left" })
    local sym = mc:child("symbolMC")
    if sym then
      sym:gotoAndPlay(cat .. suffix)
    end
    local textTF = mc:child("textTF")
    if textTF and textTF.kind == "text" then
      local _, y0, _, y1 = textTF:localBounds()
      local origH = (y0 and y1 > y0) and (y1 - y0) or 20
      local body = resolveString(pop.text)
      textTF.text = body .. "&outline"
      -- Estimate wrapped line height before first draw if textHeight is nil
      local estLines = math.max(1, math.ceil(#body / 42))
      local estH = estLines * 18
      if estH > origH then
        local inc = estH - origH
        adjustOuterFrameHeight(mc:child("outerFrameMC"), inc)
        adjustInnerFrameHeight(mc:child("innerFrameMC"), inc)
      end
    end
  end

  s.banner = { stage = stage, serial = pop.serial, adjusted = false, origH = 22 }
  stage:on("frame", function(obj, frame)
    if s and s.banner and s.banner.stage == stage and frame >= stage.frames then
      ui.after(0, closeBanner)
    end
  end)
end

local function updateBanners(popups)
  if s.banner then
    local b = s.banner
    if not b.stage or not b.stage.alive then
      closeBanner()
    else
      if not b.adjusted then
        local mc = b.stage:child("popUpMC")
        local tf = mc and mc:child("textTF")
        if tf and tf.textHeight then
          b.adjusted = true
        end
      end
      return
    end
  end
  if popups and #popups > 0 then
    showBanner(popups[1])
  end
end

-- --- On-Screen & Off-Screen Indicators ------------------------------------------------------------------------------

local function setupIndicatorHoverPopup(ind, objData)
  local popStage = ind:child("popUpStage")
  if not popStage then
    return
  end
  local loaded = false
  local function ensurePopup()
    if not loaded then
      if popStage:loadMovie("tacticalobjectiveindicatorpopup") then
        loaded = true
      else
        return nil
      end
    end
    local panel = popStage:child("panel")
    if panel then
      local titleFmt = ui.string("GUI:TACTICALOBJECTIVEINDICATORPOPUPTITLE") or "Objective %d:"
      local header = string.format(titleFmt, objData.ordinal or 1)
      setFirstText(atDepth(panel, 23), header .. "&outline")
      -- (E3: the first lesson's second objective in the original) what it is, its title; how it is done stands in the pause menu
      local text = resolveString(objData.title ~= "" and objData.title or objData.description)
      setFirstText(atDepth(panel, 21), text .. "&outline")
    end
    return popStage
  end

  local btn = atDepth(ind, 1) or ind
  btn:on("enter", function()
    local ps = ensurePopup()
    if ps then
      ps.visible = true
      ps:gotoAndPlay(1)
    end
  end)
  btn:on("leave", function()
    if loaded and popStage.alive then
      popStage:gotoAndPlay("_close")
    end
  end)
  btn:on("click", function()
    if objData.hasPos and objData.x and objData.y then
      game.lookAt(objData.x, objData.y)
    end
  end)
end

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
  if not s or not s.indStage or not s.indStage.alive then
    return
  end
  local onContainer = s.indStage:child("onScreen") or s.indStage
  local offContainer = s.indStage:child("offScreen") or s.indStage
  local w, h = ui.viewport()
  local sidebarPx = math.floor(w * (272 / 1365))
  local viewMaxX = w - sidebarPx

  local seen = {}
  local list = perPlace(tut and tut.objectives)
  local mapW = (tut and tut.mapWidth and tut.mapWidth > 0) and tut.mapWidth or nil
  local mapH = (tut and tut.mapHeight and tut.mapHeight > 0) and tut.mapHeight or nil
  local minX = tut and tut.mapMinX or 0
  local minY = tut and tut.mapMinY or 0

  for i, obj in ipairs(list) do
    if obj.status == "active" and obj.hasPos and obj.x and obj.y then
      seen[obj.id] = true
      local entry = s.indicators[obj.id]
      if not entry then
        entry = { id = obj.id, depth = 100 + i * 2 }
        s.indicators[obj.id] = entry
      end
      entry.data = obj

      local cat = obj.category or "Attack"
      local wx, wy = game.toScreen(obj.x, obj.y, obj.topZ or obj.z)
      local inView = wx ~= nil and wy ~= nil and wx >= 24 and wx <= (viewMaxX - 24) and wy >= 32 and wy <= (h - 32)

      if inView then
        if entry.offClip and entry.offClip.alive then
          entry.offClip.visible = false
        end
        if not (entry.onClip and entry.onClip.alive) then
          entry.onCat = nil
          entry.onClip = onContainer:attach("tacticalhudobjectiveindicatorstage:OnScreenIndicator",
                                            "on_" .. obj.id, entry.depth)
          if entry.onClip then
            local newness = entry.onClip:child("newness")
            if newness then
              newness:gotoAndPlay("_play")
            end
            setupIndicatorHoverPopup(entry.onClip, obj)
          end
        end
        local on = entry.onClip
        if on and on.alive then
          on.visible = true
          local prim = on:child("primary")
          local bon = on:child("bonus")
          -- each mark has its own picture to set: one first seen off the screen kept the crosshairs on it
          local fresh = entry.onCat ~= cat
          entry.onCat = cat
          if prim then
            prim.visible = not obj.bonus
            if fresh then
              prim:gotoAndPlay(cat)
            end
          end
          if bon then
            bon.visible = obj.bonus == true
            if fresh then
              bon:gotoAndPlay(cat)
            end
          end
          local ordHolder = atDepth(on, 7)
          local ordTF = ordHolder and ordHolder:child("tf")
          if ordTF and ordTF.kind == "text" then
            ordTF.text = tostring(obj.ordinal or i) .. "&outline"
          end
          local lx, ly = windowToLocal(onContainer, wx, wy)
          on.x = lx
          on.y = ly - 20
        end
      else
        if entry.onClip and entry.onClip.alive then
          entry.onClip.visible = false
        end
        if not (entry.offClip and entry.offClip.alive) then
          entry.offCat = nil
          entry.offClip = offContainer:attach("tacticalhudobjectiveindicatorstage:OffScreenIndicator",
                                              "off_" .. obj.id, entry.depth + 1)
          if entry.offClip then
            entry.offClip.alpha = 0.75
            local newness = entry.offClip:child("newness")
            if newness then
              newness:gotoAndPlay("_play")
            end
            local btn = atDepth(entry.offClip, 1) or entry.offClip
            btn:on("click", function()
              if entry.data and entry.data.hasPos then
                game.lookAt(entry.data.x, entry.data.y)
              end
            end)
          end
        end
        local off = entry.offClip
        if off and off.alive then
          off.visible = true
          if entry.offCat ~= cat then
            entry.offCat = cat
            off:gotoAndPlay(cat)
          end
          local arrow = off:find("marker.arrow")
          if arrow and entry.bonus ~= obj.bonus then
            arrow:gotoAndPlay(obj.bonus and "_bonus" or "_primary")
          end
          local ordClip = off:child("ordinal")
          local ordTF = ordClip and ordClip:child("tf")
          if ordTF and ordTF.kind == "text" then
            ordTF.text = tostring(obj.ordinal or i) .. "&outline"
          end
          -- Compute angle from tactical viewport center toward target
          local cx, cy = viewMaxX * 0.5, h * 0.5
          local dx, dy
          if wx and wy then
            dx, dy = wx - cx, wy - cy
          else
            local cwX, cwY = game.pick(cx, cy)
            if type(cwX) == "table" and cwX.x and cwX.y then
              dx, dy = obj.x - cwX.x, -(obj.y - cwX.y)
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

      -- Radar objective marker
      if s.radarObjStage and s.radarObjStage.alive and mapW and mapH then
        if not (entry.radarClip and entry.radarClip.alive) then
          entry.radarCat = nil
          entry.radarClip = s.radarObjStage:attach("ig_radarobjectiveslayer:ObjectiveIndicator",
                                                   "rad_" .. obj.id, entry.depth)
        end
        local rc = entry.radarClip
        if rc and rc.alive then
          rc.visible = true
          if entry.radarCat ~= cat then
            entry.radarCat = cat
            rc:gotoAndPlay(cat)
          end
          local prim = rc:child("primary")
          local bon = rc:child("bonus")
          if prim then
            prim.visible = not obj.bonus
          end
          if bon then
            bon.visible = obj.bonus == true
          end
          local rx = math.max(0, math.min(1, (obj.x - minX) / mapW))
          local ry = math.max(0, math.min(1, 1 - (obj.y - minY) / mapH))
          rc.x = rx * RADAR_W
          rc.y = ry * RADAR_H
        end
      end

      entry.bonus = obj.bonus
    end
  end

  for id, entry in pairs(s.indicators) do
    if not seen[id] then
      if entry.onClip and entry.onClip.alive then
        entry.onClip:remove()
      end
      if entry.offClip and entry.offClip.alive then
        entry.offClip:remove()
      end
      if entry.radarClip and entry.radarClip.alive then
        entry.radarClip:remove()
      end
      s.indicators[id] = nil
    end
  end
end

-- --- Mission HotSpots (TacticalMissionHotSpotPopUp) -----------------------------------------------------------------

local function clearHotSpots()
  if not s then
    return
  end
  for _, h in pairs(s.hotSpots or {}) do
    if h.stage and h.stage.alive then
      h.stage:remove()
    end
  end
  s.hotSpots = {}
end

local function createHotSpotClip(hs, idx)
  if not s or not s.overlayStage or not s.overlayStage.alive then
    return nil
  end
  local stage = s.overlayStage:attach("LoadMovieStage", "hotspot_" .. tostring(idx), 400 + idx)
  if not stage or not stage:loadMovie("tacticalmissionhotspotpopup") then
    if stage and stage.alive then
      stage:remove()
    end
    return nil
  end
  local panel = stage:child("panel")
  if panel then
    setFirstText(atDepth(panel, 11), resolveString(hs.title) .. "&outline")
    setFirstText(atDepth(panel, 9), resolveString(hs.description) .. "&outline")
    local btnClip = atDepth(panel, 2)
    if btnClip then
      local labelHolder = atDepth(btnClip, 6)
      local execText = ui.string("GUI:MISSIONHOTSPOTEXECUTEBUTTON") or "EXECUTE"
      setFirstText(labelHolder, execText)
      local hit = atDepth(btnClip, 1) or btnClip
      hit:on("enter", function()
        btnClip:gotoAndPlay("_over")
      end)
      hit:on("leave", function()
        btnClip:gotoAndPlay("_up")
      end)
      hit:on("press", function()
        btnClip:gotoAndPlay("_down")
      end)
      hit:on("releaseOutside", function()
        btnClip:gotoAndPlay("_up")
      end)
      hit:on("click", function()
        ui.sound("GuiFixedButtonClick")
        if game.activateHotSpot then
          game.activateHotSpot(hs.target or hs.id)
        end
      end)
    end
  end
  return { id = hs.id, stage = stage, title = hs.title, description = hs.description }
end

local function updateHotSpots(tut)
  if not s or not s.overlayStage or not s.overlayStage.alive then
    return
  end
  local seen = {}
  for i, hs in ipairs(perPlace(tut and tut.hotSpots)) do
    if hs.visible and not hs.active then
      seen[hs.id] = true
      local entry = s.hotSpots[hs.id]
      if not entry or not entry.stage or not entry.stage.alive then
        entry = createHotSpotClip(hs, i)
        s.hotSpots[hs.id] = entry
      end
      if entry and entry.stage and entry.stage.alive then
        local panel = entry.stage:child("panel")
        if panel and (entry.title ~= hs.title or entry.description ~= hs.description) then
          entry.title, entry.description = hs.title, hs.description
          setFirstText(atDepth(panel, 11), resolveString(hs.title) .. "&outline")
          setFirstText(atDepth(panel, 9), resolveString(hs.description) .. "&outline")
        end
        if hs.hasPos and hs.x and hs.y then
          local wx, wy = game.toScreen(hs.x, hs.y, hs.topZ or hs.z)
          if wx and wy then
            entry.stage.visible = true
            local lx, ly = windowToLocal(s.overlayStage, wx, wy)
            entry.stage.x, entry.stage.y = lx, ly
          else
            entry.stage.visible = false
          end
        else
          entry.stage.visible = true
          entry.stage.x, entry.stage.y = 512, 300
        end
      end
    end
  end

  for id, entry in pairs(s.hotSpots) do
    if not seen[id] then
      if entry.stage and entry.stage.alive then
        entry.stage:remove()
      end
      s.hotSpots[id] = nil
    end
  end
end

-- --- Lifecycle ------------------------------------------------------------------------------------------------------

function objectives.attach(screen, radarStage)
  objectives.detach()
  if not screen or not screen.alive then
    return false
  end
  local indStage = screen:find("main.objectiveIndicatorStage")
  if indStage then
    indStage:loadMovie("tacticalhudobjectiveindicatorstage")
  end
  local radarObjStage = radarStage and radarStage:find("panel.objectiveStage")
  if radarObjStage then
    if radarObjStage:loadMovie("ig_radarobjectiveslayer") then
      radarObjStage.visible = true
      local sizer = radarObjStage:child("sizer")
      if sizer then
        sizer.visible = false
      end
    end
  end
  s = {
    screen = screen,
    indStage = indStage,
    popUpMeta = screen:find("main.popUpMetaStage"),
    overlayStage = screen:child("drawableOverlayStage"),
    radarObjStage = radarObjStage,
    banner = nil,
    indicators = {},
    hotSpots = {},
  }
  return true
end

function objectives.update(ms)
  if not s or not s.screen.alive then
    return
  end
  local tut = game.tutorial and game.tutorial()
  if not tut or not tut.active then
    if s.banner then
      closeBanner()
    end
    if next(s.indicators) then
      clearIndicators()
    end
    if next(s.hotSpots) then
      clearHotSpots()
    end
    return
  end
  updateBanners(tut.popups)
  updateIndicators(tut)
  updateHotSpots(tut)
end

function objectives.detach()
  if s then
    closeBanner()
    clearIndicators()
    clearHotSpots()
  end
  s = nil
end

-- Test / inspection helpers
function objectives.banner()
  return s and s.banner and s.banner.stage or nil
end

function objectives.indicator(id)
  return s and s.indicators and s.indicators[id] or nil
end

function objectives.hotSpot(id)
  return s and s.hotSpots and s.hotSpots[id] and s.hotSpots[id].stage or nil
end

return objectives
