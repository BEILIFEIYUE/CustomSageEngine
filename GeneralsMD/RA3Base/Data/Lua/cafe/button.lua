-- cafe/button.lua -- OpenCNC (R7.6): Red Alert 3's standard button (std_MouseButton, a Cafe2 component) as the screens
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
-- button.make(holder, label, onClick [, options]) -> b, or nil and why. label: a string key ("GUI:...", "$GUI:...") or a
--   text. options: content ("<screen>:<export>": default "std_mousebutton:buttonContentSymbol"), states (false: one frame
--   only), click, rollover (sounds; "" none)
--   b:enable(on)   b:setLabel(label)   b.content: the content (an interface object)   b.enabled

local ui = require("ui")

local button = {}
button.__index = button

local SOUNDS = {
  buttoncontentsymbol = { click = "GuiShellStandardButtonClick", rollover = "GuiShellStandardButtonRollOver" },
  startpositionbuttoncontent = { click = "GuiStartPositionClick", rollover = "" },
  tabbuttoncontentclip = { click = "GuiShellMinorSelection", rollover = "" },
}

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
    click = options.click or sounds.click,
    rollover = options.rollover or sounds.rollover,
  }, button)
  b:setLabel(label)
  local function frame(name)
    if b.states then
      content:gotoAndStop(name)
    end
  end
  frame("default")
  content:on("enter", function()
    if b.enabled then
      frame("roll over")
      if b.rollover ~= "" then
        ui.sound(b.rollover)
      end
    end
  end)
  content:on("leave", function()
    if b.enabled then
      frame("default")
    end
  end)
  content:on("press", function()
    if b.enabled then
      frame("_downState")
      if b.click ~= "" then
        ui.sound(b.click)
      end
    end
  end)
  content:on("click", function()
    if b.enabled then
      frame("roll over")
      if b.onClick then
        b.onClick(b)
      end
    end
  end)
  return b
end

function button:setLabel(label)
  local t = text(label)
  for _, path in ipairs({ "labelMC.labelTF", "labelShadowTF.labelTF" }) do
    local field = self.content.alive and self.content:find(path)
    if field and field.kind == "text" then
      field.text = t ~= "" and (t .. "&Outline") or t
    end
  end
end

function button:enable(on)
  self.enabled = on and true or false
  if self.content.alive then
    if self.states then
      self.content:gotoAndStop(self.enabled and "default" or "_disable")
    end
    self.content.enabled = self.enabled
  end
end

return button
