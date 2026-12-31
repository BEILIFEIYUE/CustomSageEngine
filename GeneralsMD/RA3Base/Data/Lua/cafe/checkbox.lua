-- cafe/checkbox.lua -- CustomSageEngine (R7.7): Red Alert 3's check box (std_MouseCheckBox, a Cafe2 component): the skirmish
-- screen's rules.
--
-- The screens place it as "std_MouseCheckBoxSymbol" (empty), the content its construct event names (m_contentSymbol:
-- checkBoxContentClipSymbol, GameSetupCheckBoxContentClip) attached into it at depth 100: "_disable", "_unselected",
-- "_unselectedRollover", ...; in it "checkBoxMC" ("_unChecked", "_checked", "_disabledUnChecked", "_disabledChecked"),
-- "labelMC.labelTF", "hitRegion". A press turns it over (GuiShellMinorSelection).
--
-- checkbox.new(holder [, onChange]) -> box, or nil and why: onChange(box, checked)
-- box:set(checked)   box:checked()   box:enable(on)   box.content

local ui = require("ui")

local checkbox = {}
local Box = {}
Box.__index = Box

local function show(self)
  local content = self.content
  if not content.alive then
    return
  end
  local mark = content:child("checkBoxMC")
  if self.enabled then
    content:gotoAndPlay(self.over and "_unselectedRollover" or "_unselected")
    if mark then
      mark:gotoAndPlay(self.on and "_checked" or "_unChecked")
    end
  else
    content:gotoAndPlay("_disable")
    if mark then
      mark:gotoAndPlay(self.on and "_disabledChecked" or "_disabledUnChecked")
    end
  end
end

function Box:set(on)
  self.on = on and true or false
  show(self)
end

function Box:checked()
  return self.on
end

function Box:enable(on)
  self.enabled = on and true or false
  show(self)
end

function checkbox.new(holder, onChange, options)
  if not holder or not holder.alive then
    return nil, "no check box"
  end
  options = options or {}
  local params = holder:params() or {}
  local symbol = params.m_contentSymbol or "checkBoxContentClipSymbol"
  local content, why = holder:attach("std_mousecheckbox:" .. symbol, "contentClip", 100)
  if not content then
    return nil, why
  end
  local self = setmetatable({ holder = holder, content = content, on = false, enabled = true, onChange = onChange }, Box)
  local label = content:find("labelMC.labelTF")
  if label and label.kind == "text" then
    label.text = options.label or ""
  end
  local hit = content:child("hitRegion")
  if hit then
    hit:on("enter", function()
      self.over = true
      show(self)
    end)
    hit:on("leave", function()
      self.over = false
      show(self)
    end)
    hit:on("press", function()
      if not self.enabled then
        return
      end
      ui.sound("GuiShellMinorSelection")
      self.on = not self.on
      show(self)
      if self.onChange then
        self.onChange(self, self.on)
      end
    end)
  end
  show(self)
  return self
end

return checkbox
