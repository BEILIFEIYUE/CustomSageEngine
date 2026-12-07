-- hud/helpbox.lua -- OpenCNC (E182 12-07, the interface package no. 6: claude_docs/pkg_ui_1206.md; the playtest 12-06 issue 11,
-- PT6-C1 / R47D-12): Red Alert 3's tooltip, the movie "helpbox" (data\aptui, the user's Apt.big) that hud/tactical.lua loads into
-- TacticalHUD's "main.helpBox" layer (depth 27, over the rest; its coordinates the HUD's, 1365 x 768).
--
-- The movie: "box" (its character 107) with "background" (a BlackRectangle at 65 %), "contentSizer", "contentStage" (what is
-- shown goes in it), "frameTop", "frameLeft", "frameRight", "frameBottom" (lines of one unit). Its script sized them; done here.
-- What is shown is a list of the movie's exports, its help blocks (r47_result_D-cont 2.1, E2), one under the other, in the order
-- the user's screenshots of 12-06 show (E3: 01 the portrait, 03 a building that needs another, 04 / 05 a building, 07 / 08 the
-- power meter):
--   a GameObject (a build button)   UnitTitle; HelpPrerequisites when it needs what the player has not, else HelpCost and
--                                   HelpBuildTime side by side; HelpUnitTypeDescription; UnitDescription
--   a GameObject (the portrait)     UnitTitle; HelpUnitTypeDescription; UnitDescription
--   an upgrade's button             UnitTitle; HelpCost and HelpBuildTime; HelpUnitTypeDescription; UnitDescription
--   an ability, a protocol          CommandHelpTitle (at its kind's frame: Instant, Toggle, Targeted); HelpUnitTypeDescription;
--                                   CommandHelpDescription (STAND-IN: the order as the build buttons', E0)
--   the power meter                 HelpEnergyMeter (TOOLTIP:EnergyMeterProductionLabel / ConsumptionLabel, the two numbers)
-- No hot key is shown (the screenshots show none; "_noHotKey"); HelpEnergy, HelpInstructions, HelpPlayerName are not used (when the
-- original shows them: E0, round 49).
-- The box shows ToolTipDelay milliseconds after the mouse came onto the thing (the options' GAME_TOOLTIP_DELAY; the time the
-- interface is given, as the original's timeGetTime: not the game's; <= 0 at once: A7A5E0 / A7A570, E2) and goes when it leaves.
-- Its top right corner at the place the thing gives (its panel's HelpBoxSite: the build buttons' "buttonHelpSite" (at the button's
-- top), the selection panel's "portraitHelpSite" / "helpSite0", the sidebar's "energyMeterHelpSite"), its top left beside the
-- protocol bar's buttons; inside the window (STAND-IN: where the original's script puts it, E0; checked on the screenshots).
--
-- helpbox.attach(stage), helpbox.detach(), helpbox.update(ms) (hud/tactical.lua); helpbox.enter(obj, provider) when the mouse
-- comes onto obj, helpbox.leave(obj) when it goes (provider() -> a spec, nil for none; asked when the box is due and each update
-- while it shows); helpbox.hide(). Specs: helpbox.objectSpec(template, opts), helpbox.commandSpec(button, category),
-- helpbox.meterSpec(); anchor = helpbox.siteAnchor(site) / helpbox.besideAnchor(obj). For tests: helpbox.shown() -> the spec
-- shown (nil: none), helpbox.blocks() -> the exports shown, in order, helpbox.box() -> the box.

local ui = require("ui")

local helpbox = {}

-- the box and its blocks, in the movie's units (the HUD's); the movie's own sizes where it has them (the title's sizer 21, the
-- cost's and the time's 22, a prerequisite 22 under the heading's 21, the meter 50), the rest measured on the screenshots (about
-- 1.5 window pixels a unit there; E3, STAND-IN: pkg_ui_1206.md 2.3)
local WIDTH = 204            -- (03 / 05: 307 pixels; the descriptions' field 198 wide at 4)
local METER_WIDTH = 110      -- (07 / 08: 165)
local FRAME = 1              -- (its lines)
local TITLE = 21
local ROW = 22               -- HelpCost, HelpBuildTime, a ChecklistItem
local HEADING = 21           -- HelpPrerequisites: its items under it
local TIME_X = 62            -- HelpBuildTime beside HelpCost (05: its clock 101 pixels in)
local LINE = 14              -- a line of 12-unit text (05: 21 pixels apart)
local TEXT_EXTRA = 2         -- a text block over its lines
local METER = 52
local BOTTOM = 1             -- under the last block
local EDGE = 2               -- from the window's edge
local STAGE_W, STAGE_H = 1365, 768

local TITLE_BAND = 0x224656  -- (the title's band on every screenshot: 34, 70, 86; the movie's is black, its script colours it)
local CANT_AFFORD = 0xFF0000 -- (04: the cost in red while the money is short)

local s = nil

local function atDepth(obj, depth)
  for _, c in ipairs(obj:children()) do
    if c.depth == depth then
      return c
    end
  end
  return nil
end

local function str(key)
  if not key or key == "" then
    return nil
  end
  return ui.string(key) or key
end

-- how long the mouse waits (the options' ToolTipDelay, milliseconds)
-- (E193 12-07: without graphics game.options() reads the display's modes and fails (RA3Options::begin): none then, 0 ms)
local function delay()
  if game.launch and game.launch().headless then
    return 0
  end
  local ok, options = pcall(game.options)
  local o = ok and options and options.GAME_TOOLTIP_DELAY
  local v = o and (o.saved or o.value)
  return tonumber(v) or 0
end

function helpbox.attach(stage)
  s = nil
  local box = stage and stage:child("box")
  if not box then
    return false
  end
  s = { stage = stage, box = box, content = box:child("contentStage"), background = box:child("background"),
        frames = { top = box:child("frameTop"), left = box:child("frameLeft"), right = box:child("frameRight"),
                   bottom = box:child("frameBottom") },
        blocks = {}, clock = 0 }
  if not s.content then
    s = nil
    return false
  end
  box.visible = false
  local sizer = box:child("contentSizer")
  if sizer then
    sizer.visible = false
  end
  -- (the content stage's own: a dot of white at 70 %, the movie's placeholder)
  for _, c in ipairs(s.content:children()) do
    if not c.dynamic then
      c.visible = false
    end
  end
  s.content.x, s.content.y = FRAME, FRAME
  return true
end

function helpbox.detach()
  if s then
    helpbox.hide()
  end
  s = nil
end

local function clear()
  for _, b in ipairs(s.blocks) do
    if b.object.alive then
      b.object:remove()
    end
  end
  s.blocks = {}
end

local function find(block, path)
  local o = block:find(path)
  return o and o.kind == "text" and o or nil
end

local function setText(field, text)
  if field and field.text ~= text then
    field.text = text or ""
  end
end

-- lines a text takes in a field of 12-unit text 198 wide: what it took when drawn (its textHeight), else counted (a wide
-- character (three bytes in UTF-8 or more: Chinese, Japanese) 12 units, the rest 6; STAND-IN for a text not drawn yet)
local function linesOf(field, text)
  local h = field and field.textHeight
  if h and h > 0 then
    return math.max(1, math.floor((h - 4) / LINE + 0.5))
  end
  local width, i, n = 0, 1, #(text or "")
  while i <= n do
    local c = text:byte(i)
    local len = c >= 0xF0 and 4 or c >= 0xE0 and 3 or c >= 0xC0 and 2 or 1
    width = width + (len >= 3 and 12 or 6)
    i = i + len
  end
  return math.max(1, math.ceil(width / 194))
end

local function add(export, name)
  local o = s.content:attach(export, name, #s.blocks * 2 + 2)
  if not o then
    return nil
  end
  local b = { object = o, export = export }
  s.blocks[#s.blocks + 1] = b
  return b
end

-- a block of text: its field and its height (its lines)
local function textBlock(export, frame, text, color)
  local b = add(export, "b" .. (#s.blocks + 1))
  if not b then
    return
  end
  if frame then
    b.object:gotoAndStop(frame)
  end
  b.field = find(b.object, "text.field")
  setText(b.field, text)
  if b.field and color then
    b.field.textColor = color
  end
  b.text = text
  b.height = function()
    -- (E193 12-07) once drawn, the field's own height (window pixels, the HUD fitted to the window: back to its units); our
    -- font's lines are taller than the screenshots' 14 (calibration e193: 3 lines 52 pixels at 1280 x 720)
    local h = b.field and b.field.textHeight
    if h and h > 0 then
      local W, H = ui.viewport()
      local k = math.min(W / STAGE_W, H / STAGE_H)
      if k > 0 then
        return math.ceil(h / k)
      end
    end
    return linesOf(b.field, b.text) * LINE + TEXT_EXTRA
  end
end

local function titleBlock(export, frame, text, width)
  local b = add(export, "b" .. (#s.blocks + 1))
  if not b then
    return
  end
  b.object:gotoAndStop(frame)
  local mc = b.object:child("textMC")
  if mc then
    mc:gotoAndStop("_noHotKey")
  end
  setText(find(b.object, "textMC.titleText.field"), text)
  local band = b.object:child("background")
  if band then
    band.scaleX = width / 100
    band.color = TITLE_BAND
  end
  b.height = function()
    return TITLE
  end
end

local function costBlocks(spec)
  local cost = add("HelpCost", "cost")
  if cost then
    local f = find(cost.object, "textClip.field")
    setText(f, tostring(spec.cost))
    if f then
      f.textColor = spec.afford == false and CANT_AFFORD or nil
    end
    cost.height = function()
      return ROW
    end
  end
  if spec.time then
    local t = add("HelpBuildTime", "time")
    if t then
      local secs = math.floor(spec.time + 0.5)
      setText(find(t.object, "textClip.field"), string.format("%d:%02d", math.floor(secs / 60), secs % 60))
      t.beside = true
      t.x = TIME_X
    end
  end
end

local function prereqBlock(spec)
  local b = add("HelpPrerequisites", "prereqs")
  if not b then
    return
  end
  local heading = b.object:child("headingClip")
  if heading and heading.kind == "text" then
    setText(heading, ui.string("TOOLTIP:PrerequisiteHeading") or "Requires:")
  end
  local items = b.object:child("items")
  for i, p in ipairs(spec.prereqs) do
    local item = items and items:attach("ChecklistItem", "item" .. i, i * 2)
    if item then
      item.y = (i - 1) * ROW
      local text = item:child("textClip")
      if text and text.kind == "text" then
        setText(text, p.text)
      end
      local check = item:child("checkbox")
      if check then
        check:gotoAndStop(p.met and "_checked" or "_unchecked")
      end
    end
  end
  b.height = function()
    return HEADING + ROW * #spec.prereqs + 1
  end
end

local function meterBlock(spec)
  local b = add("HelpEnergyMeter", "meter")
  if not b then
    return
  end
  local o = b.object
  local function field(name, text)
    local f = o:child(name)
    if f and f.kind == "text" then
      setText(f, text)
    end
    return f
  end
  field("productionLabelField", ui.string("TOOLTIP:EnergyMeterProductionLabel") or "Energy Production:")
  field("consumptionLabelField", ui.string("TOOLTIP:EnergyMeterConsumptionLabel") or "Energy Consumption:")
  for _, name in ipairs({ "productionValueField", "consumptionValueField" }) do
    local f = field(name, tostring(name == "productionValueField" and spec.production or spec.consumption))
    if f then
      f.x = METER_WIDTH - 2 * FRAME - 4 - 47    -- (right-aligned, the box as narrow as 07's)
    end
  end
  local back = o:child("background")
  if back then
    back.scaleX = (METER_WIDTH - 2 * FRAME) / 100
  end
  b.height = function()
    return METER
  end
end

-- the blocks of a spec, made anew
local function build(spec)
  clear()
  local inner = (spec.kind == "meter" and METER_WIDTH or WIDTH) - 2 * FRAME
  if spec.kind == "meter" then
    meterBlock(spec)
  elseif spec.kind == "command" then
    titleBlock("CommandHelpTitle", spec.category or "None", spec.title, inner)
  else
    titleBlock("UnitTitle", "NotAmphibious", spec.title, inner)
  end
  if spec.kind ~= "meter" then
    if spec.prereqs and #spec.prereqs > 0 then
      prereqBlock(spec)
    elseif spec.cost then
      costBlocks(spec)
    end
    if spec.type then
      textBlock("HelpUnitTypeDescription", nil, spec.type)
    end
    if spec.description then
      if spec.kind == "command" then
        textBlock("CommandHelpDescription", "None", spec.description)
      else
        textBlock("UnitDescription", "NotAmphibious", spec.description)
      end
    end
    if spec.hint then
      textBlock("HelpAcquireHint", nil, spec.hint)
    end
  end
end

-- the blocks one under the other (HelpBuildTime beside HelpCost), the box around them; its size
local function layout(spec)
  local y, last = 0, 0
  for _, b in ipairs(s.blocks) do
    if b.beside then
      b.object.x, b.object.y = b.x, last
    else
      b.object.x, b.object.y = 0, y
      last = y
      y = y + (b.height and b.height() or 0)
    end
  end
  local w = spec.kind == "meter" and METER_WIDTH or WIDTH
  local h = y + 2 * FRAME + BOTTOM
  local f = s.frames
  if s.background then
    s.background.scaleX, s.background.scaleY = w / 100, h / 100
  end
  if f.top then
    f.top.x, f.top.y, f.top.scaleX = 0, 0, w / 20
  end
  if f.bottom then
    f.bottom.x, f.bottom.y, f.bottom.scaleX = 0, h - FRAME, w / 20
  end
  if f.left then
    f.left.x, f.left.y, f.left.scaleY = 0, 0, h / 20
  end
  if f.right then
    f.right.x, f.right.y, f.right.scaleY = w - FRAME, 0, h / 20
  end
  return w, h
end

-- the box at its anchor (window pixels: { x, y, corner = "topRight" | "topLeft" }), inside the window
local function place(w, h, anchor)
  local W, H = ui.viewport()
  local k = math.min(W / STAGE_W, H / STAGE_H)
  if k <= 0 then
    return
  end
  local ox, oy = (W - STAGE_W * k) / 2, (H - STAGE_H * k) / 2
  local ax, ay = (anchor.x - ox) / k, (anchor.y - oy) / k
  local x = anchor.corner == "topLeft" and ax or ax - w
  local y = ay
  local minX, maxX = -ox / k + EDGE, (W - ox) / k - EDGE
  local minY, maxY = -oy / k + EDGE, (H - oy) / k - EDGE
  x = math.max(minX, math.min(x, maxX - w))
  y = math.max(minY, math.min(y, maxY - h))
  s.box.x, s.box.y = x, y
end

local function keyOf(spec)
  local parts = { spec.kind or "", spec.title or "", spec.category or "", tostring(spec.cost), tostring(spec.afford),
                  tostring(spec.time), spec.type or "", spec.description or "", spec.hint or "", tostring(spec.production),
                  tostring(spec.consumption) }
  for _, p in ipairs(spec.prereqs or {}) do
    parts[#parts + 1] = (p.text or "") .. (p.met and "+" or "-")
  end
  return table.concat(parts, "|")
end

local function showSpec(spec)
  local key = keyOf(spec)
  if key ~= s.key then
    s.key = key
    build(spec)
  end
  s.shown = spec
  local w, h = layout(spec)
  if spec.anchor then
    place(w, h, spec.anchor)
  end
  s.box.visible = true
end

function helpbox.hide()
  if not s then
    return
  end
  s.owner, s.provider, s.shown = nil, nil, nil
  s.box.visible = false
end

function helpbox.enter(obj, provider)
  if not s or not obj then
    return
  end
  s.owner, s.ownerId, s.provider, s.since = obj, obj.id, provider, s.clock
  s.shown = nil
  s.box.visible = false
  if delay() <= 0 then
    helpbox.update(0)
  end
end

function helpbox.leave(obj)
  if s and obj and s.ownerId == obj.id then
    helpbox.hide()
  end
end

function helpbox.update(ms)
  if not s or not s.box.alive then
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
  if s.clock - s.since < delay() then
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

-- --- specs ---------------------------------------------------------------------------------------

-- where a HelpBoxSite is in the window (the middle of its marker), its top right corner there
-- (E193 12-07) a site whose marker draws nothing has no bounds: its origin then, through its parents (x, y, scale; no rotation)
-- to the movie's root (the HUD's units), into the window as the HUD is fitted (place's rule)
local function origin(obj)
  local x, y, o = 0, 0, obj
  while o and o.alive do
    local p = o.parent
    if not p then
      break
    end
    x, y = o.x + x * (o.scaleX or 1), o.y + y * (o.scaleY or 1)
    o = p
  end
  local W, H = ui.viewport()
  local k = math.min(W / STAGE_W, H / STAGE_H)
  return (W - STAGE_W * k) / 2 + x * k, (H - STAGE_H * k) / 2 + y * k
end

function helpbox.siteAnchor(site, y)
  if not site or not site.alive then
    return nil
  end
  local x0, y0, x1, y1 = site:bounds()
  if not x0 then
    local ox, oy = origin(site)
    return { x = ox, y = y or oy, corner = "topRight" }
  end
  return { x = (x0 + x1) / 2, y = y or (y0 + y1) / 2, corner = "topRight" }
end

-- beside an object of the window (the protocol bar's buttons: right of it, at its top; STAND-IN, E0)
function helpbox.besideAnchor(obj)
  local x0, y0, x1, y1
  if obj and obj.alive then
    x0, y0, x1, y1 = obj:bounds()
  end
  if not x0 then
    return nil
  end
  return { x = x1 + 4, y = y0, corner = "topLeft" }
end

local function me()
  local id = game.localPlayer()
  return id and game.player(id)
end

-- a GameObject's: opts.build (a build button: what it needs, else its cost and time), opts.cost (what it costs the player)
function helpbox.objectSpec(name, opts)
  local t = name and game.template(name)
  if not t then
    return nil
  end
  opts = opts or {}
  local spec = { kind = "object", title = t.displayName, type = str(t.typeDescription), description = str(t.description) }
  if opts.build then
    if t.prereqMet == false and t.prerequisites and #t.prerequisites > 0 then
      spec.prereqs = {}
      for _, p in ipairs(t.prerequisites) do
        spec.prereqs[#spec.prereqs + 1] = { text = p.displayName or p.name, met = p.met }
      end
    else
      spec.cost = opts.cost or t.cost or 0
      local p = me()
      spec.afford = not p or (p.money or 0) >= spec.cost
      spec.time = t.buildTime
    end
  end
  return spec
end

-- an upgrade's button on the build bar (its LogicCommand's button: title, description, typeDescription; its cost, its time)
function helpbox.upgradeSpec(cmd)
  if not cmd then
    return nil
  end
  local spec = { kind = "object", title = str(cmd.title) or cmd.name, type = str(cmd.typeDescription),
                 description = str(cmd.description) }
  if cmd.cost then
    spec.cost = cmd.cost
    local p = me()
    spec.afford = not p or (p.money or 0) >= cmd.cost
    spec.time = cmd.buildTime
  end
  return spec
end

-- an ability's or a protocol's button (game.abilities' / game.powerButton's: title, description, typeDescription), its kind
function helpbox.commandSpec(button, category)
  if not button then
    return nil
  end
  return { kind = "command", title = str(button.title), category = category or "None", type = str(button.typeDescription),
           description = str(button.description) }
end

function helpbox.meterSpec()
  local p = me()
  if not p then
    return nil
  end
  return { kind = "meter", production = p.powerProduced or 0, consumption = p.powerConsumed or 0 }
end

-- for tests
function helpbox.shown()
  return s and s.box.visible and s.shown or nil
end

function helpbox.blocks()
  local out = {}
  for _, b in ipairs(s and s.blocks or {}) do
    out[#out + 1] = b.export
  end
  return out
end

function helpbox.box()
  return s and s.box
end

-- the texts shown, by block (tests): { export, text }
function helpbox.texts()
  local out = {}
  for _, b in ipairs(s and s.blocks or {}) do
    local f = b.field or find(b.object, "textMC.titleText.field") or find(b.object, "textClip.field")
    out[#out + 1] = { export = b.export, text = f and f.text or nil, height = b.height and b.height() or nil,
                      textHeight = f and f.textHeight or nil }
  end
  return out
end

return helpbox
