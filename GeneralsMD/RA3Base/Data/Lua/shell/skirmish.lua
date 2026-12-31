-- shell/skirmish.lua -- CustomSageEngine (R7.7): the skirmish's setup (fes_m_skirmishGameSetup), the controller of the screen
-- "fes_m_skirmishgamesetup".
--
-- The screen, and what its classes (GameSetupBase, fes_m_skirmishGameSetup) did, done here: the original kept the setup
-- in the game (QueryGameEngine?MP_MAP_LIST, PLAYER_STATUS, ...; %SetMap, %SetPlayerStatus, ...); here this script keeps
-- it (skirmish.setup(), for the session) and game.startSkirmish starts the game it describes (%StartGame). What the
-- setup screens share (the map and rules panels, the slots' rows, twelve rows in two columns for a map for more than
-- six) is shell/setupscreen.lua (R9.2); this is its model for a skirmish.
--   "gameSettings" (gameSettings_skirmish): the map panel and the rules panel side by side.
--   "slotMC_1" .. "slotMC_6": a slot each: "playerSlotOptions" (the local player's name; for the others Closed or the
--     computer's difficulty: Easy, Medium, Hard, Brutal), "factionOptions" (Random, Allies, Soviets, Rising Sun, their
--     flags; the local player may watch: Observer), "personalityOptions" (the computer's commander: Random or the
--     faction's), "teamOptions" (-, 1 .. 4), "colorOptions" (Random and the colours no other slot has).
--   A start position's button gives it to the next slot (CycleStartPositionOwner).
--   CustomSageEngine (ours, not the original's: for watching the computers play): a seventh row, and a local player who watches
--   (Observer) is not one of the map's players: a map for six takes him and six computers.
--   "backButton" (the main menu), "playButton" (the game starts), "loadButton" (saved games: not there, disabled); the
--     title bar (SKIRMISH).
--
-- For scripts (tests): skirmish.setup() -> { map, money, slots = { { state, faction, color, team, position,
-- personality }, ... } }; skirmish.ui() -> { mapList, slots = { { status, faction, personality, team, color } (the
-- drop-down menus, cafe/dropdown.lua) }, positions = { button, ... }, money, play, back }; skirmish.maps();
-- skirmish.chooseMap(index); skirmish.start() -> true, or false and why.

local ui = require("ui")
local button = require("cafe.button")
local dropdown = require("cafe.dropdown")
local setupscreen = require("shell.setupscreen")

local skirmish = {}

local ROWS, BIG_ROWS = setupscreen.ROWS, setupscreen.BIG_ROWS
local SLOTS = BIG_ROWS + 2		-- the slots kept: a map's twelve players and who watches them (two columns of seven)
local STATES = { "closed", "easy", "medium", "hard", "brutal" }
local STATE_LABELS = { closed = "GUI:CLOSED", easy = "GUI:EASYAI", medium = "GUI:MEDIUMAI", hard = "GUI:HARDAI",
                       brutal = "GUI:BRUTALAI" }
local DEFAULT_MAP = "map_mp_2_feasel1"
-- the screen's rows are at x 207.5; the headings' menus (player, faction, personality, team, colour): where they are in
-- the screen's row and in the multiplayer one (playerSlotMC: its drop-down menus from x 146 to 892)
local ROW_ORIGIN = 207.5
local ROW_X = { -11, 326.7, 474, 710, 836 }
local BIG_ROW_X = { 146, 436.4, 530.4, 730.8, 803.2 }
local LAYOUT = {
  rowOrigin = ROW_ORIGIN,
  playerRows = false,
  rows = ROWS + 1,
  -- the two columns of twelve slots
  big = { scale = 0.76, left = 100, right = 1265, top = 474, rowX = -146, depth = 300 },
  -- the panel's own pieces: its plates (46, 57), the lines between the rows (47 .. 52) and between the columns (53 ..
  -- 56), the headings over the row's menus (58 .. 62, in their order), the title (63)
  parts = function(d)
    if d == 46 or d == 57 then
      return "back"
    elseif d >= 47 and d <= 56 then
      return "line", d - 46, d >= 53
    elseif d >= 58 and d <= 62 then
      return "heading", d - 57
    elseif d == 63 then
      return "title"
    end
    return nil
  end,
}
LAYOUT.bigHeadingX = function(o)
  local B, k = LAYOUT.big, o.heading
  return B.left + (BIG_ROW_X[k] + B.rowX + (o.x - ROW_ORIGIN - ROW_X[k])) * B.scale
end

local s = nil			-- what is shown
local setup = nil		-- what is set up (kept for the session)
local maps = nil		-- the maps (the screen's; tests may give their own)

local str = setupscreen.str

local function newSlot(state)
  return { state = state, faction = -1, color = -1, team = 0, position = -1, personality = "" }
end

local function defaultSetup()
  local rules = game.skirmishRules()
  local t = { map = DEFAULT_MAP, money = rules.defaultMoney or 10000, slots = {} }
  for i = 1, SLOTS do
    t.slots[i] = newSlot(i == 1 and "player" or (i == 2 and "medium" or "closed"))
  end
  return t
end

local function mapNamed(name)
  for i, m in ipairs(maps or {}) do
    if m.name == name or m.file == name then
      return m, i
    end
  end
  return nil
end

local function currentMap()
  return (mapNamed(setup.map)) or (maps and maps[1])
end

local occupied, playing = setupscreen.occupied, setupscreen.playing

-- the slots there is room for on the map: its players, and one more while the local player watches (he takes no start
-- position; RA3Game::startSkirmish counts who plays the same way)
local function slotCapacity()
  local m = currentMap()
  local first = setup.slots[1]
  return math.min((m and m.players or 2) + (first and first.faction == -2 and 1 or 0), SLOTS)
end

-- CustomSageEngine (E243 12-13, the third cycle's group 2 no. 16 V1 SKIRMISH_REMEMBER: the playtest 12-09 issue 1) the last skirmish's setup, kept
-- between games as the original keeps it: game.saveSkirmish when a game starts, game.skirmishSaved when the screen first shows (the
-- user's data folder, RA3Skirmish.ini; nil with CSE_RA3_SKIRMISH_REMEMBER_OLD=1 or while a test script runs: the default, as before).
-- What the game no longer has (a map, money, faction, colour, team, start position) falls back to the default's; the map, the
-- positions past it and the commanders are checked as a choice is (onShow, fitToMap, personalityFits).
local function remembered()
  local t = game.skirmishSaved and game.skirmishSaved()
  if type(t) ~= "table" or type(t.slots) ~= "table" then
    return nil
  end
  local d = defaultSetup()
  if type(t.map) == "string" and t.map ~= "" then
    d.map = t.map
  end
  for _, v in ipairs(game.skirmishRules().money or {}) do
    if v == t.money then
      d.money = v
    end
  end
  local templates, colors = {}, #game.colors()
  for _, f in ipairs(game.factions()) do
    templates[f.template] = true
  end
  local usedColor, usedPosition = {}, {}
  for i = 1, SLOTS do
    local saved, slot = t.slots[i], d.slots[i]
    if type(saved) == "table" then
      if i > 1 then
        slot.state = "closed"
        for _, st in ipairs(STATES) do
          if saved.state == st then
            slot.state = st
          end
        end
      end
      if occupied(slot) then
        local f, c, team, p = saved.faction, saved.color, saved.team, saved.position
        if f == -1 or templates[f] or (f == -2 and i == 1) then
          slot.faction = f
        end
        if type(c) == "number" and c >= 0 and c < colors and not usedColor[c] then
          slot.color, usedColor[c] = c, true
        end
        if type(team) == "number" and team >= 0 and team <= 4 then
          slot.team = team
        end
        if type(p) == "number" and p >= 0 and not usedPosition[p] then
          slot.position, usedPosition[p] = p, true
        end
        if type(saved.personality) == "string" then
          slot.personality = saved.personality
        end
        if slot.faction == -2 then
          slot.position, slot.color, slot.team = -1, -1, 0
        end
      end
    end
  end
  return d
end

-- (E243, V1 SKIRMISH_REMEMBER) the setup a game starts with, kept for the next time
local function remember()
  if game.saveSkirmish then
    game.saveSkirmish(setup)
  end
end

-- --- the setup's rules (what the original's engine checked) -----------------------------------------

-- the slots there is no room for are closed; start positions it does not have, none; a commander not of the slot's
-- side, the side's own
local function fitToMap()
  local m = currentMap()
  local starts, capacity = m and m.players or 2, slotCapacity()
  for i, slot in ipairs(setup.slots) do
    if i > capacity and slot.state ~= "player" then
      setup.slots[i] = newSlot("closed")
    elseif slot.position >= starts then
      slot.position = -1
    end
  end
end

local function personalityFits(slot)
  if slot.personality == "" then
    return true
  end
  local side = nil
  for _, f in ipairs(game.factions()) do
    if f.template == slot.faction then
      side = f.side
    end
  end
  for _, p in ipairs(game.personalities()) do
    if p.name == slot.personality then
      for _, ps in ipairs(p.sides) do
        if ps == side then
          return true
        end
      end
    end
  end
  return false
end

-- the next owner of a start position (CycleStartPositionOwner): the next occupied slot (after its owner) that does not
-- watch, then none
local function cyclePosition(position)
  local owner = nil
  for i, slot in ipairs(setup.slots) do
    if slot.position == position then
      owner = i
    end
  end
  local start = owner or 0
  local capacity = slotCapacity()
  for i = start + 1, #setup.slots do
    local slot = setup.slots[i]
    if i <= capacity and playing(slot) then
      if owner then
        setup.slots[owner].position = -1
      end
      slot.position = position
      return
    end
  end
  if owner then
    setup.slots[owner].position = -1
  end
end

-- --- the model (shell/setupscreen.lua) ---------------------------------------------------------------

local model = {}

function model.slots()
  fitToMap()
  for _, slot in ipairs(setup.slots) do
    if not personalityFits(slot) then
      slot.personality = ""
    end
  end
  return setup.slots
end

function model.capacity()
  return slotCapacity()
end

function model.map()
  return currentMap()
end

function model.money()
  return setup.money
end

function model.status(i, capacity)
  if i == 1 then
    return { s and s.playerName or "Player" }, { "player" }, "player", false
  end
  local shown = {}
  for k, st in ipairs(STATES) do
    shown[k] = str(STATE_LABELS[st], st)
  end
  -- (R10.10) beyond the map's players: closed, the menu still open (the original's arrow is lit; its list: Closed)
  if i > capacity then
    return { shown[1] }, { "closed" }, "closed", true
  end
  return shown, STATES, setup.slots[i].state, true
end

function model.editable(i, what)
  if what == "observe" then
    return i == 1
  end
  return true
end

function model.change(i, what, value)
  local slot = setup.slots[i]
  if what == "status" then
    slot.state = value
    if value == "closed" then
      setup.slots[i] = newSlot("closed")
    end
  elseif what == "faction" then
    slot.faction = value
    if value == -2 then
      slot.position, slot.color, slot.team = -1, -1, 0
    end
  elseif what == "personality" then
    slot.personality = value
  elseif what == "team" then
    slot.team = value
  elseif what == "color" then
    slot.color = value
  end
end

function model.chooseMap(m)
  setup.map = m.name
end

function model.mapEditable()
  return true
end

function model.setMoney(amount)
  setup.money = amount
end

function model.rulesEditable()
  return true
end

function model.cyclePosition(position)
  cyclePosition(position)
end

-- --- starting --------------------------------------------------------------------------------------

function skirmish.start()
  local m = currentMap()
  if not m then
    return false, "no map"
  end
  local slots = {}
  for i = 1, slotCapacity() do
    local slot = setup.slots[i]
    slots[i] = {
      state = slot.state,
      faction = slot.faction,
      color = slot.color,
      team = slot.team > 0 and slot.team - 1 or -1,
      position = slot.position,
      personality = slot.personality,
    }
  end
  local ok, why = game.startSkirmish({ map = m.file, money = setup.money, slots = slots })
  if ok then
    remember() -- (E243, V1 SKIRMISH_REMEMBER)
  end
  print("skirmish: " .. (ok and ("starting on " .. m.name) or ("cannot start: " .. tostring(why))))
  return ok, why
end

-- --- the screen ------------------------------------------------------------------------------------

function skirmish.onShow(screen)
  s = { screen = screen }
  maps = game.maps()
  model.maps = maps
  s.playerName = (game.currentProfile and game.currentProfile()) or "Player"
  if not setup then
    setup = remembered() -- (E243, V1 SKIRMISH_REMEMBER) the last game's, else the default below
  end
  if not setup then
    setup = defaultSetup()
  end
  if not mapNamed(setup.map) and maps[1] then
    setup.map = maps[1].name
  end
  local shell = require("shell.shell")
  shell.title(screen)
  s.view = setupscreen.new(screen, screen:child("gameSettings"), model, LAYOUT)
  s.back = button.make(screen:child("backButton"), "$Back", function()
    shell.go("main")
  end)
  s.play = button.make(screen:child("playButton"), "$StartGame", function(b)
    local ok = skirmish.start()
    if ok then
      b:enable(false)
    end
  end)
  s.load = button.make(screen:child("loadButton"), "$LOAD")
  if s.load then
    s.load:enable(false)
  end
end

function skirmish.onHide(screen)
  if s and s.view then
    s.view:close()
  end
  s = nil
end

function skirmish.onKey(screen, key, down)
  if key == "ESC" and down then
    if dropdown.opened then
      dropdown.opened:close()
    else
      require("shell.shell").go("main")
    end
    return true
  end
  return false
end

-- --- for scripts -----------------------------------------------------------------------------------

function skirmish.setup()
  if not setup then
    setup = defaultSetup()
  end
  return setup
end

function skirmish.maps()
  return maps or game.maps()
end

function skirmish.chooseMap(index)
  if not s then
    return false
  end
  return s.view:chooseMap(index)
end

function skirmish.ui()
  if not s then
    return nil
  end
  local v = s.view
  local slots = {}
  for i, row in ipairs(v.rows) do
    slots[i] = row
  end
  return { mapList = v.mapList, slots = slots, positions = v.positions, money = v.moneyMenu, play = s.play,
           back = s.back, preview = v.preview, big = v.big }
end

-- (tests) a setup's maps instead of the game's: a map for twelve
function skirmish.useMaps(list)
  maps = list
  model.maps = list
  if s then
    s.view.maps = list
  end
end

return skirmish
