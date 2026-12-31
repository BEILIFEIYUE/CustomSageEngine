-- shell/lansetup.lua -- CustomSageEngine (R9.2): a network game's setup (fem_m_lanGameSetup), the controller of the screen
-- "fem_m_langamesetup" (after the lobby has made or joined a game: shell/lanlobby.lua).
--
-- The screen, and what its classes (GameSetupBase, fem_m_lanGameSetup) did, done here through game.lan (GameClient/
-- RA3Lan.h: the host keeps the setup and tells the others): what it shares with the skirmish's setup is
-- shell/setupscreen.lua (this is its model for a network game). Up to 12 players (16 slots in the game; a map for more
-- than six: twelve rows in two columns).
--   "gameSettings": "mapTabButton" and "rulesTabButton" (the map panel or the rules panel shown); the map list, the
--     money and the start positions are the host's (the others see them).
--   "slotMC_1" .. "slotMC_6" (the multiplayer rows): the host chooses who plays the other slots (open, closed, a
--     computer of a difficulty; a player's slot: open or closed puts the player out), a computer's commander, and the
--     faction, team and colour of its own slot and the computers'; the others theirs. A start position clicked: the
--     host's own or the next computer's (as the skirmish's), the others' own. "readyCheckBox": a player has accepted the
--     setup (the host's changes take it back); the others tick their own.
--   "chatComponent" (cafe/chat.lua): what is said in the game's setup, and what the game says (who came, who left, the
--     countdown).
--   "playButton" (the host's only: the game starts once all have accepted; why not, in the chat), "backButton" (out of
--     the game: the lobby again). The host gone, the lobby again.
--
-- For scripts (tests): lansetup.ui() -> { mapList, slots (rows: status, faction, personality, team, color, ready),
-- positions, money, play, back, chat, mapTab, rulesTab, big }; lansetup.setup() -> game.lan.setup() as shown.

local ui = require("ui")
local button = require("cafe.button")
local chat = require("cafe.chat")
local dropdown = require("cafe.dropdown")
local setupscreen = require("shell.setupscreen")

local lansetup = {}

local POLL_MS = 200
local SYSTEM_COLOR = 0xFFFFCB
local BIG_ROWS = setupscreen.BIG_ROWS
local STATES = { "open", "closed", "easy", "medium", "hard", "brutal" }
local STATE_LABELS = { open = "GUI:OPEN", closed = "GUI:CLOSED", easy = "GUI:EASYAI", medium = "GUI:MEDIUMAI",
                       hard = "GUI:HARDAI", brutal = "GUI:BRUTALAI" }
-- the screen's rows are the multiplayer ones (playerSlotMC) at x 196.5
local ROW_ORIGIN = 196.5
local LAYOUT = {
  rowOrigin = ROW_ORIGIN,
  playerRows = true,
  -- (the ready boxes in the columns too: a little smaller than the skirmish's)
  big = { scale = 0.7, left = 100, right = 1265, top = 474, rowX = -146, depth = 300 },
  -- the panel's own pieces: its plates (88, 102), the lines under the rows (89 .. 94) and between the columns (95 ..
  -- 101), the headings (103 .. 110: VoIP, Mute, Name, Faction, AI, Team, Colour, Ready), the title (111)
  parts = function(d)
    if d == 88 or d == 102 then
      return "back"
    elseif d >= 89 and d <= 101 then
      return "line", d - 88, d >= 95
    elseif d >= 103 and d <= 110 then
      return "heading", d - 102
    elseif d == 111 then
      return "title"
    end
    return nil
  end,
}
LAYOUT.bigHeadingX = function(o)
  local B = LAYOUT.big
  local x = o.x - ROW_ORIGIN
  if x < 140 then
    return nil		-- (VoIP, Mute: not in the columns)
  end
  return B.left + (x + B.rowX) * B.scale
end

local s = nil

local str = setupscreen.str

local function say(text)
  if s and s.chat then
    s.chat:add(text, SYSTEM_COLOR)
  end
end

local function result(ok, why)
  if not ok then
    say(tostring(why))
  end
  return ok
end

-- --- the model (shell/setupscreen.lua) ---------------------------------------------------------------

local model = {}

local function setup()
  return s and s.setup
end

function model.slots()
  local st = setup()
  local out = {}
  for i = 1, BIG_ROWS do
    local c = st and st.slots[i]
    if c then
      out[i] = { state = c.state, name = c.name, faction = c.faction, color = c.color,
                 team = c.team >= 0 and c.team + 1 or 0, position = c.position, personality = c.personality,
                 accepted = c.accepted, hasMap = c.hasMap, isLocal = c["local"] }
    else
      out[i] = { state = "closed", faction = -1, color = -1, team = 0, position = -1, personality = "" }
    end
  end
  return out
end

function model.map()
  local st = setup()
  if not st then
    return nil
  end
  for _, m in ipairs(model.maps) do
    if string.lower(m.file) == string.lower(st.map) then
      return m
    end
  end
  return nil
end

function model.money()
  local st = setup()
  return st and st.money or 0
end

local function host()
  local st = setup()
  return st ~= nil and st.host
end

local function isLocal(i)
  local st = setup()
  return st ~= nil and st.localSlot == i
end

local function isAI(state)
  return state == "easy" or state == "medium" or state == "hard" or state == "brutal"
end

function model.status(i, capacity)
  local st = setup()
  local slot = st and st.slots[i]
  if not slot then
    return { str(STATE_LABELS.closed, "closed") }, { "closed" }, "closed", false
  end
  if slot.state == "player" then
    if host() and not isLocal(i) then
      -- (open or closed puts the player out)
      return { slot.name, str(STATE_LABELS.open, "open"), str(STATE_LABELS.closed, "closed") },
             { "player", "open", "closed" }, "player", true
    end
    return { slot.name }, { "player" }, "player", false
  end
  if host() and i <= capacity then
    local shown = {}
    for k, state in ipairs(STATES) do
      shown[k] = str(STATE_LABELS[state], state)
    end
    return shown, STATES, slot.state, true
  end
  return { str(STATE_LABELS[slot.state] or STATE_LABELS.closed, slot.state) }, { slot.state }, slot.state, false
end

function model.editable(i, what)
  local st = setup()
  local slot = st and st.slots[i]
  if not slot or st.starting then
    return false
  end
  if what == "observe" then
    return isLocal(i)
  end
  if isLocal(i) then
    return what ~= "personality"
  end
  return host() and isAI(slot.state)
end

function model.change(i, what, value)
  local st = setup()
  local slot = st and st.slots[i]
  if not slot then
    return
  end
  if what == "status" then
    if value ~= "player" and value ~= slot.state then
      result(game.lan.setSlot(i, value, isAI(slot.state) and slot.personality or ""))
    end
  elseif what == "personality" then
    result(game.lan.setSlot(i, slot.state, value))
  else
    local options = {}
    options[what] = what == "team" and (value > 0 and value - 1 or -1) or value
    if isLocal(i) then
      result(game.lan.setMine(options))
    else
      result(game.lan.setSlotOptions(i, options))
    end
  end
  s.setup = game.lan.setup() or s.setup
end

function model.chooseMap(m)
  result(game.lan.setMap(m.file))
  s.setup = game.lan.setup() or s.setup
end

function model.mapEditable()
  return host() and not setup().starting
end

function model.setMoney(amount)
  if host() then
    result(game.lan.setMoney(amount))
    s.setup = game.lan.setup() or s.setup
  end
end

function model.rulesEditable()
  return host() and not setup().starting
end

-- a start position clicked: the host's own or the next computer's (after its owner), then none; the others' own
function model.cyclePosition(position)
  local st = setup()
  if not st or st.starting then
    return
  end
  local slots = st.slots
  local owner = nil
  for i, slot in ipairs(slots) do
    if slot.position == position and setupscreen.occupied(slot) then
      owner = i
    end
  end
  local function mine(i)
    return isLocal(i) or (host() and isAI(slots[i].state))
  end
  local function put(i, p)
    if isLocal(i) then
      return result(game.lan.setMine({ position = p }))
    end
    return result(game.lan.setSlotOptions(i, { position = p }))
  end
  if owner and not mine(owner) then
    return		-- (another player's)
  end
  if not host() then
    put(st.localSlot, owner and -1 or position)
  else
    local m = model.map()
    local capacity = m and m.players or 2
    local nextOne = nil
    for i = (owner or 0) + 1, math.min(#slots, capacity) do
      if mine(i) and setupscreen.playing(slots[i]) then
        nextOne = i
        break
      end
    end
    if owner then
      put(owner, -1)
    end
    if nextOne then
      put(nextOne, position)
    end
  end
  s.setup = game.lan.setup() or s.setup
end

function model.ready(i)
  local st = setup()
  local slot = st and st.slots[i]
  if not slot or slot.state ~= "player" then
    return nil
  end
  if i == 1 then
    return true, false		-- (the host)
  end
  return slot.accepted, isLocal(i) and not host() and not slot.accepted and slot.hasMap
end

function model.setReady(i, on)
  if on and isLocal(i) then
    result(game.lan.accept())
  end
end

-- --- the screen ------------------------------------------------------------------------------------

local function refresh()
  if not s then
    return
  end
  s.setup = game.lan.setup() or s.setup
  if s.view then
    s.view:refresh()
  end
  if s.play then
    s.play:enable(host() and not s.setup.starting)
  end
end

local function showPanel(rules)
  local settings = s.settings
  local map = settings and settings:child("mapPanel")
  local r = settings and settings:child("rulesPanel")
  if map then
    map.visible = not rules
  end
  if r then
    r.visible = rules
  end
  if s.mapTab then
    s.mapTab:setSelected(not rules)
  end
  if s.rulesTab then
    s.rulesTab:setSelected(rules)
  end
end

local function tab(holder, rules)
  local p = holder and holder:params() or {}
  local content = p.m_contentSymbol and ("fe_m_assetsgamesetup:" .. p.m_contentSymbol) or nil
  return button.make(holder, p.m_label or (rules and "$Rules" or "$Map"), function()
    showPanel(rules)
  end, { content = content, selectable = true })
end

local function back()
  local shell = require("shell.shell")
  game.lan.leave()
  shell.go("lanlobby")
end

local function poll()
  if not s then
    return
  end
  local shell = require("shell.shell")
  local changed = false
  for _, e in ipairs(game.lan.events()) do
    if e.kind == "chat" then
      local line = e.chatType == "emote" and (e.player .. " " .. e.text)
                   or (e.chatType == "system" and e.text or ("[" .. e.player .. "] " .. e.text))
      if s.chat then
        s.chat:add(line, e.chatType == "system" and SYSTEM_COLOR or nil)
      end
    elseif e.kind == "changed" then
      changed = true
    elseif e.kind == "timer" then
      say(str("LAN:GameStartTimerPlural", "The game starts in %d seconds"):gsub("%%d", tostring(e.seconds)))
    elseif e.kind == "left" or e.kind == "hostLeft" then
      if e.kind == "hostLeft" then
        print("lansetup: the host has left")
      end
      shell.go("lanlobby")
      return
    elseif e.kind == "start" then
      print("lansetup: the game starts")
    end
  end
  if changed or not game.lan.setup() then
    if not game.lan.setup() and not game.lan.isOpen() then
      shell.go("main")
      return
    end
    refresh()
  end
end

function lansetup.onShow(screen)
  s = { screen = screen }
  local shell = require("shell.shell")
  shell.title(screen)
  s.setup = game.lan.setup()
  if not s.setup then
    print("lansetup: not in a game's setup")
    s.setup = { slots = {}, map = "", money = 0, host = false, localSlot = 0, starting = false }
  end
  model.maps = game.maps()
  s.settings = screen:child("gameSettings")
  s.view = setupscreen.new(screen, s.settings, model, LAYOUT)
  s.mapTab = tab(s.settings and s.settings:child("mapTabButton"), false)
  s.rulesTab = tab(s.settings and s.settings:child("rulesTabButton"), true)
  showPanel(false)
  s.chat = chat.new(screen:child("chatComponent"), {
    onSend = function(_, text)
      result(game.lan.chat(text))
    end,
  })
  s.back = button.make(screen:child("backButton"), "$Back", back)
  s.play = button.make(screen:child("playButton"), "$StartGame", function()
    local ok, why = game.lan.start()
    print("lansetup: " .. (ok and "starting" or ("cannot start: " .. tostring(why))))
    result(ok, why)
    refresh()
  end)
  if s.play then
    s.play.content.visible = s.setup.host
  end
  refresh()
  s.timer = ui.every(POLL_MS, poll)
  print("lansetup: " .. (s.setup.host and "hosting" or "joined") .. " " .. tostring(s.setup.name) .. ", slot "
        .. tostring(s.setup.localSlot))
end

function lansetup.onHide(screen)
  if s then
    if s.timer then
      ui.cancel(s.timer)
    end
    if s.view then
      s.view:close()
    end
  end
  s = nil
end

function lansetup.onKey(screen, key, down, repeated, shift, caps)
  if s and s.chat and s.chat:key(key, down, repeated, shift, caps) then
    return true
  end
  if key == "ESC" and down then
    if dropdown.opened then
      dropdown.opened:close()
    else
      back()
    end
    return true
  end
  return false
end

-- --- for scripts -----------------------------------------------------------------------------------

function lansetup.ui()
  if not s then
    return nil
  end
  local v = s.view
  local slots = {}
  for i, row in ipairs(v.rows) do
    slots[i] = row
  end
  return { mapList = v.mapList, slots = slots, positions = v.positions, money = v.moneyMenu, play = s.play,
           back = s.back, chat = s.chat, mapTab = s.mapTab, rulesTab = s.rulesTab, big = v.big, maps = v.maps }
end

function lansetup.setup()
  return s and s.setup
end

return lansetup
