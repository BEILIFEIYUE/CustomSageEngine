-- cafe/dropdown.lua -- CustomSageEngine (R7.7): Red Alert 3's drop-down menu (std_mouseDropDownMenu, a Cafe2 component): the
-- skirmish screen's slots (player, faction, AI, team, colour) and its starting money.
--
-- The screens place it as "std_mouseDropDownMenuSymbol" (its "visRefMC", the designer's box, hidden), with the
-- component's settings in its construct event (obj:params()): m_width, m_visibleEntryCount, m_contentSymbol (the
-- content attached into it at depth 100: TextDropdownMenuContentSymbol, ColorSwatchDropdownContentSymbol or
-- RenderImageDropdownContentSymbol), m_entrySymbol (the list's element: text, colour swatch, image), m_ButtonWidth.
-- The content: "BGImgLeft", "BGImgMiddle" (stretched), "BGImgRight" (the box, m_width + m_ButtonWidth wide),
-- "currentSelection" (an element: what is chosen), "button" (a std_MouseButton holding DropdownButtonContent: "_disable",
-- "_selected" (open: its arrow turned), "_unselected", "_selectedRollover", "_unselectedRollover"), "listbox" (the list
-- under it, cafe/listbox.lua, hidden until opened) and "scrollbar" (cafe/scrollbar.lua, at the list's right edge).
-- The button or what is chosen opens the list (GuiShellDropdownOpenClick), again closes it
-- (GuiShellDropdownCloseClick), as does a press anywhere else; a click on an entry chooses it.
--
-- dropdown.new(holder [, options]) -> menu, or nil and why. options: onChange(menu, index, value), width, entries,
--   up (the list opens above it)
-- menu:setData(shown, values)  shown: what each entry shows (as cafe/listbox's columns: texts, colours, images);
--   values: what menu:value() gives for each (default: shown)
-- menu:select(index)  menu:index()  menu:value()  menu:enable(on)  menu:isOpen()  menu:open()  menu:close()
-- menu:entry(index) -> an entry of the list (tests click it)  menu.content, menu.button (DropdownButtonContent)

local ui = require("ui")
local listbox = require("cafe.listbox")
local scrollbar = require("cafe.scrollbar")

local dropdown = {}
local Menu = {}
Menu.__index = Menu

local SCREEN = "std_mousedropdownmenu:"

local function width(obj)
  local x0, _, x1 = obj:localBounds()
  return x0 and (x1 - x0) or 0
end

local function buttonState(self)
  if not self.button then
    return
  end
  local label
  if not self.enabled then
    label = "_disable"
  elseif self.opened then
    label = self.over and "_selectedRollover" or "_selected"
  else
    label = self.over and "_unselectedRollover" or "_unselected"
  end
  self.button:gotoAndPlay(label)
end

local function showCurrent(self)
  if not self.current then
    return
  end
  local shown = self.chosen and self.shown[self.chosen] or nil
  listbox.setElement(self.current, self.symbol, shown, false, self.enabled)
end

function Menu:isOpen()
  return self.opened
end

function Menu:close(silent)
  if not self.opened then
    return
  end
  self.opened = false
  if dropdown.opened == self then
    dropdown.opened = nil
  end
  if self.watch then
    ui.cancel(self.watch)
    self.watch = nil
  end
  self.list:visible(false)
  if not silent then
    ui.sound("GuiShellDropdownCloseClick")
  end
  buttonState(self)
end

-- obj is in the menu (its content)
local function inside(self, obj)
  while obj and obj.alive do
    if obj == self.content then
      return true
    end
    obj = obj.parent
  end
  return false
end

function Menu:open()
  if self.opened or not self.enabled or #self.shown == 0 then
    return
  end
  if dropdown.opened and dropdown.opened ~= self then
    dropdown.opened:close(true)
  end
  dropdown.opened = self
  self.opened = true
  self.list:select(self.chosen)
  self.list:visible(true)
  if self.chosen then
    self.list:show(self.chosen)
  end
  ui.sound("GuiShellDropdownOpenClick")
  buttonState(self)
  -- a press elsewhere closes it
  self.watch = ui.watchPress(function(over)
    if self.opened and not inside(self, over) then
      self:close()
    end
  end)
end

local function toggle(self)
  if self.opened then
    self:close()
  else
    self:open()
  end
end

-- the list's height: as many entries as it has, up to the menu's number
local function fitList(self)
  local n = math.max(1, math.min(#self.shown, self.entries))
  self.list:resize(n)
  if self.bar then
    self.bar.clip.x = self.list.clip.x + self.list.width - self.bar:width()
    self.bar.clip.y = self.list.clip.y
    self.bar:setSize(self.list.height)
  end
  if self.up then
    self.list.clip.y = -self.list.height - 2
    if self.bar then
      self.bar.clip.y = self.list.clip.y
    end
  end
end

function Menu:setData(shown, values)
  self.shown, self.values = {}, {}
  for i, v in ipairs(shown or {}) do
    self.shown[i] = v
    self.values[i] = values and values[i] or v
  end
  self.list:setColumn(1, self.shown)
  fitList(self)
  if self.chosen and self.chosen > #self.shown then
    self.chosen = nil
  end
  self.list:select(self.chosen)
  showCurrent(self)
end

function Menu:select(index)
  if index ~= nil and (index < 1 or index > #self.shown) then
    index = nil
  end
  self.chosen = index
  self.list:select(index)
  showCurrent(self)
end

function Menu:index()
  return self.chosen
end

function Menu:value()
  return self.chosen and self.values[self.chosen] or nil
end

function Menu:entry(i)
  return self.list:entry(i)
end

function Menu:enable(on)
  self.enabled = on and true or false
  if not self.enabled then
    self:close(true)
  end
  if self.buttonHolder then
    self.buttonHolder.enabled = self.enabled
  end
  buttonState(self)
  showCurrent(self)
end

function dropdown.new(holder, options)
  if not holder or not holder.alive then
    return nil, "no drop-down menu"
  end
  options = options or {}
  local params = holder:params() or {}
  local reference = holder:child("visRefMC")
  if reference then
    reference.visible = false
  end
  local symbol = params.m_contentSymbol or "TextDropdownMenuContentSymbol"
  local content, why = holder:attach(SCREEN .. symbol, "contentClip", 100)
  if not content then
    return nil, why
  end
  local self = setmetatable({
    holder = holder,
    content = content,
    width = options.width or tonumber(params.m_width) or 150,
    entries = options.entries or tonumber(params.m_visibleEntryCount) or 5,
    buttonWidth = tonumber(params.m_ButtonWidth) or 27,
    symbol = params.m_entrySymbol or listbox.TEXT,
    shown = {},
    values = {},
    enabled = true,
    opened = false,
    up = options.up,
    onChange = options.onChange,
  }, Menu)
  -- the box: m_width and the button's width
  local left, middle, right = content:child("BGImgLeft"), content:child("BGImgMiddle"), content:child("BGImgRight")
  local leftWidth, rightWidth = left and width(left) or 0, right and width(right) or 0
  if middle then
    listbox.sizeTo(middle, self.width - leftWidth - rightWidth + self.buttonWidth, nil)
    middle.x = leftWidth
  end
  if right then
    right.x = self.width + self.buttonWidth - rightWidth
  end
  -- the button
  self.buttonHolder = content:child("button")
  if self.buttonHolder then
    self.buttonHolder.x = self.width
    local ref = self.buttonHolder:child("visualReferenceMC")
    if ref then
      ref.visible = false
    end
    self.button = self.buttonHolder:attach(SCREEN .. "DropdownButtonContent", "contentClip", 100)
    local hit = self.button and self.button:child("hitRegion")
    if hit then
      hit:on("enter", function()
        self.over = true
        buttonState(self)
      end)
      hit:on("leave", function()
        self.over = false
        buttonState(self)
      end)
      hit:on("press", function()
        if self.enabled then
          toggle(self)
        end
      end)
    end
  end
  -- what is chosen (its whole box opens the list too)
  self.current = content:child("currentSelection")
  local entryHeight = 26
  if self.current then
    local _, y0, _, y1 = self.current:localBounds()
    entryHeight = y0 and math.floor(y1 - y0) or entryHeight
    local hit = self.current:child("hitRegion")
    if hit then
      listbox.sizeTo(hit, self.width, entryHeight)
      hit:on("press", function()
        if self.enabled then
          toggle(self)
        end
      end)
    end
  end
  -- the list and its scroll bar
  local listClip = content:child("listbox")
  local lp = listClip and listClip:params() or {}
  local barClip = content:child("scrollbar")
  self.bar = barClip and scrollbar.new(barClip) or nil
  local list, lwhy = listbox.new(listClip, {
    columns = { { width = self.width, symbol = self.symbol } },
    entryHeight = entryHeight,
    entries = self.entries,
    padding = 0,
    -- (R10.11) the faction and colour menus' lists (RenderImageDropdownContentSymbol, ColorSwatchDropdownContentSymbol)
    -- set neither m_BgVisible nor m_backgroundMargin (their construct events are the component's older ones): their
    -- lists have the plate behind them as the text menus' do, with the text menus' margin
    background = lp.m_BgVisible ~= "false",
    margin = tonumber(lp.m_backgroundMargin) or 2,
    highlights = lp.m_useHighlights ~= "false",
    scrollbar = self.bar,
    onSelect = function(_, index, before)
      self:close(true)
      if index ~= before then
        self.chosen = index
        showCurrent(self)
        if self.onChange then
          self.onChange(self, index, self.values[index])
        end
      end
    end,
  })
  if not list then
    return nil, lwhy
  end
  self.list = list
  list:visible(false)
  fitList(self)
  buttonState(self)
  showCurrent(self)
  return self
end

return dropdown
