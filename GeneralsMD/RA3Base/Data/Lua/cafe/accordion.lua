-- cafe/accordion.lua -- CustomSageEngine (R7.7): the accordion menu (std_MouseAccordionButton's std_AccordionMenuSymbol), the
-- main menu's: a column of headings, each opening its items below it (one heading open at a time).
--
-- The movies, and what their component classes did (done here):
--   std_AccordionMenuSymbol           empty: a std_MouseAccordionButtonSymbol attached for each heading, at depth 100 +
--                                     its index, stacked down (each as high as it shows: its heading, its items when
--                                     open; a heading or an item is as high as Flash's _height of its clip: what it
--                                     draws, its shadow under it, not its invisible hitRegion).
--   menuButtonContentClipSymbol       the heading, attached into it at depth 100: "_highlight" / "_unhighlight" (the
--                                     mouse over it while closed), "_open" / "_close" (its bar slides, its arrow
--                                     turns); its text twice: text_underMC.labelTF (orange, 0xFF8300) with
--                                     labelShadowTF (black) under it, and menuItemName.labelTF above them (cream
--                                     0xFFFFCC when highlighted, else orange); hitRegion takes the mouse.
--   menuItemContentClipSymbol         an item, at depth 100 + its index: "_hide" / "_show"; in it menuItemMC
--                                     ("_disable", "_enable", "_highlight", "_unhighlight"), its text
--                                     menuItemMC.menuItemName.labelTF / shadowTF, its hitRegion. Items go 30 to the
--                                     right of the heading, each below the one before.
-- Sounds: GuiAccordionMenuOpen (a heading opened, or one without items clicked), GuiAccordionMenuItemSelected.
--
-- accordion.new(holder, headings, onClick) -> menu: holder the std_AccordionMenuSymbol clip; headings a list of
--   { label, items = { { label, enabled }, ... }, enabled }; labels are string keys ("$Versus_MenuButton").
--   onClick(heading, item): heading 1.., item 1.. (nil: the heading itself).
-- menu:heading(i) -> its heading clip; menu:item(i, k) -> an item's clip; menu:isOpen(i); menu:open(i) / menu:close(i);
-- menu:hitRegion(i [, k]) -> what the mouse clicks.

local ui = require("ui")

local accordion = {}

local TEXT, TEXT_HIGHLIGHTED = 0xFF8300, 0xFFFFFF	-- (multipliers of the heading label's own cream 0xFFFFCC)
local ITEM_TEXT, ITEM_HIGHLIGHTED, ITEM_DISABLED = 0xFF8300, 0xFFFFCC, 0x7F7F7F
local ITEM_INDENT = 30
local BASE_DEPTH = 100

local Menu = {}
Menu.__index = Menu

local function setText(field, text)
  if field and field.kind == "text" then
    field.text = text
  end
end

-- (R10.7) Flash's _height: what it shows (buttons, the hit regions, add nothing)
local function lineHeight(obj)
  local x0, y0, x1, y1 = obj:localBounds(true)
  return x0 and (y1 - y0) or 0
end

-- the heading's label colour (its top text), cream while the mouse is over it
local function labelColor(cat, highlighted)
  local top = cat.head:find("menuItemName.labelTF")
  local under = cat.head:find("text_underMC.labelTF")
  if not cat.enabled and #cat.items == 0 then
    if top then
      top.color = 0xFFFFFF
      top.textColor = ITEM_DISABLED
    end
    if under then
      under.color = 0xFFFFFF
      under.textColor = ITEM_DISABLED
    end
    return
  end
  if top then
    top.color = highlighted and TEXT_HIGHLIGHTED or TEXT
  end
end

local function itemColor(it, highlighted)
  local top = it.clip:find("menuItemMC.menuItemName.labelTF")
  if top then
    top.color = 0xFFFFFF
    top.textColor = not it.enabled and ITEM_DISABLED or (highlighted and ITEM_HIGHLIGHTED or ITEM_TEXT)
  end
end

function Menu:layout()
  local y = 0
  for _, cat in ipairs(self.cats) do
    cat.clip.y = y
    y = y + cat.height
    if cat.open then
      for _, it in ipairs(cat.items) do
        y = y + it.height
      end
    end
  end
end

function Menu:open(i)
  local cat = self.cats[i]
  if not cat or cat.open or #cat.items == 0 then
    return
  end
  for k, other in ipairs(self.cats) do
    if k ~= i and other.open then
      self:close(k)
    end
  end
  cat.open = true
  cat.head:gotoAndPlay("_open")
  labelColor(cat, cat.over)
  for _, it in ipairs(cat.items) do
    it.clip.visible = true
    it.clip:gotoAndPlay("_show")
  end
  ui.sound("GuiAccordionMenuOpen")
  self:layout()
end

function Menu:close(i)
  local cat = self.cats[i]
  if not cat or not cat.open then
    return
  end
  cat.open = false
  cat.head:gotoAndPlay("_close")
  labelColor(cat, false)
  for _, it in ipairs(cat.items) do
    it.clip.visible = false
    it.clip:gotoAndStop("_hide")
  end
  self:layout()
end

function Menu:isOpen(i)
  return self.cats[i] ~= nil and self.cats[i].open
end

function Menu:heading(i)
  return self.cats[i] and self.cats[i].head
end

function Menu:item(i, k)
  local cat = self.cats[i]
  return cat and cat.items[k] and cat.items[k].clip
end

function Menu:hitRegion(i, k)
  if k then
    local it = self:item(i, k)
    return it and it:find("menuItemMC.hitRegion")
  end
  local head = self:heading(i)
  return head and head:child("hitRegion")
end

local function newHeading(menu, i, def)
  local holder = menu.holder
  local clip = holder:attach("std_MouseAccordionButtonSymbol", "menuItem" .. (i - 1), BASE_DEPTH + i - 1)
  if not clip then
    return nil
  end
  local cat = { clip = clip, items = {}, open = false, enabled = def.enabled ~= false, index = i }
  cat.head = clip:attach("menuButtonContentClipSymbol", "menuItem0", BASE_DEPTH)
  local label = ui.string(def.label) or def.label
  setText(cat.head:find("text_underMC.labelTF"), label)
  setText(cat.head:find("text_underMC.labelShadowTF"), label)
  setText(cat.head:find("menuItemName.labelTF"), label)
  labelColor(cat, false)
  cat.head:gotoAndStop("_unhighlight")
  cat.height = lineHeight(cat.head)
  local headX = cat.head.x
  local y = cat.height
  for k, itemDef in ipairs(def.items or {}) do
    local it = { index = k, enabled = itemDef.enabled ~= false }
    it.clip = clip:attach("menuItemContentClipSymbol", "menuItem" .. k, BASE_DEPTH + k)
    if it.clip then
      it.clip.x = headX + ITEM_INDENT
      it.clip.y = y
      local text = ui.string(itemDef.label) or itemDef.label
      setText(it.clip:find("menuItemMC.menuItemName.labelTF"), text)
      setText(it.clip:find("menuItemMC.menuItemName.shadowTF"), text)
      itemColor(it, false)
      local mc = it.clip:child("menuItemMC")
      if mc then
        mc:gotoAndStop(it.enabled and "_enable" or "_disable")
      end
      it.height = lineHeight(it.clip)
      y = y + it.height
      it.clip.visible = false
      it.clip:gotoAndStop("_hide")
      cat.items[#cat.items + 1] = it
    end
  end
  -- the mouse
  local hit = cat.head:child("hitRegion")
  if hit then
    hit:on("enter", function()
      if not cat.enabled and #cat.items == 0 then
        return
      end
      cat.over = true
      if not cat.open then
        cat.head:gotoAndPlay("_highlight")
      end
      labelColor(cat, true)
    end)
    hit:on("leave", function()
      if not cat.enabled and #cat.items == 0 then
        return
      end
      cat.over = false
      if not cat.open then
        cat.head:gotoAndPlay("_unhighlight")
      end
      labelColor(cat, false)
    end)
    hit:on("click", function()
      if not cat.enabled and #cat.items == 0 then
        return
      end
      if #cat.items == 0 then
        ui.sound("GuiAccordionMenuOpen")
      end
      if menu.onClick then
        menu.onClick(i, nil)
      end
      if #cat.items > 0 then
        if cat.open then
          menu:close(i)
        else
          menu:open(i)
        end
      end
    end)
  end
  for _, it in ipairs(cat.items) do
    local itemHit = it.clip:find("menuItemMC.hitRegion")
    local mc = it.clip:child("menuItemMC")
    if itemHit then
      itemHit:on("enter", function()
        if cat.open and it.enabled then
          mc:gotoAndPlay("_highlight")
          itemColor(it, true)
        end
      end)
      itemHit:on("leave", function()
        if cat.open and it.enabled then
          mc:gotoAndPlay("_unhighlight")
          itemColor(it, false)
        end
      end)
      itemHit:on("click", function()
        if cat.open and it.enabled then
          ui.sound("GuiAccordionMenuItemSelected")
          if menu.onClick then
            menu.onClick(i, it.index)
          end
        end
      end)
    end
  end
  return cat
end

function accordion.new(holder, headings, onClick)
  local menu = setmetatable({ holder = holder, cats = {}, onClick = onClick }, Menu)
  for i, def in ipairs(headings) do
    local cat = newHeading(menu, i, def)
    if cat then
      menu.cats[#menu.cats + 1] = cat
    end
  end
  menu:layout()
  return menu
end

return accordion
