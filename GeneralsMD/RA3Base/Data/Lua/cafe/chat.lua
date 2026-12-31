-- cafe/chat.lua -- CustomSageEngine (R9.2): Red Alert 3's chat box (chatComponent): the network lobby's and a network game's
-- setup (fem_m_lanLobby, fem_m_lanGameSetup).
--
-- The screens place "chatComponentSymbol" with its size in the construct event (m_width, m_height: the lobby's 465 x
-- 213, the setup's 399 x 259). In it: "uiScrollingTextBox" (a list box, cafe/listbox.lua: the lines said, the newest at
-- the bottom), "uiScrollBar" (cafe/scrollbar.lua, at its right), "chatInputBox" (a text field, cafe/textinput.lua, at
-- the bottom) and "sendButton" (chatSendButtonSymbol, at the field's right). Here they are laid out to the box's size as
-- its class did; ENTER in the field, or the button, says what is typed (onSend) and empties the field.
--
-- chat.new(holder [, options]) -> box, or nil and why. options: onSend(box, text), maxLines (default 200)
-- box:add(text [, color (0xRRGGBB)])   box:clear()   box:lines() -> { text, ... }
-- box:key(name, down, repeated, shift, caps) -> whether it took it (the screen's onKey gives it its keys)
-- box.list, box.field, box.send

local ui = require("ui")
local button = require("cafe.button")
local listbox = require("cafe.listbox")
local scrollbar = require("cafe.scrollbar")
local textinput = require("cafe.textinput")

local chat = {}
local Box = {}
Box.__index = Box

local LINE_HEIGHT = 20
local GADGET_OFFSET = 3
local SEND_WIDTH = 26
local TEXT_COLOR = 0xFF8300

function Box:add(text, color)
  local lines = self.texts
  lines[#lines + 1] = { tostring(text), color or TEXT_COLOR }
  while #lines > self.maxLines do
    table.remove(lines, 1)
  end
  if self.list then
    self.list:setColumn(1, lines)
    self.list:refresh()
    self.list:show(#lines)
  end
end

function Box:clear()
  self.texts = {}
  if self.list then
    self.list:setColumn(1, self.texts)
    self.list:refresh()
  end
end

function Box:lines()
  local out = {}
  for i, l in ipairs(self.texts) do
    out[i] = l[1]
  end
  return out
end

local function say(self)
  if not self.field then
    return
  end
  local text = self.field:text()
  if text:match("^%s*$") then
    return
  end
  self.field:setText("")
  if self.onSend then
    self.onSend(self, text)
  end
end

function Box:key(name, down, repeated, shift, caps)
  if not self.field or not self.field:hasFocus() then
    return false
  end
  return self.field:key(name, down, repeated, shift, caps)
end

function chat.new(holder, options)
  if not holder or not holder.alive then
    return nil, "no chat box"
  end
  options = options or {}
  local p = holder:params() or {}
  local width = tonumber(p.m_width) or 465
  local height = tonumber(p.m_height) or 213
  local self = setmetatable({ holder = holder, texts = {}, maxLines = options.maxLines or 200, onSend = options.onSend },
                            Box)
  local bar = scrollbar.new(holder:child("uiScrollBar"))
  local listClip = holder:child("uiScrollingTextBox")
  local lp = listClip and listClip:params() or {}
  local barWidth = bar and bar:width() or 16
  local listX, listY = 2, 2
  self.list = listbox.new(listClip, {
    columns = { { width = math.max(1, width - barWidth - 6), left = 4, right = barWidth + 2, fontSize = 14 } },
    entryHeight = LINE_HEIGHT,
    entries = math.max(1, math.floor(height / LINE_HEIGHT)),
    width = width,
    height = height,
    margin = tonumber(lp.m_backgroundMargin) or 3,
    background = true,
    highlights = false,
    selectable = false,
    scrollbar = bar,
  })
  if self.list and listClip then
    listClip.x, listClip.y = listX, listY
  end
  if bar then
    bar.clip.x = listX + width - barWidth
    bar.clip.y = listY
    bar:setSize(height)
  end
  local inputWidth = math.max(40, width - SEND_WIDTH)
  local inputX, inputY = listX, listY + height + GADGET_OFFSET
  local fieldHolder = holder:child("chatInputBox")
  self.field = textinput.new(fieldHolder, {
    width = inputWidth,
    maxLength = 100,
    onEnter = function()
      say(self)
    end,
  })
  if fieldHolder then
    fieldHolder.x, fieldHolder.y = inputX, inputY
  end
  local sendHolder = holder:child("sendButton")
  if sendHolder then
    sendHolder.x, sendHolder.y = inputX + inputWidth, inputY
    self.send = button.make(sendHolder, "", function()
      say(self)
    end, { content = "chatcomponent:chatSendButtonSymbol", selectable = true })
  end
  return self
end

return chat
