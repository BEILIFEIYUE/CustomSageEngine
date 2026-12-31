-- hud/helpbox.lua -- CustomSageEngine (E182 12-07, the interface package no. 6: claude_docs/pkg_ui_1206.md; the playtest 12-06 issue 11,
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
--
-- CustomSageEngine (E225 12-11, UI-1 "the help box": the playtest 12-09 issues 5, 6, 7, 9, 12, 16, 17, 37, 38; diag/e225; the game's own
-- movies = EA's listings (HelpBox.tac ...), E2; the user's screenshots 12-09, E3):
--   the box at its site as the movie's AlignVertically / AlignHorizontally put it, by the site's own vertAlignment /
--     horzAlignment (its construct event: site:params()): the selection panel's portraitHelpSite / helpSite0 bottom right (Q5),
--     the build list's buttonHelpSite, the bar's tabHelpSite / subTabHelpSite, the command mode bar's and the power meter's
--     top right, the protocol store's rows' top left (Q37), the experience panel's bottom left (issue 5; UI6-2's corner gone);
--   an ability's title band in its kind's colour, the kind's line under it (CommandHelpDescription at its kind:
--     $UNITABILITYCATEGORY:<kind>), its hot key after the title ("(F)": TOOLTIP:HotKeyNameFormat, the player's key) (Q16);
--   the panels' own boxes: helpbox.panelSpec (a tab, a sub-tab, sell / repair / the mission menu, the protocol store's button:
--     the data's MouseOverHelp, its hot key: Q7); an upgrade already had: HelpAcquireHint in green under its title, no cost
--     (Q9); a grey button's box (RA3Apt's hoverDisabled: Q9 / Q12, UI6-16);
--   a dialog's own box: helpbox.over(stage, w, h) / helpbox.back() (the protocol store loads its own: Q37).
-- Chinese broken between characters (issues 6 / 17: the box's height then follows the text) is the renderer's (RA3AptRender.cpp).

local ui = require("ui")

local helpbox = {}

-- the box and its blocks, in the movie's units (the HUD's); the movie's own sizes where it has them (the title's sizer 21, the
-- cost's and the time's 22, a prerequisite 22 under the heading's 21, the meter 50), the rest measured on the screenshots (about
-- 1.5 window pixels a unit there; E3, STAND-IN: pkg_ui_1206.md 2.3)
local WIDTH = 204            -- (03 / 05: 307 pixels; the descriptions' field 198 wide at 4; 206 with retail 5-unit contentLeftMargin)
local RETAIL_WIDTH = 206     -- (Empire Playtest-2 E8, HelpBox.apt char 107: contentLeftMargin 5 + contentSizer 196 + contentRightMargin 5)
local METER_WIDTH = 110      -- (07 / 08: 165)
local FRAME = 1              -- (its lines)
local CONTENT_LEFT = 5       -- (HelpBox.apt char 107: contentSizer & contentStage placed at tx = 5, ty = 1)
local TITLE = 21
local ROW = 22               -- HelpCost, HelpBuildTime, a ChecklistItem
local HEADING = 21           -- HelpPrerequisites: its items under it
local TIME_X = 62            -- HelpBuildTime beside HelpCost (05: its clock 101 pixels in)
local ENERGY_X = 132         -- HelpEnergy beside HelpBuildTime (0x00AD8B50 / HelpBox.swf)
local LINE = 14              -- a line of 12-unit text (05: 21 pixels apart)
local TEXT_EXTRA = 2         -- a text block over its lines
local METER = 52
-- CustomSageEngine (Playtest-6 #5) the meter's labels' left (the movie's labelX 4 + its content's 5 less our content's FRAME) and the
-- gap from a label's text to the widest number's (its margin 2 + the autoSize'd fields' gutters 4: E2)
local METER_LABEL_X = 8
local METER_GAP = 6
-- (E225 12-11 phase B: the pictures' last line on the frame) the box's bottom margin as HelpBox's contentBottomMargin: its height
-- 20 less contentSizer's bottom (1 + 14) = 5 with the frame's line (E2; was 1 + the frame, E182's STAND-IN)
local BOTTOM = 4             -- under the last block, above the frame's line
local EDGE = 2               -- from the window's edge
local STAGE_W, STAGE_H = 1365, 768

local TITLE_BAND = 0x224656  -- (the title's band on every screenshot: 34, 70, 86; the movie's is black, its script colours it)
local CANT_AFFORD = 0xFF0000 -- (04: the cost in red while the money is short)
-- CustomSageEngine (E225 12-11, UI-1) an ability's title band by its kind (Q16-1 Toggle (192, 92, 0), Q16-2 Instant (11, 137, 23): E3) =
-- the colour of its kind's line in the movie (CommandHelpDescription's characters 53 / 55 / 57: 0x0C8A18, 0xC15D00, 0xA60203, E2;
-- what colours the band is not in the movie: the engine's, E0); Targeted the same way: STAND-IN (no screenshot yet)
local CATEGORY_BAND = { Instant = 0x0C8A18, Toggle = 0xC15D00, Targeted = 0xA60203 }
local CATEGORY_LINE = 17.7   -- CommandHelpDescription at a kind: its text moved from 1 to 18.7, the kind's line over it (E2)
local ACQUIRED, NOT_ACQUIRED = 0x00FF00, 0xFFFF00   -- HelpAcquireHint's acquiredTextColor / notAcquiredTextColor (E2; Q9 green)
-- a title's hot key: hotKeyText's x = titleText.field's x (4) + its width (autoSize: the text's + 4) + spacing (hotKeyText's 109.95
-- less titleText's right, 100: 9.95), as CommandHelpTitle's / UnitTitle's script puts it (E2; Q16-1: 18 units after the text, E3)
local HOTKEY_FIELD_X, HOTKEY_GUTTERS, HOTKEY_SPACING = 4, 4, 9.95
local TITLE_LETTER = { wide = 14, narrow = 7 }   -- a title not drawn yet: its width counted (STAND-IN, the next frame has it)

local s = nil
local under = nil   -- (E225 12-11) the box given way to a dialog's own (helpbox.over), back with helpbox.back()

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

function helpbox.attach(stage, stageW, stageH)   -- (E225 12-11: its movie's stage, the HUD's when not given)
  s = nil
  local box = stage and stage:child("box")
  if not box then
    return false
  end
  s = { stage = stage, box = box, content = box:child("contentStage"), background = box:child("background"),
        frames = { top = box:child("frameTop"), left = box:child("frameLeft"), right = box:child("frameRight"),
                   bottom = box:child("frameBottom") },
        blocks = {}, clock = 0, W = stageW or STAGE_W, H = stageH or STAGE_H }   -- (E225 12-11: W, H)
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
  s.content.x, s.content.y = helpbox.contentLeft(), FRAME
  return true
end

function helpbox.detach()
  if s then
    helpbox.hide()
  end
  s = nil
  under = nil   -- (E225 12-11)
end

-- CustomSageEngine (E225 12-11, UI-1: issue 37, Q37) a dialog's own box (its movie loaded into the dialog's helpBox, over the dialog: the
-- protocol store, igm_PlayerTechStoreDialog's GetHelpBox, E2) used instead of the HUD's until helpbox.back(); the HUD's hidden
function helpbox.over(stage, stageW, stageH)
  if s then
    helpbox.hide()
  end
  local keep = s
  if not helpbox.attach(stage, stageW, stageH) then
    s = keep
    return false
  end
  under = keep
  return true
end

function helpbox.back()
  if s then
    helpbox.hide()
  end
  s, under = under, nil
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
  -- CustomSageEngine (Playtest-6 #6, HelpBox.tac: each block's text + "&outline", E2) drawn outlined as the original's;
  -- CSE_RA3_HELPBOX_HEIGHT_LEADING_OLD=1: plain, as before
  if text and text ~= "" and helpbox.typographyOn() and not text:find("&[Oo]utline$") then
    text = text .. "&Outline"
  end
  if field and field.text ~= text then
    field.text = text or ""
  end
end

-- CustomSageEngine (Playtest-6 #5 / #6) the retail typography of the box (cached per call: game.ruleSwitch reads its switch)
function helpbox.typographyOn()
  return game ~= nil and game.ruleSwitch ~= nil and game.ruleSwitch("CSE_RA3_HELPBOX_HEIGHT_LEADING_OLD") == true
end

function helpbox.meterLayoutOn()
  return game ~= nil and game.ruleSwitch ~= nil and game.ruleSwitch("CSE_RA3_HELPBOX_METER_LAYOUT_OLD") == true
end

-- CustomSageEngine (Empire Playtest-2 E8, HelpBox.apt char 107 & bytecode 0x4099..0x41ad, 0x4a8f, 0x4d5f, 0x56de): retail contentStage._x = 5
-- (so HelpPrerequisites ChecklistItem yellow checkbox at local x = -0.5 sits at box.x = 4.5, 3.5 units inside frameLeft) while full-bleed
-- title/cost background bands shift back by FRAME - contentStage._x (-4) to span w - 2 * FRAME. CSE_RA3_HELPBOX_CONTENT_MARGIN_OLD=1: 1 / 204
function helpbox.contentMarginOn()
  return game ~= nil and game.ruleSwitch ~= nil and game.ruleSwitch("CSE_RA3_HELPBOX_CONTENT_MARGIN_OLD") == true
end

function helpbox.contentLeft()
  return helpbox.contentMarginOn() and CONTENT_LEFT or FRAME
end

function helpbox.boxWidth()
  return helpbox.contentMarginOn() and RETAIL_WIDTH or WIDTH
end

-- CustomSageEngine (Playtest-6 #6) a text block's height from its field's textHeight h (k: the window's scale of the movie). The field's
-- textHeight is in the movie's units already (RA3Apt.cpp: drawn height / the matrix's scale + 4): not divided by k again (at
-- 1080p the block was 71 % of its text, the last line under the frame); CSE_RA3_HELPBOX_HEIGHT_LEADING_OLD=1: divided, as before
function helpbox.blockHeight(h, k)
  if helpbox.typographyOn() or not k or k <= 0 then
    return math.ceil(h)
  end
  return math.ceil(h / k)
end

-- lines a text takes in a field of 12-unit text 198 wide: what it took when drawn (its textHeight), else counted (a wide
-- character (three bytes in UTF-8 or more: Chinese, Japanese) 12 units, the rest 6; STAND-IN for a text not drawn yet)
local function linesOf(field, text)
  local h = field and field.textHeight
  if h and h > 0 then
    return math.max(1, math.floor((h - 4) / LINE + 0.5))
  end
  local width, i, n = 0, 1, #(text or "")
  local lines = 1
  while i <= n do
    local c = text:byte(i)
    local len = c >= 0xF0 and 4 or c >= 0xE0 and 3 or c >= 0xC0 and 2 or 1
    if c == 10 and helpbox.typographyOn() then
      -- CustomSageEngine (Playtest-6 #6) an explicit line break starts a line (CSE_RA3_HELPBOX_HEIGHT_LEADING_OLD=1: not counted)
      lines = lines + math.max(0, math.ceil(width / 194) - 1)
      lines, width = lines + 1, 0
    else
      width = width + (len >= 3 and 12 or 6)
    end
    i = i + len
  end
  return math.max(1, lines - 1 + math.ceil(width / 194))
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
      return helpbox.blockHeight(h, math.min(W / s.W, H / s.H))   -- (E225 12-11: its movie's stage)
    end
    return linesOf(b.field, b.text) * LINE + TEXT_EXTRA
  end
  return b   -- (E225 12-11: the block, for its kind's line)
end

local function titleBlock(export, frame, text, width, hotKey, bandColor)   -- (E225 12-11: hotKey, bandColor)
  local b = add(export, "b" .. (#s.blocks + 1))
  if not b then
    return
  end
  b.object:gotoAndStop(frame)
  local cx = helpbox.contentLeft()
  local shift = FRAME - cx
  local mc = b.object:child("textMC")
  if export == "CommandHelpTitle" and frame ~= "None" and shift ~= 0 then
    local icon = b.object:child("categoryIcon")
    if icon then
      icon.x = icon.x + shift
    end
    if mc then
      mc.x = mc.x + shift
    end
  end
  if mc then
    -- (E225 12-11, UI-1: Q7 / Q16) its hot key shown when it has one ("_noHotKey": the script's HideHotKeyText)
    mc:gotoAndStop(hotKey and 1 or "_noHotKey")
  end
  setText(find(b.object, "textMC.titleText.field"), text)
  -- CustomSageEngine (E225 12-11, UI-1: Q7 / Q16) the hot key after the title as drawn (b.place, each layout: the script's spacing)
  if hotKey and mc then
    local title, hot = find(b.object, "textMC.titleText.field"), mc:child("hotKeyText")
    setText(find(b.object, "textMC.hotKeyText.field"), hotKey)
    b.place = function()
      if not hot or not hot.alive then
        return
      end
      local w = title and title.textWidth
      if not w or w <= 0 then
        w = 0
        for _, c in utf8.codes(text or "") do
          w = w + (c >= 0x2E80 and TITLE_LETTER.wide or TITLE_LETTER.narrow)
        end
      end
      local tt = mc:child("titleText")
      hot.x = (tt and tt.x or 0) + HOTKEY_FIELD_X + w + HOTKEY_GUTTERS + HOTKEY_SPACING
    end
  end
  local band = b.object:child("background")
  if band then
    band.x = shift
    band.scaleX = width / 100
    band.color = bandColor or TITLE_BAND   -- (E225 12-11: an ability's by its kind, Q16)
  end
  b.height = function()
    return TITLE
  end
end

local function costBlocks(spec)
  local energyBgOn = not game.ruleSwitch or game.ruleSwitch("CSE_RA3_HELPBOX_ENERGY_BG_OLD")
  local cost = add("HelpCost", "cost")
  if cost then
    local f = find(cost.object, "textClip.field")
    setText(f, tostring(spec.cost))
    if f then
      f.textColor = spec.afford == false and CANT_AFFORD or nil
    end
    if energyBgOn then
      local bg = cost.object:child("background")
      if bg then
        bg.x = FRAME - helpbox.contentLeft()
        bg.scaleX = (helpbox.boxWidth() - 2 * FRAME) / 100
      end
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
      if energyBgOn then
        local bg = t.object:child("background")
        if bg then
          bg.visible = false
        end
      end
      t.beside = true
      t.x = TIME_X
    end
  end
  if energyBgOn and spec.energy and spec.energy > 0 then
    local e = add("HelpEnergy", "energy")
    if e then
      local ef = find(e.object, "textClip.field")
      setText(ef, tostring(spec.energy))
      if ef then
        ef.textColor = spec.energyAfford == false and CANT_AFFORD or nil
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
  local values = {}
  local initCx = helpbox.contentLeft()
  for _, name in ipairs({ "productionValueField", "consumptionValueField" }) do
    local f = field(name, tostring(name == "productionValueField" and spec.production or spec.consumption))
    values[#values + 1] = f
    if f then
      f.x = METER_WIDTH - initCx - FRAME - 4 - 47    -- (right-aligned, the box as narrow as 07's)
    end
  end
  local back = o:child("background")
  if back then
    back.x = FRAME - initCx
    back.scaleX = (METER_WIDTH - 2 * FRAME) / 100
  end
  b.height = function()
    return METER
  end
  -- CustomSageEngine (Playtest-6 #5, HelpBox.tac HelpEnergyMeter's onLoad: the four fields autoSize'd, the labels right-aligned to
  -- labelX + the wider label, the numbers right-aligned to valueX + the wider number (valueX = labelX + labelWidth + its
  -- margin 2), the background as wide as that and hidden, the box around it; E2) each layout, from the widths as drawn
  -- (a field not drawn yet: its letters counted); the fields keep their movie bounds (align 1: the text's right edge is
  -- the field's x + its right bound less the gutter: 96 for a label, 45 for a number); CSE_RA3_HELPBOX_METER_LAYOUT_OLD=1:
  -- the fixed 110-unit box, as before (the numbers on the labels' colons)
  if not helpbox.meterLayoutOn() then
    return
  end
  local labels = { o:child("productionLabelField"), o:child("consumptionLabelField") }
  if back then
    back.visible = false
  end
  local function widthOf(f)
    local w = f and f.textWidth
    if w and w > 0 then
      return w
    end
    w = 0
    local t = f and f.text or ""
    t = t:gsub("&[Oo]utline$", "")
    for _, c in utf8.codes(t) do
      w = w + (c >= 0x2E80 and 14 or 8)
    end
    return w
  end
  b.place = function()
    local lw, vw = 0, 0
    for _, f in ipairs(labels) do
      lw = math.max(lw, widthOf(f))
    end
    for _, f in ipairs(values) do
      vw = math.max(vw, widthOf(f))
    end
    -- (the movie's labelX 4 in its content 5 in from the box's edge; ours at FRAME: 8, at CONTENT_LEFT=5: 4)
    local cx = helpbox.contentLeft()
    local labelRight = (METER_LABEL_X + FRAME - cx) + lw
    local valueRight = labelRight + METER_GAP + vw
    for _, f in ipairs(labels) do
      if f and f.alive then
        f.x = labelRight - 96
      end
    end
    for _, f in ipairs(values) do
      if f and f.alive then
        f.x = valueRight - 45
      end
    end
    -- the box: its content left, the content, the numbers' gutter (4), the box's right margin (5)
    b.width = math.ceil(cx + valueRight + 4 + 5)
  end
end

-- CustomSageEngine (E225 12-11, UI-1: Q16 / Q42) an ability's description at its kind's frame: the kind's line over it in the kind's colour
-- (the movie's; its text $UNITABILITYCATEGORY:<kind>, which the line's own script set: done here); None: no line (Q7, Q37)
local function commandDescription(spec)
  local category = spec.category or "None"
  local b = textBlock("CommandHelpDescription", category, spec.description)
  if not b or category == "None" then
    return
  end
  local line = atDepth(b.object, 3)
  local field = line and line:child("field")
  if field and field.kind == "text" then
    setText(field, ui.string("UNITABILITYCATEGORY:" .. category) or category)
  end
  local height = b.height
  b.height = function()
    return CATEGORY_LINE + height()
  end
end

-- the blocks of a spec, made anew
local function build(spec)
  clear()
  local inner = (spec.kind == "meter" and METER_WIDTH or helpbox.boxWidth()) - 2 * FRAME
  if spec.kind == "meter" then
    meterBlock(spec)
  elseif spec.kind == "command" then
    titleBlock("CommandHelpTitle", spec.category or "None", spec.title, inner, spec.hotKey,
               CATEGORY_BAND[spec.category or "None"])   -- (E225 12-11)
  else
    titleBlock("UnitTitle", "NotAmphibious", spec.title, inner, spec.hotKey)   -- (E225 12-11)
  end
  if spec.kind ~= "meter" then
    -- (E225 12-11, UI-1: issue 9, Q9) an upgrade already had: "already purchased" in green under its title (HelpAcquireHint:
    -- CommandHelpTitle + HelpAcquireHint first, help47 2.1, E1; its colours E2); acquired false: yellow (not used yet)
    if spec.acquired ~= nil and spec.acquiredText then
      textBlock("HelpAcquireHint", nil, spec.acquiredText, spec.acquired and ACQUIRED or NOT_ACQUIRED)
    end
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
        commandDescription(spec)   -- (E225 12-11: at its kind, Q16)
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
  s.content.x = helpbox.contentLeft()
  local y, last = 0, 0
  for _, b in ipairs(s.blocks) do
    if b.place then
      b.place()   -- (E225 12-11: a title's hot key after its text as drawn)
    end
    if b.beside then
      b.object.x, b.object.y = b.x, last
    else
      b.object.x, b.object.y = 0, y
      last = y
      y = y + (b.height and b.height() or 0)
    end
  end
  local w = spec.kind == "meter" and METER_WIDTH or helpbox.boxWidth()
  if spec.kind == "meter" then
    for _, b in ipairs(s.blocks) do
      if b.width then
        w = b.width   -- (Playtest-6 #5: as wide as its text)
      end
    end
  end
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
  local k = math.min(W / s.W, H / s.H)   -- (E225 12-11: its movie's stage)
  if k <= 0 then
    return
  end
  local ox, oy = (W - s.W * k) / 2, (H - s.H * k) / 2
  local ax, ay = (anchor.x - ox) / k, (anchor.y - oy) / k
  -- (E225 12-11, UI-1: issue 5, Q5) as HelpBox's AlignHorizontally / AlignVertically (E2): left: its left at the site, right: its
  -- right, else its middle; top: its top, bottom: its bottom, else its middle (an anchor without them: its corner, as before)
  local horz, vert = anchor.horz, anchor.vert
  if not horz then
    horz, vert = anchor.corner == "topLeft" and "left" or "right", "top"
  end
  local x = horz == "left" and ax or horz == "right" and ax - w or ax - w / 2
  local y = vert == "top" and ay or vert == "bottom" and ay - h or ay - h / 2
  local minX, maxX = -ox / k + EDGE, (W - ox) / k - EDGE
  local minY, maxY = -oy / k + EDGE, (H - oy) / k - EDGE
  x = math.max(minX, math.min(x, maxX - w))
  y = math.max(minY, math.min(y, maxY - h))
  s.box.x, s.box.y = x, y
end

local function keyOf(spec)
  local parts = { spec.kind or "", spec.title or "", spec.category or "", tostring(spec.cost), tostring(spec.afford),
                  tostring(spec.time), tostring(spec.energy), tostring(spec.energyAfford),
                  spec.type or "", spec.description or "", spec.hint or "", tostring(spec.production),
                  tostring(spec.consumption), spec.hotKey or "", tostring(spec.acquired), spec.acquiredText or "" }   -- (E225)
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
  local SW, SH = s and s.W or STAGE_W, s and s.H or STAGE_H   -- (E225 12-11: its movie's stage)
  local k = math.min(W / SW, H / SH)
  return (W - SW * k) / 2 + x * k, (H - SH * k) / 2 + y * k
end

function helpbox.siteAnchor(site, y)
  if not site or not site.alive then
    return nil
  end
  -- (E225 12-11, UI-1: issue 5) the site's own alignment (its construct event: vertAlignment / horzAlignment; E2), top right
  -- when it has none (as before)
  local p = site:params() or {}
  local horz, vert = p.horzAlignment or "right", p.vertAlignment or "top"
  local x0, y0, x1, y1 = site:bounds()
  if not x0 then
    local ox, oy = origin(site)
    return { x = ox, y = y or oy, corner = "topRight", horz = horz, vert = vert }   -- (E225 12-11: horz, vert)
  end
  return { x = (x0 + x1) / 2, y = y or (y0 + y1) / 2, corner = "topRight", horz = horz, vert = vert }   -- (E225 12-11)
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
    local checkAllPrereqs = game and game.ruleSwitch and game.ruleSwitch("CSE_RA3_TECH_ROTATED_RANGE_LINES_OLD") == true
    local list, anyUnmet = nil, false
    if t.prerequisites and #t.prerequisites > 0 and (t.prereqMet == false or checkAllPrereqs) then
      list = {}
      for _, p in ipairs(t.prerequisites) do
        local met = p.met or (opts.producer and game.hasUpgrade and game.hasUpgrade(opts.producer, p.name) == true) or false
        if not met then
          anyUnmet = true
        end
        list[#list + 1] = { text = p.displayName or str(p.key) or p.name, met = met }
      end
    end
    if list and (t.prereqMet == false or anyUnmet) then
      spec.prereqs = list
    else
      spec.cost = opts.cost or t.cost or 0
      local p = me()
      spec.afford = not p or (p.money or 0) >= spec.cost
      spec.time = t.buildTime
      if (not game.ruleSwitch or game.ruleSwitch("CSE_RA3_HELPBOX_ENERGY_BG_OLD")) and (t.energy or 0) < 0 then
        spec.energy = -t.energy
        spec.energyAfford = not p or ((p.powerProduced or 0) - (p.powerConsumed or 0)) >= spec.energy
      end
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
  -- (E225 12-11, UI-1: issue 9, Q9) one already had: "already purchased" (TOOLTIP:AlreadyPurchaseHeading) in green, no cost
  if cmd.why == "already had" then
    spec.acquired = true
    spec.acquiredText = ui.string("TOOLTIP:AlreadyPurchaseHeading") or "Already Purchased"
    return spec
  end
  -- (CSE_RA3_UPGRADE_UI_EVA_BAR_OLD: 0x00AD8B50 -> 0x00AD8BC0 -> 0x00ACE630 -> 0x00AC81B0, E1 + E2) unmet upgrade prerequisites
  -- show HelpPrerequisites in place of Cost & BuildTime
  if (not game or not game.ruleSwitch or game.ruleSwitch("CSE_RA3_UPGRADE_UI_EVA_BAR_OLD")) and
     cmd.prerequisites and #cmd.prerequisites > 0 and cmd.prereqMet == false then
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
  if cmd.cost and cmd.why ~= "already had" then   -- (E225 12-11: was cmd.cost)
    spec.cost = cmd.cost
    local p = me()
    spec.afford = not p or (p.money or 0) >= cmd.cost
    spec.time = cmd.buildTime
  end
  return spec
end

-- an ability's or a protocol's button (game.abilities' / game.powerButton's: title, description, typeDescription), its kind
function helpbox.commandSpec(button, category, hotKeySlot)   -- (E225 12-11: hotKeySlot, Q16)
  if not button then
    return nil
  end
  return { kind = "command", title = str(button.title), category = category or "None", type = str(button.typeDescription),
           description = str(button.description), hotKey = hotKeySlot and helpbox.hotKeyText(hotKeySlot) or nil }
end

-- CustomSageEngine (E225 12-11, UI-1: Q7 / Q16; Phase 3, 0xB9A930 / 0x876D50) a hot key as the box shows it: TOOLTIP:HotKeyNameFormat ("(%s)")
-- formatted via HOTKEY:Separator and HOTKEY:KEY_* (game.hotKeyDisplay when CSE_RA3_TACTICAL_UI_DATA_OLD unset); nil when unassigned
function helpbox.hotKeyText(slot)
  if not slot then
    return nil
  end
  if game.hotKeyDisplay and (not game.ruleSwitch or game.ruleSwitch("CSE_RA3_TACTICAL_UI_DATA_OLD")) then
    return game.hotKeyDisplay(slot)
  end
  if not game.hotKeys then
    return nil
  end
  for _, b in ipairs(game.hotKeys()) do
    if b.slot == slot and b.assigned ~= false and b.key and b.key ~= "" then
      local key = (b.ctrl and "Ctrl+" or "") .. (b.alt and "Alt+" or "") .. (b.shift and "Shift+" or "") .. b.key:gsub("^KEY_", "")
      local format = ui.string("TOOLTIP:HotKeyNameFormat") or "(%s)"
      local text = format:gsub("%%l?s", function()
        return key
      end, 1)
      return text
    end
  end
  return nil
end

-- CustomSageEngine (E225 12-11, UI-1: issue 7, Q7) a panel element's box (a tab, a sub-tab, the sell / repair / mission menu buttons, the
-- protocol store's button: the data's MouseOverHelp, Data/UI/Mouse/Settings.xml, E2): CommandHelpTitle and CommandHelpDescription
-- at None (the band 0x224656, the text white: Q7, E3; which of the movie's title exports the original takes there: E0, they look
-- the same at None), its hot key when the data maps one to it (UIMouseHUDElementHotKeyGate: the tabs', sell, repair, the store's)
function helpbox.panelSpec(titleKey, descriptionKey, hotKeySlot)
  return { kind = "command", category = "None", title = str(titleKey), description = str(descriptionKey),
           hotKey = hotKeySlot and helpbox.hotKeyText(hotKeySlot) or nil }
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

-- (E225 12-11, tests) whether a dialog's own box is the one used (helpbox.over)
function helpbox.dialog()
  return s ~= nil and under ~= nil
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
