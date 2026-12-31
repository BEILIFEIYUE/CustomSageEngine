-- cafe/radio.lua -- CustomSageEngine (R7.7): Red Alert 3's radio buttons (std_mouseRadioButton and its controller,
-- std_mouseRadioButtonController: Cafe2 components), the statistics screen's tabs.
--
-- The screens place a controller ("std_mouseRadioButtonControllerSymbol", empty; its construct event's m_name) and the
-- buttons ("std_mouseRadioButtonSymbol", empty), each naming its controller (m_controller), its label (m_label: a string
-- key) and its content (m_contentSymbol: a movie clip the screen exports), which the class attached into it at depth
-- 100: "_disable", "_unselected", "_unselectedRollover", ...; in it "checkBoxMC" ("_unChecked", "_checked"),
-- "labelMC.labelTF" (the label; the content's "checkBoxMC.LabelTF" shows it too: its variable is the label's) and
-- "hitRegion". A press checks the button and unchecks the others of its controller (sound GuiShellMinorSelection); a
-- button checked already is left alone.
--
-- radio.group([onChange]) -> group: onChange(group, button) after a press checked a button
-- group:add(holder [, options]) -> button, or nil and why. options: content ("<screen>:<export>"; default the export
--   its m_contentSymbol names, of the screen it is shown in), label (a string key or a text; default its m_label)
-- group:check(button) (onChange not called)   group:checked() -> button   group.buttons
-- button:enable(on)   button.content   button.holder   button.checked

local ui = require("ui")

local radio = {}
local Group = {}
Group.__index = Group
local Button = {}
Button.__index = Button

local CONTENT_DEPTH = 100

local function applyLabels(b)
  local content = b.content
  if not content or not content.alive then
    return
  end
  local hasDirectLabel = false
  for _, path in ipairs({ "checkBoxMC.LabelTF", "LabelTF" }) do
    local field = content:find(path)
    if field and field.kind == "text" then
      hasDirectLabel = true
      field.text = b.text or ""
      field.textColor = (b.checked or b.over) and 0xFFFFFF or 0xFF8300
    end
  end
  local labelMC = content:child("labelMC")
  if hasDirectLabel then
    if labelMC and labelMC.alive then
      labelMC.visible = false
    end
  else
    local labelMCField = content:find("labelMC.labelTF")
    if labelMCField and labelMCField.kind == "text" then
      labelMCField.text = b.text or ""
    end
  end
  for _, path in ipairs({ "checkBoxMC.ShadowTF", "ShadowTF" }) do
    local shadow = content:find(path)
    if shadow and shadow.kind == "text" then
      shadow.text = b.plain or ""
      shadow.textColor = 0x000000
    end
  end
end

local function show(b)
  local content = b.content
  if not content.alive then
    return
  end
  if b.enabled then
    content:gotoAndPlay(b.over and (b.checked and "_selectedRollover" or "_unselectedRollover")
                        or (b.checked and "_selected" or "_unselected"))
    if not content:child("checkBoxMC") then
      content:gotoAndPlay(b.over and "_unselectedRollover" or "_unselected")
    end
    local mark = content:child("checkBoxMC")
    if mark then
      mark:gotoAndPlay(b.checked and "_checked" or "_unChecked")
    end
  else
    content:gotoAndPlay("_disable")
    local mark = content:child("checkBoxMC")
    if mark then
      mark:gotoAndPlay(b.checked and "_disabledChecked" or "_disabledUnChecked")
    end
  end
  applyLabels(b)
end

local function labelText(label)
  if not label or label == "" then
    return "", ""
  end
  local suffix = nil
  local base = label
  for _, s in ipairs({ "&Outline", "&DropShadow" }) do
    if #base >= #s and base:sub(-#s):lower() == s:lower() then
      suffix = s
      base = base:sub(1, #base - #s)
      break
    end
  end
  local plain = ui.string((base:gsub("^%$", ""))) or base
  return suffix and (plain .. suffix) or plain, plain
end

function Button:enable(on)
  self.enabled = on and true or false
  show(self)
end

function Group:check(b)
  for _, other in ipairs(self.buttons) do
    other.checked = other == b
    show(other)
  end
end

function Group:checked()
  for _, b in ipairs(self.buttons) do
    if b.checked then
      return b
    end
  end
  return nil
end

function Group:add(holder, options)
  if not holder or not holder.alive then
    return nil, "no radio button"
  end
  options = options or {}
  local params = holder:params() or {}
  local symbol = options.content
  if not symbol then
    if not params.m_contentSymbol then
      return nil, "no content symbol"
    end
    symbol = holder.screen .. ":" .. params.m_contentSymbol
  end
  local content, why = holder:attach(symbol, "contentClip", CONTENT_DEPTH)
  if not content and not options.content and params.m_contentSymbol then
    content = holder:attach("std_mouseradiobutton:" .. params.m_contentSymbol, "contentClip", CONTENT_DEPTH)
  end
  if not content then
    return nil, why
  end
  local text, plain = labelText(options.label or params.m_label)
  local b = setmetatable({ group = self, holder = holder, content = content, enabled = true, checked = false,
                           over = false, text = text, plain = plain }, Button)
  content:on("frame", function()
    applyLabels(b)
  end)
  local mark = content:child("checkBoxMC")
  if mark then
    mark:on("frame", function()
      applyLabels(b)
    end)
  end
  applyLabels(b)
  local hit = content:child("hitRegion")
  if hit then
    hit:on("enter", function()
      b.over = true
      show(b)
    end)
    hit:on("leave", function()
      b.over = false
      show(b)
    end)
    hit:on("press", function()
      if not b.enabled or b.checked then
        return
      end
      ui.sound("GuiShellMinorSelection")
      self:check(b)
      if self.onChange then
        self.onChange(self, b)
      end
    end)
  end
  self.buttons[#self.buttons + 1] = b
  show(b)
  return b
end

function radio.group(onChange)
  return setmetatable({ buttons = {}, onChange = onChange }, Group)
end

return radio
