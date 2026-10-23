-- cafe/textinput.lua -- OpenCNC (R7.8): Red Alert 3's text input field (std_mouseTextInputField, a Cafe2 component):
-- the name a replay is saved as (feg_m_saveLoadMenu).
--
-- The movie (std_mouseTextInputFieldSymbol): "_disable", "_highlight", "_unhighlight"; "hitRegion" (a button: where it
-- takes the mouse); "TextFieldMC": "BGImgLeft", "BGImgMiddle" (stretched to the field's width), "BGImgRight", "dataTF"
-- (the text, Lucida Sans Unicode 24). Its class (not run here) had the game's keyboard while it had the focus; here a
-- click on it gives it the focus ("_highlight"), and the keys it is given while it has it type: the letters (shift or
-- caps lock: capitals), the digits, space, "-" ("_" with shift), "."; BACKSPACE takes the last one away; ENTER calls
-- onEnter; ESC, or a click elsewhere, takes the focus away ("_unhighlight"). A bar after the text shows the focus.
--
-- textinput.new(holder [, options]) -> field, or nil and why. holder: the placement the field goes in (its m_width:
--   the field's width); options: width, maxLength (default 64), onEnter(field), onChange(field)
-- field:text()  field:setText(text)  field:focus(on)  field:hasFocus()  field:enable(on)
-- field:key(name, down, repeated, shift, caps) -> whether it took it (a screen's onKey gives it its keys)
-- field.content: the symbol (an interface object)

local ui = require("ui")

local textinput = {}
local Field = {}
Field.__index = Field

local SYMBOL = "std_mousetextinputfield:std_mouseTextInputFieldSymbol"
local LEFT, RIGHT = 28, 9.5		-- the background's left part ends there; its right part is that wide
local DEFAULT_WIDTH = 200
local CARET = "|"

-- the character a key types (nil: none)
local function typed(name, shift, caps)
  if #name == 1 and name:match("%a") then
    local upper = (shift and not caps) or (caps and not shift)
    return upper and name:upper() or name:lower()
  end
  if #name == 1 and name:match("%d") and not shift then
    return name
  end
  if name == "SPACE" then
    return " "
  elseif name == "MINUS" then
    return shift and "_" or "-"
  elseif name == "PERIOD" and not shift then
    return "."
  end
  return nil
end

-- (R9.3) the character a key types, for other fields (the in-game chat's)
textinput.typed = typed

function textinput.new(holder, options)
  if not holder or not holder.alive then
    return nil, "no holder"
  end
  options = options or {}
  local content, why = holder:attach(SYMBOL, "field")
  if not content then
    return nil, why
  end
  local p = holder:params() or {}
  local f = setmetatable({
    content = content,
    value = "",
    focused = false,
    enabled = true,
    maxLength = options.maxLength or 64,
    onEnter = options.onEnter,
    onChange = options.onChange,
  }, Field)
  f:size(options.width or tonumber(p.m_width) or DEFAULT_WIDTH)
  f.data = content:find("TextFieldMC.dataTF")
  local hit = content:child("hitRegion")
  if hit then
    hit:on("click", function()
      if f.enabled then
        f:focus(true)
      end
    end)
  end
  -- (a press elsewhere takes the focus away)
  f.watch = ui.watchPress(function(obj)
    if not f.focused then
      return
    end
    local o = obj
    while o and o.id ~= content.id do
      o = o.parent
    end
    if not o then
      f:focus(false)
    end
  end)
  f:show()
  return f
end

-- the background to the width; the hit region over it
function Field:size(width)
  local tf = self.content:child("TextFieldMC")
  local middle = tf and tf:child("BGImgMiddle")
  local right = tf and tf:child("BGImgRight")
  if middle then
    local x0, _, x1 = middle:localBounds()
    local w = x0 and (x1 - x0) / (middle.scaleX ~= 0 and middle.scaleX or 1) or 31
    if w > 0 then
      middle.scaleX = math.max(0, width - LEFT - RIGHT) / w
    end
  end
  if right then
    right.x = width - RIGHT
  end
  local hit = self.content:child("hitRegion")
  if hit then
    local x0, _, x1 = hit:localBounds()
    local w = x0 and (x1 - x0) / (hit.scaleX ~= 0 and hit.scaleX or 1) or 85
    if w > 0 then
      hit.scaleX = width / w
    end
  end
  self.width = width
end

function Field:show()
  if not self.content.alive then
    return
  end
  self.content:gotoAndStop(not self.enabled and "_disable" or (self.focused and "_highlight" or "_unhighlight"))
  if self.data and self.data.alive then
    self.data.text = self.value .. (self.focused and CARET or "")
  end
end

function Field:text()
  return self.value
end

function Field:setText(text)
  self.value = tostring(text or ""):sub(1, self.maxLength)
  self:show()
end

function Field:focus(on)
  self.focused = (on and self.enabled) and true or false
  self:show()
end

function Field:hasFocus()
  return self.focused
end

function Field:enable(on)
  self.enabled = on and true or false
  if not self.enabled then
    self.focused = false
  end
  self:show()
end

function Field:key(name, down, repeated, shift, caps)
  if not self.focused then
    return false
  end
  if not down then
    return true
  end
  if name == "ESC" then
    self:focus(false)
    return true
  elseif name == "ENTER" then
    if self.onEnter then
      self.onEnter(self)
    end
    return true
  elseif name == "BACKSPACE" then
    if #self.value > 0 then
      self.value = self.value:sub(1, -2)
      self:show()
      if self.onChange then
        self.onChange(self)
      end
    end
    return true
  end
  local c = typed(name, shift, caps)
  if c and #self.value < self.maxLength then
    self.value = self.value .. c
    self:show()
    if self.onChange then
      self.onChange(self)
    end
  end
  return true
end

function Field:close()
  if self.watch then
    ui.cancel(self.watch)
    self.watch = nil
  end
end

return textinput
