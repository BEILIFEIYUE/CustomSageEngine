-- hud/disconnect.lua -- CustomSageEngine (R9.3): the disconnect screen of a network game (feg_m_disconnect), over the in-game
-- interface while a player is not heard from (game.network().disconnect; Zero Hour's DisconnectManager decides it:
-- the game waits for them, then drops them).
--
-- The screen, and what its class did (done here): "shadeMC" (the game darkened behind it), "disconnectMC": the title,
-- the rules, "entry0" .. "entry5" (a player not heard from each: "playerTF" the name, "timeTF" the seconds until the
-- game goes on without them; DISCONNECT_INFO), "quitButton" (out of the game: game.networkQuit). It shows while it is
-- wanted and goes by itself.
--
-- disconnect.update(ms) (hud/tactical.lua, every frame)  disconnect.isShown()  disconnect.rows() -> { { name, time },
-- ... } (what its entries show; tests)  disconnect.quitButton() (tests)

local ui = require("ui")
local button = require("cafe.button")

local disconnect = {}

local SCREEN = "feg_m_disconnect"
local ENTRIES = 6
local EVERY_MS = 250

local s = nil
local waited = 0

local function setText(field, text)
  if field and field.kind == "text" then
    field.text = text
  end
end

local function fill(info)
  if not s or not s.panel then
    return
  end
  s.rows = {}
  for i = 1, ENTRIES do
    local entry = s.panel:child("entry" .. (i - 1))
    local p = info.players[i]
    if entry then
      entry.visible = p ~= nil
      if p then
        local time = p.seconds >= 0 and tostring(p.seconds) or ""
        setText(entry:child("playerTF"), p.name)
        setText(entry:child("timeTF"), time)
        s.rows[#s.rows + 1] = { name = p.name, time = time }
      end
    end
  end
end

local controller = {}

function controller.onShow(screen)
  s = { screen = screen, rows = {} }
  s.panel = screen:child("disconnectMC")
  s.quit = button.make(s.panel and s.panel:child("quitButton"), "$APT:DISCONNECTQUITGAME", function()
    game.networkQuit()
  end)
end

function controller.onHide(screen)
  s = nil
end

-- (the keys are its own while it is shown)
function controller.onKey(screen, key, down)
  return true
end

function disconnect.update(ms)
  waited = waited + (ms or 0)
  if waited < EVERY_MS then
    return
  end
  waited = 0
  local info = game.network()
  local wanted = info ~= nil and info.disconnect
  if wanted and not s then
    print("disconnect: shown (" .. #info.players .. " not heard from)")
    ui.show(SCREEN, nil, controller)
  elseif not wanted and s then
    print("disconnect: gone")
    ui.hide(SCREEN)
    s = nil
  end
  if s and info then
    fill(info)
  end
end

function disconnect.isShown()
  return s ~= nil
end

function disconnect.rows()
  return s and s.rows or {}
end

function disconnect.quitButton()
  return s and s.quit
end

function disconnect.close()
  if s then
    ui.hide(SCREEN)
    s = nil
  end
end

return disconnect
