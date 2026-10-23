-- shell/messagebox.lua -- OpenCNC (R7.8): Red Alert 3's message box (feg_m_messageBox), over whatever is shown: a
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
local STEP = 190
local s = nil		-- while it is open

local function label(key)
  if type(key) ~= "string" then
    return ""
  end
  return ui.string((key:gsub("^%$", ""))) or key
end

local controller = {}

function controller.onShow(screen, args)
  s = s or {}
  s.screen = screen
  local box = screen:child("messageBoxMC")
  local shade = screen:child("shadeMC")
  if shade then
    shade.visible = true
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
    text.text = s.text
  end
  s.buttons, s.labels = {}, {}
  local answers = args.buttons or {}
  -- the places' middle: the shown buttons around it
  local first = box and box:child("button1")
  local x0 = first and first.x or 0
  local middle = x0 + (PLACES - 1) * STEP / 2
  for i = 1, PLACES do
    local holder = box and box:child("button" .. i)
    local answer = answers[i]
    if holder then
      holder.visible = answer ~= nil
      if answer then
        holder.x = middle - (#answers - 1) * STEP / 2 + (i - 1) * STEP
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
  s.answers = answers
  ui.sound("Gui_GlobalShell_LoadingLights")
end

function controller.onKey(screen, name, down)
  if name == "ESC" and down and s and s.answers and #s.answers > 0 then
    local fn = s.answers[#s.answers][2]
    messagebox.close()
    if fn then
      fn()
    end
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
