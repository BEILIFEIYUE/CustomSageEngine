-- cafe/button.lua -- CustomSageEngine (R7.6): Red Alert 3's standard button (std_MouseButton, a Cafe2 component) as the screens
-- place it: a "std_MousebuttonSymbol" holding "visualReferenceMC", the designer's box. Its class (not run here) put the
-- button's content in it, "buttonContentSymbol", with the label its m_label names (a string key, "$GUI:...").
--
-- The content: "_disable" (frame 1), "default", "roll over", "_downState", "_intro", "_outtro"; "labelMC.labelTF" its
-- label (and "labelShadowTF.labelTF" the label's shadow); "hitRegion" where it takes the mouse. (R7.7) Other contents:
-- the start positions' "startPositionButtonContent" (one frame: no states), as the placement's construct event names
-- it (m_contentSymbol); the label is drawn outlined ("&Outline", as the class did). Sounds as the class's:
-- buttonContentSymbol GuiShellStandardButtonClick (pressed), GuiShellStandardButtonRollOver; startPositionButtonContent
-- GuiStartPositionClick.
--
-- (R7.7) Contents with the class's own states ("_unselected", "_unselectedRollover", "_selected", "_selectedRollover",
-- "_downState", "_disable": the options screen's tabs, tabButtonContentClip): options.selectable; b:setSelected(on)
-- shows it chosen (std_Mousebutton_visual's doSelect). The label's colour as the class set it, (R10.10) on every button
-- (its doUnselect, doUnselectedRollover, doDisable, visual_mouseDownEvent: the skirmish's Back / Load / Begin were
-- white, the field's own colour): 0xFF8300, rolled over 0xFFFFCB, disabled or pressed 0xB6B6B6; its shadow black.
--
-- button.make(holder, label, onClick [, options]) -> b, or nil and why. label: a string key ("GUI:...", "$GUI:...") or a
--   text. options: content ("<screen>:<export>": default "std_mousebutton:buttonContentSymbol"), states (false: one frame
--   only), selectable (the class's states), click, rollover (sounds; "" none)
--   b:enable(on)   b:setLabel(label)   b:setSelected(on)   b.content: the content (an interface object)   b.enabled
--   b.selected

local ui = require("ui")

local button = {}
button.__index = button

local SOUNDS = {
  buttoncontentsymbol = { click = "GuiShellStandardButtonClick", rollover = "GuiShellStandardButtonRollOver" },
  startpositionbuttoncontent = { click = "GuiStartPositionClick", rollover = "" },
  tabbuttoncontentclip = { click = "GuiShellMinorSelection", rollover = "" },
}

local LABEL_COLOR, LABEL_ROLLOVER, LABEL_DISABLED = 0xFF8300, 0xFFFFCB, 0xB6B6B6

local function text(label)
  if not label then
    return ""
  end
  local key = label:gsub("^%$", "")
  return ui.string(key) or label
end

function button.make(holder, label, onClick, options)
  if not holder or not holder.alive then
    return nil, "no holder"
  end
  options = options or {}
  local reference = holder:child("visualReferenceMC")
  if reference then
    reference.visible = false
  end
  local symbol = options.content or "std_mousebutton:buttonContentSymbol"
  local content, why = holder:attach(symbol, "content")
  if not content then
    return nil, why
  end
  local kind = string.lower(symbol:match("[^:]*$"))
  local sounds = SOUNDS[kind] or { click = "", rollover = "" }
  local b = setmetatable({
    content = content,
    enabled = true,
    onClick = onClick,
    states = options.states ~= false,
    selectable = options.selectable and true or false,
    selected = false,
    over = false,
    click = options.click or sounds.click,
    rollover = options.rollover or sounds.rollover,
  }, button)
  b:setLabel(label)
  local function frame(name)
    if b.states then
      content:gotoAndStop(name)
    end
  end
  b.show = function()
    if not content.alive then
      return
    end
    if not b.selectable then
      frame(b.enabled and (b.over and "roll over" or "default") or "_disable")
      b:labelColor(not b.enabled and LABEL_DISABLED or (b.over and LABEL_ROLLOVER or LABEL_COLOR))
      return
    end
    if not b.enabled then
      frame("_disable")
    elseif b.selected then
      frame(b.over and "_selectedRollover" or "_selected")
    else
      frame(b.over and "_unselectedRollover" or "_unselected")
    end
    b:labelColor(not b.enabled and LABEL_DISABLED or (b.over and LABEL_ROLLOVER or LABEL_COLOR))
  end
  b.show()
  content:on("enter", function()
    if b.enabled then
      b.over = true
      b.show()
      if b.rollover ~= "" then
        ui.sound(b.rollover)
      end
    end
  end)
  content:on("leave", function()
    b.over = false
    if b.enabled then
      b.show()
    end
  end)
  content:on("press", function()
    if b.enabled then
      frame("_downState")
      b:labelColor(LABEL_DISABLED)
      if b.click ~= "" then
        ui.sound(b.click)
      end
    end
  end)
  content:on("click", function()
    if b.enabled then
      b.show()
      if b.onClick then
        b.onClick(b)
      end
    end
  end)
  return b
end

function button:labelColor(color)
  local field = self.content.alive and self.content:find("labelMC.labelTF")
  if field and field.kind == "text" then
    field.textColor = color
  end
  -- (std_Mousebutton_labelShadow_textColor: black)
  local shadow = self.content.alive and self.content:find("labelShadowTF.labelTF")
  if shadow and shadow.kind == "text" then
    shadow.textColor = 0x000000
  end
end

function button:setSelected(on)
  self.selected = on and true or false
  self.show()
end

function button:setLabel(label)
  local t = text(label)
  -- (the shadow: a clip with its field, or the field itself)
  for _, path in ipairs({ "labelMC.labelTF", "labelShadowTF.labelTF", "labelShadowTF" }) do
    local field = self.content.alive and self.content:find(path)
    if field and field.kind == "text" then
      field.text = t ~= "" and (t .. "&Outline") or t
    end
  end
end

function button:enable(on)
  self.enabled = on and true or false
  if self.content.alive then
    if not self.enabled then
      self.over = false
    end
    self.show()
    self.content.enabled = self.enabled
  end
end

return button
