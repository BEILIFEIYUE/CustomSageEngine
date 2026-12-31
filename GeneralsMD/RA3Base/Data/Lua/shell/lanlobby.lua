-- shell/lanlobby.lua -- CustomSageEngine (R9.2): the network games' lobby (fem_m_lanLobby), the controller of the screen
-- "fem_m_lanlobby" (main menu: VERSUS > Network).
--
-- The screen, and what its class did (done here, through game.lan: GameClient/RA3Lan.h, Zero Hour's LAN protocol):
--   "playerList" (cafe/listbox.lua: the players in the lobby, their names; LAN_PLAYERLIST), "serverList" (the games
--   announced: their hosts, players and map; LAN_GAMELIST; a double click joins), their scroll bars, "chatComponent"
--   (cafe/chat.lua: what is said in the lobby); "joinButton" (the chosen game: %LanJoinGame), "createButton" (a game
--   of our own: %LanCreateGame), "backButton" (out of the lobby: %LanShutdown; the main menu). Entering the screen
--   enters the lobby (%LanInit). Made or joined, a game's setup follows (shell/lansetup.lua, FEM_LAN_SETUP).
--
-- For scripts (tests): lanlobby.ui() -> { players, games (the list boxes), chat, join, create, back }, lanlobby.games()
-- -> game.lan.games() as shown, lanlobby.choose(index) (as a click on the game).

local ui = require("ui")
local button = require("cafe.button")
local chat = require("cafe.chat")
local listbox = require("cafe.listbox")
local scrollbar = require("cafe.scrollbar")

local lanlobby = {}

local POLL_MS = 200
local ENTRY_HEIGHT = 25
local PLAYER_ENTRIES = 20
local SERVER_ENTRIES = 15
local SYSTEM_COLOR = 0xFFFFCB

local s = nil

local function str(key, fallback)
  return ui.string((key:gsub("^%$", ""))) or fallback or key
end

local function mapTitle(file)
  for _, m in ipairs(s.maps) do
    if string.lower(m.file) == string.lower(file) then
      return m.title
    end
  end
  return (file:match("([^\\/]+)%.map$")) or file
end

local function list(clip, barClip, columns, entries)
  local p = clip and clip:params() or {}
  local bar = scrollbar.new(barClip)
  local height = tonumber(p.m_renderHeight) or 200
  local l = listbox.new(clip, {
    columns = columns,
    entryHeight = ENTRY_HEIGHT,
    entries = entries or tonumber(p.m_numEntries) or math.max(1, math.floor(height / ENTRY_HEIGHT)),
    width = tonumber(p.m_renderWidth),
    height = height,
    padding = tonumber(p.m_vPadding) or 2,
    margin = tonumber(p.m_backgroundMargin) or 2,
    background = true,
    alternate = p.m_alternateBackgroundColors == "true"
                and { tonumber(p.m_backgroundColor1) or 0x280607, tonumber(p.m_backgroundColor2) or 0 } or nil,
    scrollbar = bar,
  })
  if l and bar then
    bar.clip.x = clip.x + l.width - bar:width()
    bar.clip.y = clip.y
    bar:setSize(l.height)
  end
  return l
end

local function updateButtons()
  local index = s.gamesList and s.gamesList:selected()
  local g = index and s.games[index]
  local open = game.lan.isOpen()
  if s.join then
    s.join:enable(open and g ~= nil and not g.inProgress and g.open > 0)
  end
  if s.create then
    s.create:enable(open)
  end
end

local function refreshLists()
  local players = game.lan.players()
  local names = {}
  for i, p in ipairs(players) do
    names[i] = p.name
  end
  if s.playersList then
    s.playersList:setColumn(1, names)
    s.playersList:refresh()
  end
  -- the games, the chosen one kept chosen
  local index = s.gamesList and s.gamesList:selected()
  local chosen = index and s.games[index] and s.games[index].ip
  s.games = game.lan.games()
  local hosts, counts, maps = {}, {}, {}
  local again = nil
  for i, g in ipairs(s.games) do
    hosts[i] = g.inProgress and { "[" .. g.name .. "]", 0x808080 } or g.name
    counts[i] = tostring(g.players) .. "/" .. tostring(g.players + g.open)
    maps[i] = mapTitle(g.map)
    if g.ip == chosen then
      again = i
    end
  end
  if s.gamesList then
    s.gamesList:setColumn(1, hosts)
    s.gamesList:setColumn(2, counts)
    s.gamesList:setColumn(3, maps)
    s.gamesList:select(again)
  end
  updateButtons()
end

local function join(index)
  local ok, why = game.lan.join(index)
  if not ok and s.chat then
    s.chat:add(tostring(why), SYSTEM_COLOR)
  end
  return ok, why
end

local function poll()
  if not s then
    return
  end
  local shell = require("shell.shell")
  for _, e in ipairs(game.lan.events()) do
    if e.kind == "chat" then
      local line = e.chatType == "emote" and (e.player .. " " .. e.text)
                   or (e.chatType == "system" and e.text or ("[" .. e.player .. "] " .. e.text))
      if s.chat then
        s.chat:add(line, e.chatType == "system" and SYSTEM_COLOR or nil)
      end
    elseif e.kind == "created" or e.kind == "joined" then
      shell.go("lansetup")
      return
    elseif e.kind == "joinFailed" or e.kind == "error" then
      if s.chat then
        s.chat:add(str("LAN:JoinFailed", "Join failed") .. ": " .. tostring(e.text), SYSTEM_COLOR)
      end
    end
  end
  refreshLists()
end

function lanlobby.onShow(screen)
  s = { screen = screen, games = {}, maps = game.maps() }
  local shell = require("shell.shell")
  shell.title(screen)
  s.playersList = list(screen:child("playerList"), screen:child("playerListScrollBar"),
                       { { width = 434, left = 4, right = 20 } }, PLAYER_ENTRIES)
  s.gamesList = list(screen:child("serverList"), screen:child("serverListScrollBar"),
                     { { width = 196, left = 4 }, { width = 60 }, { width = 178, right = 20 } }, SERVER_ENTRIES)
  if s.gamesList then
    s.gamesList.onSelect = function(_, index, before)
      local now = ui.time()
      if index == before and s.lastClick and now - s.lastClick < 400 then
        join(index)
      end
      s.lastClick = now
      updateButtons()
    end
  end
  s.chat = chat.new(screen:child("chatComponent"), {
    onSend = function(_, text)
      local ok, why = game.lan.chat(text)
      if not ok then
        s.chat:add(tostring(why), SYSTEM_COLOR)
      end
    end,
  })
  s.join = button.make(screen:child("joinButton"), "$JOINGAMEBUTTON", function()
    local index = s.gamesList and s.gamesList:selected()
    if index then
      join(index)
    end
  end)
  s.create = button.make(screen:child("createButton"), "$AcceptCreate", function()
    local ok, why = game.lan.host()
    if not ok and s.chat then
      s.chat:add(tostring(why), SYSTEM_COLOR)
    end
  end)
  s.back = button.make(screen:child("backButton"), "$Back", function()
    game.lan.close()
    shell.go("main")
  end)
  local ok, why = game.lan.open()
  if not ok and s.chat then
    s.chat:add(tostring(why), SYSTEM_COLOR)
  end
  print("lanlobby: " .. (ok and ("in the lobby as " .. game.lan.name()) or ("no lobby: " .. tostring(why))))
  refreshLists()
  s.timer = ui.every(POLL_MS, poll)
end

function lanlobby.onHide(screen)
  if s and s.timer then
    ui.cancel(s.timer)
  end
  s = nil
end

function lanlobby.onKey(screen, key, down, repeated, shift, caps)
  if s and s.chat and s.chat:key(key, down, repeated, shift, caps) then
    return true
  end
  if key == "ESC" and down then
    game.lan.close()
    require("shell.shell").go("main")
    return true
  end
  return false
end

-- --- for scripts -----------------------------------------------------------------------------------

function lanlobby.ui()
  if not s then
    return nil
  end
  return { players = s.playersList, games = s.gamesList, chat = s.chat, join = s.join, create = s.create,
           back = s.back }
end

function lanlobby.games()
  return s and s.games or {}
end

function lanlobby.choose(index)
  if not s or not s.gamesList or not s.games[index] then
    return false
  end
  s.gamesList:select(index)
  updateButtons()
  return true
end

return lanlobby
