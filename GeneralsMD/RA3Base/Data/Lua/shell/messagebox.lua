-- shell/messagebox.lua -- CustomSageEngine (R7.8): Red Alert 3's message box (feg_m_messageBox), over whatever is shown: a
-- question with up to four answers (the replays' DELETE asks first).
--
-- The screen, and what its class did (done here; the original asked the game for MESSAGE_INFO and answered it with
-- %Message_Response): "shadeMC" (a grey shade over the whole screen: what is under it takes no mouse), "messageBoxMC":
-- "panelTopMC", "panelMiddleMC", "panelBottomMC" (the panel), "titleTF" (the title, outlined), "messageTF" (the text),
-- "button1" .. "button4" (std_MouseButton, 190 apart: as many as there are answers, the others hidden, the shown ones
-- in the middle of the four places). Sound Gui_GlobalShell_LoadingLights when it opens; ESC answers the last answer.
--
-- messagebox.show{ title (a string key or a text), text, buttons = { { label, fn }, ... } } -> true, or false and why;
--   an answer's click closes the box, then calls its fn
-- messagebox.close()  messagebox.isOpen()  messagebox.buttons() -> the buttons shown (cafe/button.lua: their content
--   is where to click)  messagebox.state() -> { title, text, labels } (for tests)

local ui = require("ui")
local button = require("cafe.button")

local messagebox = {}

local SCREEN = "feg_m_messagebox"
local PLACES = 4
-- Retail feg_m_messagebox.apt constants (char 0 action @ 0x1E54: showMessageBox & onShow):
local PADDING = 5
local OVERLAP_OFFSET = 4
local PANEL_TOP_MIN_Y = -42.10      -- panelTopMC y=-3.95 + shape top -38.15
local PANEL_MIDDLE_X = -54
local PANEL_MIDDLE_Y = 23.9
local PANEL_MIDDLE_W = 781.45       -- shape bounds 0.1 .. 781.55
local PANEL_MIDDLE_BASE_H = 359.95  -- shape bounds 0.05 .. 360.0
local PANEL_BOTTOM_H = 95.95        -- shape bounds -0.6 .. 95.95
local MSG_Y = 69.35
local MSG_BOX_H = 217.6             -- edittext bounds -2 .. 215.6
local BTN_CONTENT_W = 165           -- std_mousebutton content width (button1.getWidth())
local BTN_H = 56                    -- std_mousebutton height
local s = nil		-- while it is open

local function label(key)
  if type(key) ~= "string" then
    return ""
  end
  return ui.string((key:gsub("^%$", ""))) or key
end

local function coverShade(shade)
  if not shade or not shade.alive then
    return
  end
  local w, h = ui.viewport()
  local scale = math.min(w / 1365, h / 768)
  if scale <= 0 then
    return
  end
  -- shadeMC is a 1280x720 button shape on the 1365x768 stage
  shade.x = -(w - 1365 * scale) * 0.5 / scale - 4
  shade.y = -(h - 768 * scale) * 0.5 / scale - 4
  shade.scaleX = (w / scale + 8) / 1280
  shade.scaleY = (h / scale + 8) / 720
end

local function layoutMessageBox(screen)
  if not s or not screen or not screen.alive then
    return
  end
  coverShade(screen:child("shadeMC"))
  local box = screen:child("messageBoxMC")
  if not box or not box.alive then
    return
  end
  local text = box:child("messageTF")
  local measured = text and text.textHeight or nil
  local msgH = math.max(MSG_BOX_H, (measured and measured > 0) and (measured + 8) or 0)
  local messageBottom = MSG_Y + msgH
  local btnY = messageBottom + PADDING
  local answers = s.answers or {}
  local count = math.min(#answers, PLACES)
  local buttonWidth = 2 * PADDING + BTN_CONTENT_W
  local buttonBarWidth = count * buttonWidth
  local buttonBarX = (PANEL_MIDDLE_W - buttonBarWidth) * 0.5 + PANEL_MIDDLE_X

  for i = 1, PLACES do
    local holder = box:child("button" .. i)
    if holder then
      local shown = i <= count
      holder.visible = shown
      if shown then
        holder.x = buttonBarX + (i - 1) * buttonWidth
        holder.y = btnY
      end
    end
  end

  local bodyHeight = PADDING + msgH + (count > 0 and BTN_H or 0)
  local middle = box:child("panelMiddleMC")
  if middle then
    middle.y = PANEL_MIDDLE_Y
    middle.scaleY = bodyHeight / PANEL_MIDDLE_BASE_H
  end
  local bottom = box:child("panelBottomMC")
  local bottomY = PANEL_MIDDLE_Y + bodyHeight - OVERLAP_OFFSET
  if bottom then
    bottom.y = bottomY
    if not bottom.playing then
      bottom:play()
    end
  end
  -- Retail feg_m_messageBox::onShow() (0x023A3..0x023BF): messageBoxMC._y = 360 - messageBoxMC._height / 2
  local totalHeight = (bottomY + PANEL_BOTTOM_H) - PANEL_TOP_MIN_Y
  box.y = 360 - totalHeight * 0.5
  s.appliedMsgH = msgH
end

local controller = {}

function controller.onShow(screen, args)
  s = s or {}
  s.screen = screen
  local box = screen:child("messageBoxMC")
  local shade = screen:child("shadeMC")
  if shade then
    shade.visible = true
    coverShade(shade)
    -- (what is under it takes no mouse)
    shade:on("press", function() end)
  end
  local title = box and box:child("titleTF")
  local text = box and box:child("messageTF")
  s.title, s.text = label(args.title), label(args.text)
  if title and title.kind == "text" then
    title.text = s.title .. "&Outline"
  end
  if text and text.kind == "text" then
    -- Retail feg_m_messageBox::showMessageBox() (0x02203..0x0220F) appends "&Outline" to messageTF.text as well
    text.text = (s.text ~= "" and (s.text .. "&Outline") or "")
  end
  s.buttons, s.labels = {}, {}
  local answers = args.buttons or {}
  s.answers = answers
  for i = 1, PLACES do
    local holder = box and box:child("button" .. i)
    local answer = answers[i]
    if holder then
      holder.visible = answer ~= nil
      if answer then
        local fn = answer[2]
        local b = button.make(holder, answer[1], function()
          messagebox.close()
          if fn then
            fn()
          end
        end)
        s.buttons[#s.buttons + 1] = b
        s.labels[#s.labels + 1] = label(answer[1])
      end
    end
  end
  layoutMessageBox(screen)
  ui.sound("Gui_GlobalShell_LoadingLights")
end

function controller.onUpdate(screen, ms)
  if not s or not screen or not screen.alive then
    return
  end
  coverShade(screen:child("shadeMC"))
  local text = screen:find("messageBoxMC.messageTF")
  if text and text.textHeight and (text.textHeight + 8) > (s.appliedMsgH or MSG_BOX_H) then
    layoutMessageBox(screen)
  end
end

function controller.onKey(screen, name, down, repeated)
  if name == "ESC" then
    if down and not repeated and s and s.answers and #s.answers > 0 then
      local fn = s.answers[#s.answers][2]
      messagebox.close()
      if fn then
        fn()
      end
    end
    return true
  end
  -- (the box has the keyboard while it is open)
  return true
end

function controller.onHide(screen)
  s = nil
end

function messagebox.show(args)
  if s then
    messagebox.close()
  end
  s = {}
  local screen, why = ui.show(SCREEN, args or {}, controller)
  if not screen then
    s = nil
    return false, why
  end
  return true
end

function messagebox.close()
  if s then
    ui.hide(SCREEN)
    s = nil
  end
end

function messagebox.isOpen()
  return s ~= nil
end

function messagebox.buttons()
  return s and s.buttons or {}
end

function messagebox.state()
  return s and { title = s.title, text = s.text, labels = s.labels }
end

return messagebox
