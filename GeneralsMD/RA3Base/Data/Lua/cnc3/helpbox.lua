-- cnc3/helpbox.lua -- C&C3: Tiberium Wars & Kane's Wrath in-game tooltip (HelpBox.apt in main.helpBox).

local ui = require("ui")
local widgets = require("cnc3.widgets")

local helpbox = {}

local STAGE_W, STAGE_H = 1024, 768
local BOX_WIDTH = 206
local METER_WIDTH = 148
local MARGIN = 5
local CORNER = 4
local EDGE_SPAN = 3
local TITLE_H = 21
local ROW_H = 22
local HEADING_H = 21
local TIME_X = 68
local ENERGY_X = 134
local LINE_H = 15
local TEXT_EXTRA = 3
local METER_H = 44
local SCREEN_PAD = 2

local ACQUIRED_COLOR = 0x00FF00
local NOT_ACQUIRED_COLOR = 0xFFFF00

local s = nil

local function str(key)
  if not key or key == "" then
    return nil
  end
  local clean = tostring(key):gsub("^%$", "")
  local got = ui.string(clean)
  if got and got ~= "" then
    return (got:gsub("[\r\n]+$", ""))
  end
  if clean:find(":", 1, true) then
    return widgets.str(clean, nil)
  end
  return key
end

local function delayMs()
  if game.launch and game.launch().headless then
    return 0
  end
  local ok, opts = pcall(game.options)
  local o = ok and opts and opts.GAME_TOOLTIP_DELAY
  local v = o and (o.saved or o.value)
  return tonumber(v) or 0
end

local function findText(clip, path)
  if not clip or not clip.alive then
    return nil
  end
  local o = path and clip:find(path) or clip
  if o and o.kind == "text" then
    return o
  end
  if o and o.kind == "movieclip" then
    for _, c in ipairs(o:children()) do
      if c.kind == "text" then
        return c
      end
    end
  end
  return nil
end

local function setText(field, text)
  if not field or not field.alive or field.kind ~= "text" then
    return
  end
  local out = (text or ""):gsub("\t", "  ")
  if out ~= "" and not out:find("&[Oo]utline$") and not out:find("&[Dd]rop[Ss]hadow$") then
    out = out .. "&Outline"
  end
  if field.text ~= out then
    field.text = out
  end
end

local function me()
  local id = game.localPlayer()
  return id and game.player(id) or nil
end

function helpbox.attach(stage, skinFn)
  helpbox.detach()
  local box = stage and stage.alive and stage:child("box")
  if not box then
    return false
  end
  local content = box:child("contentStage")
  if not content then
    return false
  end
  s = {
    stage = stage,
    box = box,
    skin = skinFn,
    content = content,
    background = box:child("background"),
    frames = {
      tl = box:child("frameTopLeft"),
      t  = box:child("frameTop"),
      tr = box:child("frameTopRight"),
      l  = box:child("frameLeft"),
      bl = box:child("frameBottomLeft"),
      r  = box:child("frameRight"),
      br = box:child("frameBottomRight"),
      b  = box:child("frameBottom"),
    },
    blocks = {},
    clock = 0,
  }
  if skinFn then
    skinFn(box)
  end
  box.visible = false
  for _, c in ipairs(content:children()) do
    if not c.dynamic then
      c.visible = false
    end
  end
  content.x, content.y = MARGIN, MARGIN
  return true
end

function helpbox.detach()
  if s then
    helpbox.hide()
  end
  s = nil
end

local function clearBlocks()
  if not s then
    return
  end
  for _, b in ipairs(s.blocks) do
    if b.object and b.object.alive then
      b.object:remove()
    end
  end
  s.blocks = {}
end

