-- cafe/listbox.lua -- CustomSageEngine (R7.7): Red Alert 3's scrolling list box (std_mouseScrollingListbox, a Cafe2 component):
-- the map list of the skirmish screen, the lists of the drop-down menus.
--
-- The movies, and what their component classes did (done here):
--   std_mouseScrollingListboxSymbol   "background" (a plate, sized to the list and its margin; shown if the component
--                                     says so), "m_listboxMask" (a mask over the entries: the list's rectangle),
--                                     "m_clipAnchor" (holds the entries; it moves up as the list scrolls).
--   std_mouseScrollingListboxEntrySymbol   an entry, attached into the anchor at depth 500 + its index, one under the
--                                     other: "backgroundMC" (a white rectangle: the entries' alternate colours),
--                                     "highlightMC" ("_highlight" / "_unhighlight": the mouse over it), "hitRegion"; its
--                                     columns, one element each, attached at depth 500 + the column.
--   std_mouseListboxEntryTextElementSymbol      "textClip" (Lucida Sans 16; orange 0xFF8300, white when selected)
--   std_mouseListboxEntryColorSwatchElementSymbol   "colorSwatchCustomRender" (the game draws a player's colour)
--   std_mouseListboxEntryRenderImageElementSymbol   "renderImageCustomRender" (the game draws an image)
-- A click selects an entry (sound GuiShellListboxClick); the wheel and a scroll bar (cafe/scrollbar.lua) scroll it, an
-- entry at a time.
--
-- listbox.new(clip, options) -> list, or nil and why. clip: the std_mouseScrollingListboxSymbol; options:
--   columns = { { width =, left =, right =, symbol = (the element's export name; default the text one), fontSize (its
--   texts': 16) }, ... },
--   entryHeight, entries (visible: the list's height in entries), width, height (the list's rectangle: default the
--   columns' width and entries * entryHeight), padding (between entries), margin (the background's), background (shown),
--   alternate = { colour1, colour2 } (the entries' backgrounds), highlights (default true), scrollbar (cafe/scrollbar),
--   onSelect(list, index, previous), screen (the movie the symbols are in; default "std_mouseScrollingListbox")
-- list:setColumn(column, values)  values: texts ("text" or { text, color }), colours ({ color = 0xRRGGBB } or
--   "random"), images (names): as the column's element shows them
-- list:refresh()  list:select(index) (nil: none)  list:selected() -> index  list:count()
-- list:scroll(pixels)  list:scrollBy(entries)  list:show(index) (scrolled so that it is in view)  list:entry(index)
-- list:visible(on)  list:enable(on)  list:resize(entries) (its height)  list.width, list.height

local ui = require("ui")

local listbox = {}
local List = {}
List.__index = List

listbox.TEXT = "std_mouseListboxEntryTextElementSymbol"
listbox.COLOR = "std_mouseListboxEntryColorSwatchElementSymbol"
listbox.IMAGE = "std_mouseListboxEntryRenderImageElementSymbol"

-- (R10.7) a disabled list or drop-down menu keeps its colours: std_config's listbox_textColor_disable (0xB6B6B6) is
-- set, but nothing in the original uses it (a disabled menu only greys its button)
local TEXT_COLOR, TEXT_SELECTED = 0xFF8300, 0xFFFFFF
local TEXT_FONT, TEXT_HEIGHT = "Lucida Sans", 16
-- (R10.7) a random colour: the game's question mark (Red Alert 3's ColorSwatch custom render draws colour index -1 so,
-- the same picture as a random faction's), as high as the swatch and as wide as the picture is (the flags' pictures:
-- twice as wide as high), about the swatch's middle
local RANDOM_IMAGE, RANDOM_ASPECT = "GameSetup_flag_Random", 2
local swatchPlaces = {}	-- swatch's id -> its own x, scale and width
local ENTRY_DEPTH, ELEMENT_DEPTH = 500, 500

local function sizeTo(obj, width, height)
  -- an object's scale so that its own rectangle (localBounds at scale 1) is width x height
  if not obj or not obj.alive then
    return
  end
  local sx, sy = obj.scaleX, obj.scaleY
  local x0, y0, x1, y1 = obj:localBounds()
  if not x0 then
    return
  end
  local w, h = (x1 - x0) / (sx ~= 0 and sx or 1), (y1 - y0) / (sy ~= 0 and sy or 1)
  if width and w > 0 then
    obj.scaleX = width / w
  end
  if height and h > 0 then
    obj.scaleY = height / h
  end
end
listbox.sizeTo = sizeTo

-- an element: what its column shows
local function setElement(element, symbol, value, selected, enabled, fontSize)
  if symbol == listbox.TEXT then
    local field = element:child("textClip")
    if field and field.kind == "text" then
      local text, color = value, nil
      if type(value) == "table" then
        text, color = value.text or value[1], value.color or value[2]
      end
      field.text = text and tostring(text) or " "
      field.font = TEXT_FONT
      field.fontHeight = fontSize or TEXT_HEIGHT
      if selected then
        field.textColor = TEXT_SELECTED
      else
        field.textColor = color or TEXT_COLOR
      end
    end
  elseif symbol == listbox.COLOR then
    local swatch = element:child("colorSwatchCustomRender")
    if swatch then
      local c = type(value) == "table" and value.color or value
      local own = swatchPlaces[swatch.id]
      if not own then
        own = { x = swatch.x, scaleX = swatch.scaleX }
        local x0, _, x1 = swatch:localBounds()
        own.width = x0 and (x1 - x0) or 0
        swatchPlaces[swatch.id] = own
      end
      swatch.x, swatch.scaleX = own.x, own.scaleX
      if c == nil then
        swatch.image = nil
        swatch.visible = false
      else
        swatch.visible = true
        swatch.image = c == "random" and RANDOM_IMAGE or string.format("color:%06x", c)
        if c == "random" and own.width > 0 then
          swatch.scaleX = own.scaleX * RANDOM_ASPECT
          swatch.x = own.x - own.width * (RANDOM_ASPECT - 1) / 2
        end
      end
    end
  elseif symbol == listbox.IMAGE then
    local pic = element:child("renderImageCustomRender")
    if pic then
      local name = type(value) == "table" and value.image or value
      pic.visible = name ~= nil
      pic.image = name
    end
  end
end
listbox.setElement = setElement

function List:entry(i)
  local e = self.entries[i]
  return e and e.clip
end

function List:count()
  local n = 0
  for _, values in ipairs(self.data) do
    n = math.max(n, #values)
  end
  return n
end

function List:setColumn(column, values)
  local copy = {}
  for i, v in ipairs(values or {}) do
    copy[i] = v
  end
  self.data[column] = copy
end

function List:selected()
  return self.selectedIndex
end

local function contentHeight(self)
  return #self.entries * (self.entryHeight + self.padding)
end

local function maxScroll(self)
  return math.max(0, contentHeight(self) - self.height)
end

local function placeAnchor(self)
  if self.anchor and self.anchor.alive then
    self.anchor.x, self.anchor.y = 0, -self.scrolled
  end
end

local function refreshScrollbar(self)
  local sb = self.scrollbar
  if not sb then
    return
  end
  local over = maxScroll(self)
  if over <= 0 then
    sb:visible(self.alwaysShowScrollbar and self.shown or false)
    sb:setInfo(0, 0, 0)
    self.scrolled = 0
  else
    sb:visible(self.shown)
    sb:setInfo(0, over, self.scrolled)
  end
end

function List:scroll(pixels)
  self.scrolled = math.max(0, math.min(pixels, maxScroll(self)))
  placeAnchor(self)
  refreshScrollbar(self)
end

function List:scrollBy(entries)
  self:scroll(self.scrolled + entries * (self.entryHeight + self.padding))
end

function List:show(index)
  local step = self.entryHeight + self.padding
  local top = (index - 1) * step
  if top < self.scrolled then
    self:scroll(top)
  elseif top + step > self.scrolled + self.height then
    self:scroll(top + step - self.height)
  end
end

-- the entry is in the list's rectangle (what the mask shows)
local function inView(self, i)
  local step = self.entryHeight + self.padding
  local top = (i - 1) * step - self.scrolled
  return top + self.entryHeight > 0 and top < self.height
end

local function highlight(self, e, on)
  if not self.highlights or not e.highlight then
    return
  end
  e.highlight:gotoAndPlay(on and "_highlight" or "_unhighlight")
end

local function newEntry(self, i)
  local clip = self.anchor:attach("std_mouseScrollingListboxEntrySymbol", "listboxEntity" .. (i - 1), ENTRY_DEPTH + i - 1)
  if not clip then
    return nil
  end
  local e = { clip = clip, index = i, elements = {} }
  local x = 0
  for c, col in ipairs(self.columns) do
    x = x + (col.left or 0)
    local element = clip:attach(col.symbol, "element" .. (c - 1), ELEMENT_DEPTH + c - 1)
    if element then
      element.x, element.y = x, 0
      local hit = element:child("hitRegion")
      if hit then
        -- (the entry's own region takes the mouse)
        hit.enabled = false
        sizeTo(hit, col.width, self.entryHeight)
      end
      e.elements[c] = element
    end
    x = x + col.width + (col.right or 0)
  end
  e.width = x
  e.highlight = clip:child("highlightMC")
  e.hit = clip:child("hitRegion")
  local back = clip:child("backgroundMC")
  if self.alternate then
    if back then
      sizeTo(back, e.width, self.entryHeight)
      back.color = (i % 2 == 1) and self.alternate[1] or self.alternate[2]
    end
  elseif back then
    back.visible = false
  end
  if e.highlight then
    sizeTo(e.highlight, e.width, self.entryHeight)
    e.highlight:gotoAndPlay("_unhighlight")
  end
  if e.hit then
    sizeTo(e.hit, e.width, self.entryHeight)
    if self.selectable then
      e.hit:on("enter", function()
        if self.enabled and inView(self, e.index) and e.index <= self:count() then
          highlight(self, e, true)
        end
      end)
      e.hit:on("leave", function()
        highlight(self, e, false)
      end)
      e.hit:on("press", function()
        if not self.enabled or not inView(self, e.index) or e.index > self:count() then
          return
        end
        local before = self.selectedIndex
        self:select(e.index)
        ui.sound("GuiShellListboxClick")
        if self.onSelect then
          self.onSelect(self, e.index, before)
        end
      end)
    else
      e.hit.enabled = false
    end
  end
  return e
end

function List:refresh()
  if not self.anchor or not self.anchor.alive then
    return
  end
  local n = math.max(self:count(), self.visibleEntries)
  for i = #self.entries + 1, n do
    self.entries[i] = newEntry(self, i)
  end
  for i = #self.entries, n + 1, -1 do
    local e = self.entries[i]
    if e and e.clip.alive then
      e.clip:remove()
    end
    self.entries[i] = nil
  end
  local step = self.entryHeight + self.padding
  for i, e in ipairs(self.entries) do
    e.clip.y = (i - 1) * step
    local has = i <= self:count()
    for c, col in ipairs(self.columns) do
      local element = e.elements[c]
      if element then
        local values = self.data[c] or {}
        setElement(element, col.symbol, has and values[i] or nil, i == self.selectedIndex, self.enabled, col.fontSize)
      end
    end
  end
  self:scroll(self.scrolled)
end

function List:select(index)
  if index ~= nil and (index < 1 or index > self:count()) then
    return self.selectedIndex
  end
  self.selectedIndex = index
  self:refresh()
  return index
end

-- the list's rectangle: as high as so many entries (the mask, the background, and unscaled 1px red border)
local BORDER_COLOR = 0xBC0D00
local function frame(self)
  local mask = self.clip:child("m_listboxMask")
  if mask then
    sizeTo(mask, self.width, self.height)
  end
  local background = self.clip:child("background")
  if background then
    background.visible = self.background
    background.image = self.background and "color:000000" or nil
    background.imageFits = false
    background.scaleX = (self.width + self.margin * 2) / 100
    background.scaleY = (self.height + self.margin * 2) / 100
    background.x, background.y = -self.margin, -self.margin
  end
  self.clip:clearLines()
  if self.background then
    local x0, y0 = -self.margin, -self.margin
    local x1, y1 = self.width + self.margin, self.height + self.margin
    self.clip:drawLine({ x0, y0, x1, y0, x1, y1, x0, y1, x0, y0 }, BORDER_COLOR, 1.1)
  end
end

function List:resize(entries)
  self.visibleEntries = entries
  self.height = entries * (self.entryHeight + self.padding)
  frame(self)
  self:refresh()
end

function List:visible(on)
  self.shown = on and true or false
  self.clip.visible = self.shown
  if self.scrollbar then
    if self.shown then
      refreshScrollbar(self)
    else
      self.scrollbar:visible(false)
    end
  end
  if not self.shown then
    for _, e in ipairs(self.entries) do
      highlight(self, e, false)
    end
  end
end

function List:enable(on)
  self.enabled = on and true or false
  if self.scrollbar then
    self.scrollbar:enable(self.enabled)
  end
  self:refresh()
end

function listbox.new(clip, options)
  if not clip or not clip.alive then
    return nil, "no list box"
  end
  options = options or {}
  local self = setmetatable({
    clip = clip,
    columns = {},
    data = {},
    entries = {},
    entryHeight = options.entryHeight or 26,
    visibleEntries = options.entries or 8,
    padding = options.padding or 0,
    margin = options.margin or 3,
    highlights = options.highlights ~= false,
    selectable = options.selectable ~= false,
    alternate = options.alternate,
    scrollbar = options.scrollbar,
    alwaysShowScrollbar = options.alwaysShowScrollbar and true or false,
    onSelect = options.onSelect,
    scrolled = 0,
    enabled = true,
    shown = true,
  }, List)
  local width = 0
  for c, col in ipairs(options.columns or { { width = 200 } }) do
    self.columns[c] = { width = col.width or 200, left = col.left or 0, right = col.right or 0,
                        symbol = col.symbol or listbox.TEXT, fontSize = col.fontSize }
    self.data[c] = {}
    width = width + self.columns[c].width + self.columns[c].left + self.columns[c].right
  end
  self.width = (options.width and options.width > 0) and options.width or width
  self.height = (options.height and options.height > 0) and options.height
                or self.visibleEntries * (self.entryHeight + self.padding)
  self.anchor = clip:child("m_clipAnchor")
  if not self.anchor then
    return nil, "no m_clipAnchor"
  end
  self.background = options.background and true or false
  frame(self)
  -- the wheel over it: an entry at a time
  clip:on("wheel", function(_, notches)
    if self.enabled then
      self:scrollBy(notches > 0 and -1 or 1)
    end
  end)
  if self.scrollbar then
    self.scrollbar.onDelta = function(direction)
      self:scrollBy(direction == 0 and -1 or 1)
    end
    self.scrollbar.onThumb = function(percent)
      self:scroll(percent / 100 * maxScroll(self))
    end
  end
  self:refresh()
  return self
end

return listbox
