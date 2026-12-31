-- hud/chat.lua -- CustomSageEngine (R9.3): the in-game chat of a network game (TacticalTextChatDialog), over the in-game
-- interface. ENTER opens it (hud/tactical.lua, a network game only): to everyone; SHIFT + ENTER: to the allies. What is
-- typed shows in its line ("panel.messageText"); ENTER says it (game.chat) and closes it, ESC closes it. What is said
-- comes back as the game's messages (game.messages(), drawn by the game).
--
-- chat.open(allies)  chat.close()  chat.isOpen()  chat.key(key, down, repeated, shift, caps) -> whether it took it
-- chat.text() -> what is typed (tests)

local ui = require("ui")
local textinput = require("cafe.textinput")

local chat = {}

local SCREEN = "tacticaltextchatdialog"
local MAX_LENGTH = 100
local CARET = "|"

local s = nil

local function show()
  if not s or not s.field or not s.field.alive then
    return
  end
  local to = s.allies and (ui.string("GUI:ChatAllies") or "Allies") or (ui.string("GUI:ChatEveryone") or "All")
  s.field.text = to .. ": " .. s.text .. CARET
end

local controller = {}

function controller.onShow(screen, args)
  s = { screen = screen, text = "", allies = args and args.allies or false }
  local holder = screen:find("panel.messageText")
  if holder then
    for _, c in ipairs(holder:children()) do
      if c.kind == "text" then
        s.field = c
      end
    end
  end
  show()
end

function controller.onHide(screen)
  s = nil
end

function chat.open(allies)
  if s then
    return true
  end
  return ui.show(SCREEN, { allies = allies }, controller) ~= nil
end

function chat.close()
  if s then
    ui.hide(SCREEN)
  end
  s = nil
end

function chat.isOpen()
  return s ~= nil
end

function chat.text()
  return s and s.text
end

function chat.key(key, down, repeated, shift, caps)
  if not s then
    return false
  end
  if not down then
    return true
  end
  if key == "ESC" then
    chat.close()
  elseif key == "ENTER" then
    local text, allies = s.text, s.allies
    chat.close()
    if not text:match("^%s*$") then
      local ok, why = game.chat(text, allies)
      if not ok then
        print("chat: " .. tostring(why))
      end
    end
  elseif key == "BACKSPACE" then
    s.text = s.text:sub(1, -2)
    show()
  else
    local c = textinput.typed(key, shift, caps)
    if c and #s.text < MAX_LENGTH then
      s.text = s.text .. c
      show()
    end
  end
  return true
end

return chat
