-- cafe/button.lua -- OpenCNC (R7.6): Red Alert 3's standard button (std_MouseButton, a Cafe2 component) as the screens
-- place it: a "std_MousebuttonSymbol" holding "visualReferenceMC", the designer's box. Its class (not run here) put the
-- button's content in it, "buttonContentSymbol", with the label its m_label names (a string key, "$GUI:...").
--
-- The content: "_disable" (frame 1), "default", "roll over", "_downState", "_intro", "_outtro"; "labelMC.labelTF" its
-- label (and "labelShadowTF.labelTF" the label's shadow); "hitRegion" where it takes the mouse.
--
-- button.make(holder, label, onClick) -> b, or nil and why. label: a string key ("GUI:...", "$GUI:...") or a text.
--   b:enable(on)   b:setLabel(label)   b.content: the content (an interface object)   b.enabled

local ui = require("ui")

local button = {}
button.__index = button

local function text(label)
  if not label then
    return ""
  end
  local key = label:gsub("^%$", "")
  return ui.string(key) or label
end

function button.make(holder, label, onClick)
  if not holder or not holder.alive then
    return nil, "no holder"
  end
  local reference = holder:child("visualReferenceMC")
  if reference then
    reference.visible = false
  end
  local content, why = holder:attach("std_mousebutton:buttonContentSymbol", "content")
  if not content then
    return nil, why
  end
  local b = setmetatable({ content = content, enabled = true, onClick = onClick }, button)
  b:setLabel(label)
  content:gotoAndStop("default")
  content:on("enter", function()
    if b.enabled then
      content:gotoAndStop("roll over")
    end
  end)
  content:on("leave", function()
    if b.enabled then
      content:gotoAndStop("default")
    end
  end)
  content:on("press", function()
    if b.enabled then
      content:gotoAndStop("_downState")
    end
  end)
  content:on("click", function()
    if b.enabled then
      content:gotoAndStop("roll over")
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
      field.text = t
    end
  end
end

function button:enable(on)
  self.enabled = on and true or false
  if self.content.alive then
    self.content:gotoAndStop(self.enabled and "default" or "_disable")
    self.content.enabled = self.enabled
  end
end

return button