local function addBlock(exportName, instName)
  local o = s.content:attach(exportName, instName or ("b" .. tostring(#s.blocks + 1)), #s.blocks * 2 + 2)
  if not o then
    return nil
  end
  if s.skin then
    s.skin(o)
  end
  local b = { object = o, export = exportName }
  s.blocks[#s.blocks + 1] = b
  return b
end

local function estimateLines(field, text)
  local h = field and field.textHeight
  if h and h > 0 then
    return math.max(1, math.floor((h - 4) / LINE_H + 0.5))
  end
  local width, i, n = 0, 1, #(text or "")
  local lines = 1
  while i <= n do
    local c = text:byte(i)
    local len = c >= 0xF0 and 4 or c >= 0xE0 and 3 or c >= 0xC0 and 2 or 1
    if c == 10 then
      lines = lines + math.max(0, math.ceil(width / 192) - 1) + 1
      width = 0
    else
      width = width + (len >= 3 and 12 or 6)
    end
    i = i + len
  end
  return math.max(1, lines - 1 + math.ceil(width / 192))
end

local function textBlock(exportName, text, color)
  if not text or text == "" then
    return nil
  end
  local b = addBlock(exportName)
  if not b then
    return nil
  end
  b.field = findText(b.object, "text.field")
  setText(b.field, text)
  if b.field and color then
    b.field.textColor = color
  end
  b.text = text
  b.height = function()
    local h = b.field and b.field.textHeight
    if h and h > 0 then
      return math.ceil(h)
    end
    return estimateLines(b.field, b.text) * LINE_H + TEXT_EXTRA
  end
  return b
end

local function titleBlock(title, hotKey)
  if hotKey and hotKey ~= "" then
    local b = addBlock("CommandHelpTitle")
    if b then
      b.object:gotoAndStop(1)
      local tf = findText(b.object, "titleText.field")
      local hf = findText(b.object, "hotKeyText.field")
      setText(tf, title or "")
      setText(hf, hotKey)
      local hotClip = b.object:child("hotKeyText")
      b.place = function()
        if not hotClip or not hotClip.alive then
          return
        end
        local tw = tf and tf.textWidth
        if not tw or tw <= 0 then
          tw = 0
          for _, code in utf8.codes(title or "") do
            tw = tw + (code >= 0x2E80 and 14 or 7)
          end
        end
        hotClip.x = 4 + tw + 8
      end
      b.height = function() return TITLE_H end
      return b
    end
  end
  local b = addBlock("HelpTitle")
  if not b then
    b = addBlock("CommandHelpTitle")
    if b then
      b.object:gotoAndStop("_noHotKey")
    end
  end
  if b then
    setText(findText(b.object, "titleText.field"), title or "")
    b.height = function() return TITLE_H end
  end
  return b
end

local function costBlocks(spec)
  local cost = addBlock("HelpCost", "cost")
  if cost then
    cost.object:gotoAndStop(spec.afford == false and "_cantAfford" or "_canAfford")
    local f = findText(cost.object, "textClip.field")
    setText(f, tostring(spec.cost or 0))
    if f then
      f.textColor = spec.afford == false and 0xFF3333 or 0xFFFFFF
    end
    local bg = cost.object:child("background")
    if bg then
      bg.visible = false
    end
    cost.height = function() return ROW_H end
  end
  if spec.time then
    local t = addBlock("HelpBuildTime", "time")
    if t then
      t.object:gotoAndStop("_normal")
      local secs = math.max(0, math.floor((spec.time or 0) + 0.5))
      setText(findText(t.object, "textClip.field"), string.format("%d:%02d", math.floor(secs / 60), secs % 60))
      local bg = t.object:child("background")
      if bg then
        bg.visible = false
      end
      t.beside = true
      t.x = TIME_X
    end
  end
  if spec.energy and spec.energy > 0 then
    local e = addBlock("HelpEnergy", "energy")
    if e then
      e.object:gotoAndStop(spec.energyAfford == false and "_cantAfford" or "_canAfford")
      local ef = findText(e.object, "textClip.field")
      setText(ef, tostring(spec.energy))
      if ef then
        ef.textColor = spec.energyAfford == false and 0xFF3333 or 0xFFFFFF
      end
      local bg = e.object:child("background")
      if bg then
        bg.visible = false
      end
      e.beside = true
      e.x = ENERGY_X
    end
  end
end

local function prereqBlock(spec)
  local b = addBlock("HelpPrerequisites", "prereqs")
  if not b then
    return
  end
  local heading = b.object:child("headingClip")
  if heading and heading.kind == "text" then
    setText(heading, str("TOOLTIP:PrerequisiteHeading") or "Requires:")
  end
  local items = b.object:child("items")
  for i, p in ipairs(spec.prereqs) do
    local item = items and items:attach("ChecklistItem", "item" .. i, i * 2)
    if item then
      item.y = (i - 1) * ROW_H
      local tc = item:child("textClip")
      if tc and tc.kind == "text" then
        setText(tc, p.text or "")
      end
      local cb = item:child("checkbox")
      if cb then
        cb:gotoAndStop(p.met and "_checked" or "_unchecked")
      end
    end
  end
  b.height = function()
    return HEADING_H + ROW_H * #spec.prereqs + 2
  end
end

local function meterBlock(spec)
  local b = addBlock("HelpEnergyMeter", "meter")
  if not b then
    return
  end
  local o = b.object
  local pLbl = findText(o, "productionLabelField")
  local cLbl = findText(o, "consumptionLabelField")
  local pVal = findText(o, "productionValueField")
  local cVal = findText(o, "consumptionValueField")
  setText(pLbl, str("TOOLTIP:EnergyMeterProductionLabel") or "Power:")
  setText(cLbl, str("TOOLTIP:EnergyMeterConsumptionLabel") or "Drain:")
  setText(pVal, tostring(spec.production or 0))
  setText(cVal, tostring(spec.consumption or 0))
  b.place = function()
    local function wOf(f)
      local w = f and f.textWidth
      if w and w > 0 then
        return w
      end
      local t = (f and f.text or ""):gsub("&[Oo]utline$", "")
      local est = 0
      for _, code in utf8.codes(t) do
        est = est + (code >= 0x2E80 and 14 or 8)
      end
      return est
    end
    local lw = math.max(wOf(pLbl), wOf(cLbl))
    local vw = math.max(wOf(pVal), wOf(cVal))
    local labelRight = 4 + lw
    local valRight = labelRight + 8 + vw
    if pLbl and pLbl.alive then pLbl.x = labelRight - 96 end
    if cLbl and cLbl.alive then cLbl.x = labelRight - 96 end
    if pVal and pVal.alive then pVal.x = valRight - 45 end
    if cVal and cVal.alive then cVal.x = valRight - 45 end
    b.width = math.max(METER_WIDTH, math.ceil(MARGIN * 2 + valRight + 6))
  end
  b.height = function()
    return METER_H
  end
end

local function buildBlocks(spec)
  clearBlocks()
  if spec.kind == "meter" then
    meterBlock(spec)
    return
  end
  titleBlock(spec.title, spec.hotKey)
  if spec.acquired ~= nil and spec.acquiredText then
    textBlock("HelpAcquireHint", spec.acquiredText, spec.acquired and ACQUIRED_COLOR or NOT_ACQUIRED_COLOR)
  end
  if spec.prereqs and #spec.prereqs > 0 then
    prereqBlock(spec)
  elseif spec.cost ~= nil then
    costBlocks(spec)
  end
  if spec.type and spec.type ~= "" then
    textBlock("HelpUnitTypeDescription", spec.type)
  end
  if spec.description and spec.description ~= "" then
    textBlock("CommandHelpDescription", spec.description)
  end
  if spec.hint and spec.hint ~= "" then
    textBlock("HelpAcquireHint", spec.hint)
  end
end

local function layoutBox(spec)
  s.content.x, s.content.y = MARGIN, MARGIN
  local y, lastY = 0, 0
  for _, b in ipairs(s.blocks) do
    if b.place then
      b.place()
    end
    if b.beside then
      b.object.x, b.object.y = b.x, lastY
    else
      b.object.x, b.object.y = 0, y
      lastY = y
      y = y + (b.height and b.height() or 0)
    end
  end
  local w = spec.kind == "meter" and METER_WIDTH or BOX_WIDTH
  for _, b in ipairs(s.blocks) do
    if b.width and b.width > w then
      w = b.width
    end
    local tw = b.field and b.field.alive and b.field.textWidth
    if tw and MARGIN * 2 + 8 + tw > w then
      w = math.min(280, math.ceil(MARGIN * 2 + 8 + tw))
    end
  end
  local h = math.max(16, y + MARGIN * 2)
  if s.background and s.background.alive then
    s.background.x, s.background.y = 0, 0
    s.background.scaleX = w / 100
    s.background.scaleY = h / 100
  end
  local f = s.frames
  local horzSpan = math.max(1, w - CORNER * 2)
  local vertSpan = math.max(1, h - CORNER * 2)
  local rightX = w - CORNER
  local bottomY = h - CORNER
  if f.tl and f.tl.alive then f.tl.x, f.tl.y = 0, 0 end
  if f.tr and f.tr.alive then f.tr.x, f.tr.y = rightX, 0 end
  if f.bl and f.bl.alive then f.bl.x, f.bl.y = 0, bottomY end
  if f.br and f.br.alive then f.br.x, f.br.y = rightX, bottomY end
  if f.t and f.t.alive then
    f.t.x, f.t.y = CORNER, 0
    f.t.scaleX = horzSpan / EDGE_SPAN
  end
  if f.b and f.b.alive then
    f.b.x, f.b.y = CORNER, bottomY
    f.b.scaleX = horzSpan / EDGE_SPAN
  end
  if f.l and f.l.alive then
    f.l.x, f.l.y = 0, CORNER
    f.l.scaleY = vertSpan / EDGE_SPAN
  end
  if f.r and f.r.alive then
    f.r.x, f.r.y = rightX, CORNER
    f.r.scaleY = vertSpan / EDGE_SPAN
  end
  return w, h
end

local function placeBox(w, h, anchor)
  local vw, vh = ui.viewport()
  if not vw or not vh or vw <= 0 or vh <= 0 then
    return
  end
  local k = math.min(vw / STAGE_W, vh / STAGE_H)
  if k <= 0 then
    return
  end
  local ox, oy = (vw - STAGE_W * k) * 0.5, (vh - STAGE_H * k) * 0.5
  local ax, ay = (anchor.x - ox) / k, (anchor.y - oy) / k
  local horz, vert = anchor.horz, anchor.vert
  if not horz then
    horz = anchor.corner == "topLeft" and "left" or "right"
    vert = "top"
  end
  local x = horz == "left" and ax or horz == "right" and (ax - w) or (ax - w * 0.5)
  local y = vert == "top" and ay or vert == "bottom" and (ay - h) or (ay - h * 0.5)
  local minX = -ox / k + SCREEN_PAD
  local maxX = (vw - ox) / k - SCREEN_PAD
  local minY = -oy / k + SCREEN_PAD
  local maxY = (vh - oy) / k - SCREEN_PAD
  x = math.max(minX, math.min(x, maxX - w))
  y = math.max(minY, math.min(y, maxY - h))
  s.box.x, s.box.y = x, y
end

local function keyOf(spec)
  local parts = {
    spec.kind or "", spec.title or "", tostring(spec.cost), tostring(spec.afford),
    tostring(spec.time), tostring(spec.energy), tostring(spec.energyAfford),
    spec.type or "", spec.description or "", spec.hint or "",
    tostring(spec.production), tostring(spec.consumption),
    spec.hotKey or "", tostring(spec.acquired), spec.acquiredText or "",
  }
  for _, p in ipairs(spec.prereqs or {}) do
    parts[#parts + 1] = (p.text or "") .. (p.met and "+" or "-")
  end
  return table.concat(parts, "|")
end

local function showSpec(spec)
  local k = keyOf(spec)
  if k ~= s.key then
    s.key = k
    buildBlocks(spec)
  end
  s.shown = spec
  local w, h = layoutBox(spec)
  if spec.anchor then
    placeBox(w, h, spec.anchor)
  end
  s.box.visible = true
end

function helpbox.hide()
  if not s then
    return
  end
  s.owner, s.ownerId, s.provider, s.shown = nil, nil, nil, nil
  if s.box and s.box.alive then
    s.box.visible = false
  end
end

function helpbox.enter(obj, provider)
  if not s or not obj then
    return
  end
  s.owner, s.ownerId, s.provider, s.since = obj, obj.id, provider, s.clock
  s.shown = nil
  if s.box and s.box.alive then
    s.box.visible = false
  end
  if delayMs() <= 0 then
    helpbox.update(0)
  end
end

function helpbox.leave(obj)
  if s and obj and s.ownerId == obj.id then
    helpbox.hide()
  end
end

function helpbox.update(ms)
  if not s or not s.box or not s.box.alive then
    return
  end
  s.clock = s.clock + (ms or 0)
  if not s.owner then
    return
  end
  if not s.owner.alive or not s.owner.visible then
    helpbox.hide()
    return
  end
  if s.clock - s.since < delayMs() then
    return
  end
  local ok, spec = pcall(s.provider)
  if ok and spec then
    showSpec(spec)
  else
    s.shown = nil
    s.box.visible = false
  end
end

local function stageOriginToWindow(obj)
  local x, y, cur = 0, 0, obj
  while cur and cur.alive and cur.parent do
    x = cur.x + x * (cur.scaleX or 1)
    y = cur.y + y * (cur.scaleY or 1)
    cur = cur.parent
  end
  local vw, vh = ui.viewport()
  local k = math.min(vw / STAGE_W, vh / STAGE_H)
  return (vw - STAGE_W * k) * 0.5 + x * k, (vh - STAGE_H * k) * 0.5 + y * k
end

function helpbox.siteAnchor(site, overrideY)
  if not site or not site.alive then
    return nil
  end
  local p = site:params() or {}
  local horz, vert = p.horzAlignment or "right", p.vertAlignment or "top"
  local x0, y0, x1, y1 = site:bounds()
  if not x0 then
    local ox, oy = stageOriginToWindow(site)
    return { x = ox, y = overrideY or oy, corner = "topRight", horz = horz, vert = vert }
  end
  return { x = (x0 + x1) * 0.5, y = overrideY or (y0 + y1) * 0.5, corner = "topRight", horz = horz, vert = vert }
end

function helpbox.besideAnchor(obj, alignVert)
  if not obj or not obj.alive then
    return nil
  end
  local x0, y0, x1, y1 = obj:bounds()
  if not x0 then
    return nil
  end
  return {
    x = x1 + 4,
    y = alignVert == "bottom" and y1 or y0,
    corner = "topLeft",
    horz = "left",
    vert = alignVert or "top",
  }
end

function helpbox.hotKeyText(slot)
  if not slot then
    return nil
  end
  if game.hotKeyDisplay then
    local d = game.hotKeyDisplay(slot)
    if d and d ~= "" then
      return d
    end
  end
  if not game.hotKeys then
    return nil
  end
  for _, b in ipairs(game.hotKeys()) do
    if b.slot == slot and b.assigned ~= false and b.key and b.key ~= "" then
      local key = (b.ctrl and "Ctrl+" or "") .. (b.alt and "Alt+" or "") .. (b.shift and "Shift+" or "") .. b.key:gsub("^KEY_", "")
      local fmt = ui.string("TOOLTIP:HotKeyNameFormat") or "(%s)"
      local text = fmt:gsub("%%l?s", function() return key end, 1)
      return text
    end
  end
  return nil
end

function helpbox.objectSpec(name, opts)
  local t = name and game.template(name)
  if not t then
    return nil
  end
  opts = opts or {}
  local spec = {
    kind = "object",
    title = t.displayName or name,
    type = str(t.typeDescription),
    description = str(t.description),
    hotKey = opts.hotKeySlot and helpbox.hotKeyText(opts.hotKeySlot) or nil,
  }
  if opts.build then
    local list, anyUnmet = nil, false
    if opts.available ~= true and t.prerequisites and #t.prerequisites > 0 then
      list = {}
      for _, p in ipairs(t.prerequisites) do
        local met = p.met or (opts.producer and game.hasUpgrade and game.hasUpgrade(opts.producer, p.name) == true) or false
        if not met then
          anyUnmet = true
        end
        list[#list + 1] = { text = p.displayName or str(p.key) or p.name, met = met }
      end
    end
    if list and (opts.available == false or t.prereqMet == false or anyUnmet) then
      spec.prereqs = list
    else
      spec.cost = opts.cost or t.cost or 0
      local p = me()
      spec.afford = not p or (p.money or 0) >= spec.cost
      spec.time = t.buildTime
      if (t.energy or 0) < 0 then
        spec.energy = -t.energy
        spec.energyAfford = not p or ((p.powerProduced or 0) - (p.powerConsumed or 0)) >= spec.energy
      end
    end
  end
  return spec
end

function helpbox.upgradeSpec(cmd, hotKeySlot)
  if not cmd then
    return nil
  end
  local spec = {
    kind = "object",
    title = str(cmd.title) or cmd.name,
    type = str(cmd.typeDescription),
    description = str(cmd.description),
    hotKey = hotKeySlot and helpbox.hotKeyText(hotKeySlot) or nil,
  }
  if cmd.why == "already had" then
    spec.acquired = true
    spec.acquiredText = str("TOOLTIP:AlreadyPurchaseHeading") or "Already Purchased"
    return spec
  end
  if cmd.prerequisites and #cmd.prerequisites > 0 and cmd.prereqMet == false then
    local list, anyUnmet = {}, false
    for _, p in ipairs(cmd.prerequisites) do
      local met = p.met == true
      if not met then
        anyUnmet = true
      end
      list[#list + 1] = { text = str(p.key) or p.displayName or p.name, met = met }
    end
    if anyUnmet then
      spec.prereqs = list
      return spec
    end
  end
  if cmd.cost then
    spec.cost = cmd.cost
    local p = me()
    spec.afford = not p or (p.money or 0) >= cmd.cost
    spec.time = cmd.buildTime
  end
  return spec
end

function helpbox.commandSpec(button, hotKeySlot)
  if not button then
    return nil
  end
  return {
    kind = "command",
    title = str(button.title) or "",
    type = str(button.typeDescription),
    description = str(button.description),
    hotKey = hotKeySlot and helpbox.hotKeyText(hotKeySlot) or nil,
  }
end

function helpbox.panelSpec(titleKey, descriptionKey, hotKeySlot, fallbackTitle)
  return {
    kind = "command",
    title = str(titleKey) or fallbackTitle or titleKey,
    description = str(descriptionKey),
    hotKey = hotKeySlot and helpbox.hotKeyText(hotKeySlot) or nil,
  }
end

function helpbox.meterSpec()
  local p = me()
  if not p then
    return nil
  end
  return {
    kind = "meter",
    production = p.powerProduced or 0,
    consumption = p.powerConsumed or 0,
  }
end

function helpbox.shown()
  return s and s.box and s.box.alive and s.box.visible and s.shown or nil
end

return helpbox
