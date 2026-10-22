-- shell/skirmish.lua -- OpenCNC (R7.7): the skirmish's setup (fes_m_skirmishGameSetup), the controller of the screen
-- "fes_m_skirmishgamesetup".
--
-- The screen, and what its classes (GameSetupBase, fes_m_skirmishGameSetup) did, done here: the original kept the setup
-- in the game (QueryGameEngine?MP_MAP_LIST, PLAYER_STATUS, ...; %SetMap, %SetPlayerStatus, ...); here this script keeps
-- it (skirmish.setup(), for the session) and game.startSkirmish starts the game it describes (%StartGame).
--   "gameSettings" (gameSettings_skirmish): "mapPanel": "mapList" (cafe/listbox.lua: the multiplayer maps, their names
--     and players; 9 entries of 26, alternate backgrounds), "mapListScrollbar", "mapPreview" (a MapPreview: the map's
--     picture, <map>_art.tga), "startPosition0" .. "startPosition5" (buttons on the picture at the start positions,
--     showing the slot that starts there; a click gives it to the next slot: CycleStartPositionOwner), the campaign's
--     check box (hidden); "rulesPanel": "resourcesDropdown" (the starting money: MpGameRules), "cratesCheckbox" (random
--     crates: not yet in the game, disabled), "defaultRules" (the rules as they were); commentary and VoIP hidden.
--   "slotMC_1" .. "slotMC_6": a slot each: "playerSlotOptions" (the local player's name; for the others Closed or the
--     computer's difficulty: Easy, Medium, Hard, Brutal), "factionOptions" (Random, Allies, Soviets, Rising Sun, their
--     flags; the local player may watch: Observer), "personalityOptions" (the computer's commander: Random or the
--     faction's), "teamOptions" (-, 1 .. 4), "colorOptions" (Random and the colours no other slot has).
--   "backButton" (the main menu), "playButton" (the game starts), "loadButton" (saved games: not there, disabled); the
--     title bar (SKIRMISH).
-- Maps for more than 6 players (R7.7: 12 players shown at once): the six slots give way to twelve (the multiplayer
-- setup's "playerSlotMC", narrower) in two columns of six, scaled to fit the panel; the start positions past the
-- sixth are buttons attached to the map's picture.
--
-- For scripts (tests): skirmish.setup() -> { map, money, slots = { { state, faction, color, team, position,
-- personality }, ... } }; skirmish.ui() -> { mapList, slots = { { status, faction, personality, team, color } (the
-- drop-down menus, cafe/dropdown.lua) }, positions = { button, ... }, money, play, back }; skirmish.maps();
-- skirmish.chooseMap(index); skirmish.start() -> true, or false and why.

local ui = require("ui")
local button = require("cafe.button")
local checkbox = require("cafe.checkbox")
local dropdown = require("cafe.dropdown")
local listbox = require("cafe.listbox")
local scrollbar = require("cafe.scrollbar")

local skirmish = {}

local ROWS, BIG_ROWS = 6, 12
local STATES = { "closed", "easy", "medium", "hard", "brutal" }
local STATE_LABELS = { closed = "GUI:CLOSED", easy = "GUI:EASYAI", medium = "GUI:MEDIUMAI", hard = "GUI:HARDAI",
                       brutal = "GUI:BRUTALAI" }
local DEFAULT_MAP = "map_mp_2_feasel1"
-- the two columns of twelve slots (the multiplayer row: its drop-down menus from x 146 to 892)
local BIG = { scale = 0.76, left = 100, right = 1265, top = 474, rowX = -146, depth = 300 }
-- the headings' menus (player, faction, personality, team, colour): where they are in the screen's row and in the
-- multiplayer one
local ROW_X = { -11, 326.7, 474, 710, 836 }
local BIG_ROW_X = { 146, 436.4, 530.4, 730.8, 803.2 }

local s = nil			-- what is shown
local setup = nil		-- what is set up (kept for the session)

-- --- helpers -------------------------------------------------------------------------------------

local function str(key, fallback)
  return ui.string(key) or fallback or key
end

local function child(obj, path)
  return obj and obj.alive and obj:find(path) or nil
end

local function hide(obj)
  if obj and obj.alive then
    obj.visible = false
  end
end

local function money(amount)
  local t = tostring(math.floor(amount))
  local out = t:reverse():gsub("(%d%d%d)", "%1,"):reverse()
  return "$" .. out:gsub("^,", "")
end

local function mapNamed(name)
  for i, m in ipairs(s.maps) do
    if m.name == name or m.file == name then
      return m, i
    end
  end
  return nil
end

local function currentMap()
  return (mapNamed(setup.map)) or s.maps[1]
end

local function occupied(slot)
  return slot.state ~= "closed"
end

local function playing(slot)
  return occupied(slot) and slot.faction ~= -2
end

local function newSlot(state)
  return { state = state, faction = -1, color = -1, team = 0, position = -1, personality = "" }
end

local function defaultSetup()
  local rules = game.skirmishRules()
  local t = { map = DEFAULT_MAP, money = rules.defaultMoney or 10000, slots = {} }
  for i = 1, BIG_ROWS do
    t.slots[i] = newSlot(i == 1 and "player" or (i == 2 and "medium" or "closed"))
  end
  return t
end

-- --- the setup's rules (what the original's engine checked) -----------------------------------------

-- the slots past the map's players are closed; start positions it does not have, none
local function fitToMap()
  local m = currentMap()
  local capacity = m and m.players or 2
  local count = 0
  for i, slot in ipairs(setup.slots) do
    if i > capacity and slot.state ~= "player" then
      setup.slots[i] = newSlot("closed")
    elseif slot.position >= capacity then
      slot.position = -1
    end
    if playing(setup.slots[i]) then
      count = count + 1
    end
  end
end

local function colorTaken(color, except)
  if color < 0 then
    return false
  end
  for i, slot in ipairs(setup.slots) do
    if i ~= except and occupied(slot) and slot.color == color then
      return true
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
  local m = currentMap()
  local capacity = m and m.players or 2
  for i = start + 1, math.min(#setup.slots, BIG_ROWS) do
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

-- --- what is shown -------------------------------------------------------------------------------

local function factionChoices(slotIndex)
  local shown, values = {}, {}
  for _, f in ipairs(s.factions) do
    if f.template ~= -2 or slotIndex == 1 then
      shown[#shown + 1] = f.image or "GameSetup_flag_Random"
      values[#values + 1] = f.template
    end
  end
  -- (random first, as the original's list)
  local order = {}
  for i, v in ipairs(values) do
    order[#order + 1] = { shown = shown[i], value = v }
  end
  table.sort(order, function(a, b)
    local ka = a.value == -1 and -10 or (a.value == -2 and 100 or a.value)
    local kb = b.value == -1 and -10 or (b.value == -2 and 100 or b.value)
    return ka < kb
  end)
  shown, values = {}, {}
  for i, o in ipairs(order) do
    shown[i], values[i] = o.shown, o.value
  end
  return shown, values
end

local function sideOf(template)
  for _, f in ipairs(s.factions) do
    if f.template == template then
      return f.side
    end
  end
  return nil
end

local function personalityChoices(slot)
  local shown, values = { str("GUI:RandomSide", "Random") }, { "" }
  local side = sideOf(slot.faction)
  if side then
    for _, p in ipairs(s.personalities) do
      for _, ps in ipairs(p.sides) do
        if ps == side then
          shown[#shown + 1] = str(p.label, p.name)
          values[#values + 1] = p.name
        end
      end
    end
  end
  return shown, values
end

local function teamChoices(capacity)
  local shown, values = {}, {}
  local teams = capacity > ROWS and 6 or 4
  for t = 0, teams do
    shown[#shown + 1] = str("TEAM:" .. t, t == 0 and "-" or tostring(t))
    values[#values + 1] = t
  end
  return shown, values
end

local function colorChoices(slotIndex)
  local shown, values = { "random" }, { -1 }
  for i, c in ipairs(s.colors) do
    if not colorTaken(i - 1, slotIndex) then
      shown[#shown + 1] = c.color
      values[#values + 1] = i - 1
    end
  end
  return shown, values
end

local function indexOf(values, v)
  for i, x in ipairs(values) do
    if x == v then
      return i
    end
  end
  return nil
end

local function refreshSlot(i)
  local row = s.rows[i]
  if not row then
    return
  end
  local slot = setup.slots[i]
  local m = currentMap()
  local capacity = m and m.players or 2
  -- who plays it
  if row.status then
    if i == 1 then
      row.status:setData({ s.playerName }, { "player" })
      row.status:select(1)
      row.status:enable(false)
    else
      local shown = {}
      for k, st in ipairs(STATES) do
        shown[k] = str(STATE_LABELS[st], st)
      end
      if i > capacity then
        row.status:setData({ shown[1] }, { "closed" })
        row.status:select(1)
        row.status:enable(false)
      else
        row.status:setData(shown, STATES)
        row.status:select(indexOf(STATES, slot.state))
        row.status:enable(true)
      end
    end
  end
  local open = occupied(slot)
  local function fill(menu, shown, values, value, enabled)
    if not menu then
      return
    end
    if not open then
      menu:setData({}, {})
      menu:select(nil)
      menu:enable(false)
      return
    end
    menu:setData(shown, values)
    menu:select(indexOf(values, value))
    menu:enable(enabled)
  end
  local fs, fv = factionChoices(i)
  fill(row.faction, fs, fv, slot.faction, true)
  if slot.state == "player" then
    if row.personality then
      row.personality:setData({}, {})
      row.personality:enable(false)
    end
  else
    local ps, pv = personalityChoices(slot)
    if not indexOf(pv, slot.personality) then
      slot.personality = ""
    end
    fill(row.personality, ps, pv, slot.personality, #ps > 1)
  end
  local ts, tv = teamChoices(capacity)
  fill(row.team, ts, tv, slot.team, slot.faction ~= -2)
  local cs, cv = colorChoices(i)
  if not indexOf(cv, slot.color) then
    slot.color = -1
  end
  fill(row.color, cs, cv, slot.color, slot.faction ~= -2)
end

local function refreshPositions()
  local m = currentMap()
  local preview = s.preview
  if not m or not preview then
    return
  end
  local px, py, sx, sy = preview.x, preview.y, preview.scaleX, preview.scaleY
  -- (the picture's own box is 100 x 100)
  for k, b in ipairs(s.positions) do
    local start = m.starts[k]
    local holder = b.holder
    if start and start.x then
      holder.visible = true
      holder.x = px + start.x * 100 * sx
      holder.y = py + start.y * 100 * sy
      local owner = nil
      for i, slot in ipairs(setup.slots) do
        if slot.position == k - 1 then
          owner = i
        end
      end
      b:setLabel(owner and tostring(owner) or "")
    else
      holder.visible = false
    end
  end
end

local function refreshAll()
  fitToMap()
  for i = 1, #s.rows do
    refreshSlot(i)
  end
  refreshPositions()
  if s.moneyMenu then
    s.moneyMenu:select(indexOf(s.moneyValues, setup.money))
  end
end

-- --- the slots' rows -------------------------------------------------------------------------------

local function slotChanged(i, what, value)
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
  refreshAll()
end

local function makeRow(i, holder)
  local row = { holder = holder }
  local function menu(name, what)
    local m = dropdown.new(holder:child(name), {
      onChange = function(_, _, value)
        slotChanged(i, what, value)
      end,
    })
    return m
  end
  row.status = menu("playerSlotOptions", "status")
  row.faction = menu("factionOptions", "faction")
  row.personality = menu("personalityOptions", "personality")
  row.team = menu("teamOptions", "team")
  row.color = menu("colorOptions", "color")
  return row
end

-- the six rows of the screen, or twelve in two columns (a map for more than six)
local function layoutRows(big)
  if s.big == big and #s.rows > 0 then
    return
  end
  for _, row in ipairs(s.rows) do
    for _, name in ipairs({ "status", "faction", "personality", "team", "color" }) do
      if row[name] then
        row[name]:close(true)
      end
    end
  end
  s.big = big
  s.rows = {}
  for _, extra in ipairs(s.bigRows) do
    if extra.alive then
      extra:remove()
    end
  end
  s.bigRows = {}
  local screen = s.screen
  for i = 1, ROWS do
    local holder = screen:child("slotMC_" .. i)
    if holder then
      holder.visible = not big
      if not big then
        if not s.smallRows[i] then
          s.smallRows[i] = makeRow(i, holder)
        end
        s.rows[i] = s.smallRows[i]
      end
    end
  end
  -- the panel's own lines and headings, for six rows or two columns
  for _, o in ipairs(s.panelParts) do
    o.obj.x, o.obj.y, o.obj.scaleX, o.obj.scaleY, o.obj.visible = o.x, o.y, o.sx, o.sy, true
  end
  if not big then
    return
  end
  local width = BIG.right - BIG.left
  local column = (width - 20) / 2
  local pitch = 28 * BIG.scale
  for _, o in ipairs(s.panelParts) do
    if o.kind == "back" then
      o.obj.x = BIG.left
      o.obj.scaleX = o.sx * width / o.w
    elseif o.kind == "line" then
      if o.vertical then
        o.obj.visible = false
      else
        o.obj.x = BIG.left
        o.obj.scaleX = o.sx * width / o.w
        o.obj.y = BIG.top + (o.row - 1) * pitch - 1
      end
    elseif o.kind == "heading" then
      local k = o.heading
      o.obj.x = BIG.left + (BIG_ROW_X[k] + BIG.rowX + (o.x - 207.5 - ROW_X[k])) * BIG.scale
      o.obj.y = BIG.top - 20
      o.obj.scaleX, o.obj.scaleY = BIG.scale, BIG.scale
    elseif o.kind == "title" then
      o.obj.x = BIG.left + 34
    end
  end
  for i = 1, BIG_ROWS do
    local col, r = (i - 1) // ROWS, (i - 1) % ROWS
    local holder = screen:attach("fe_m_assetsgamesetup:playerSlotMC", "bigSlot" .. i, BIG.depth - i + col * 20)
    if holder then
      holder.x = BIG.left + col * (column + 20) + BIG.rowX * BIG.scale
      holder.y = BIG.top + r * pitch
      holder.scaleX, holder.scaleY = BIG.scale, BIG.scale
      for _, name in ipairs({ "readyCheckBox", "muteCheckBox", "voipCheckBox" }) do
        hide(holder:child(name))
      end
      s.bigRows[#s.bigRows + 1] = holder
      s.rows[i] = makeRow(i, holder)
    end
  end
end

-- --- the map panel ---------------------------------------------------------------------------------

local function makePosition(k, holder)
  local b = button.make(holder, "", function()
    cyclePosition(k - 1)
    refreshPositions()
  end, { content = "fe_m_assetsgamesetup:startPositionButtonContent", states = false })
  if b then
    b.holder = holder
  end
  return b
end

function skirmish.chooseMap(index)
  local m = s.maps[index]
  if not m then
    return false
  end
  setup.map = m.name
  if s.mapList then
    s.mapList:select(index)
  end
  if s.preview then
    s.preview.image = "file:" .. m.preview
  end
  layoutRows(m.players > ROWS)
  -- the start positions: the screen's six, more attached to the picture
  for k = #s.positions + 1, #m.starts do
    local holder = s.mapPanel:attach("std_MousebuttonSymbol", "startPosition" .. (k - 1), 100 + k)
    local b = holder and makePosition(k, holder)
    if b then
      s.positions[k] = b
    end
  end
  refreshAll()
  return true
end

local function initMapPanel(settings)
  local panel = settings and settings:child("mapPanel")
  s.mapPanel = panel
  if not panel then
    return
  end
  hide(panel:child("campaignCheckbox"))
  local listClip = panel:child("mapList")
  local p = listClip and listClip:params() or {}
  local bar = scrollbar.new(panel:child("mapListScrollbar"))
  s.mapList = listbox.new(listClip, {
    columns = { { width = 270 }, { width = 75, left = 26 } },
    entryHeight = 26,
    entries = tonumber(p.m_numEntries) or 9,
    width = tonumber(p.m_renderWidth),
    height = tonumber(p.m_renderHeight),
    margin = tonumber(p.m_backgroundMargin) or 2,
    background = p.m_BgVisible == "true",
    alternate = p.m_alternateBackgroundColors == "true"
                and { tonumber(p.m_backgroundColor1) or 0x280607, tonumber(p.m_backgroundColor2) or 0 } or nil,
    scrollbar = bar,
    onSelect = function(_, index)
      skirmish.chooseMap(index)
    end,
  })
  if s.mapList and bar then
    bar.clip.x = listClip.x + s.mapList.width - bar:width()
    bar.clip.y = listClip.y
    bar:setSize(s.mapList.height)
  end
  if s.mapList then
    local names, players = {}, {}
    for i, m in ipairs(s.maps) do
      names[i] = m.title
      players[i] = tostring(m.players)
    end
    s.mapList:setColumn(1, names)
    s.mapList:setColumn(2, players)
    s.mapList:refresh()
  end
  s.preview = panel:child("mapPreview")
  if s.preview then
    s.preview.imageFits = true
  end
  for k = 1, ROWS do
    local holder = panel:child("startPosition" .. (k - 1))
    local b = holder and makePosition(k, holder)
    if b then
      s.positions[k] = b
    end
  end
end

local function initRulesPanel(settings)
  local panel = settings and settings:child("rulesPanel")
  if not panel then
    return
  end
  hide(panel:child("commentaryCheckbox"))
  hide(panel:child("enableVoipCheckbox"))
  local rules = game.skirmishRules()
  s.moneyValues = rules.money
  local shown = {}
  for i, v in ipairs(rules.money) do
    shown[i] = money(v)
  end
  s.moneyMenu = dropdown.new(panel:child("resourcesDropdown"), {
    onChange = function(_, _, value)
      setup.money = value
    end,
  })
  if s.moneyMenu then
    s.moneyMenu:setData(shown, rules.money)
  end
  -- (random crates are not in the game yet)
  s.crates = checkbox.new(panel:child("cratesCheckbox"))
  if s.crates then
    s.crates:set(false)
    s.crates:enable(false)
  end
  s.defaults = button.make(panel:child("defaultRules"), "$Defaults", function()
    setup.money = rules.defaultMoney
    refreshAll()
  end)
end

-- the panel's own pieces, as placed (the large layout moves them)
local function notePanel(screen)
  s.panelParts = {}
  for _, o in ipairs(screen:children()) do
    local d = o.depth
    local kind = nil
    if d == 46 or d == 57 then
      kind = "back"
    elseif d >= 47 and d <= 56 then
      kind = "line"
    elseif d >= 58 and d <= 62 then
      kind = "heading"
    elseif d == 63 then
      kind = "title"
    end
    if kind then
      local x0, y0, x1, y1 = o:localBounds()
      local part = { obj = o, kind = kind, x = o.x, y = o.y, sx = o.scaleX, sy = o.scaleY,
                     w = x0 and (x1 - x0) or 1, vertical = d >= 53 and d <= 56 }
      if kind == "line" and not part.vertical then
        part.row = d - 46		-- (the lines above the six rows: 47 .. 52)
      end
      if kind == "heading" then
        part.heading = d - 57		-- (over the row's menus, in their order; the rows are at x 207.5)
      end
      s.panelParts[#s.panelParts + 1] = part
    end
  end
end

-- --- starting --------------------------------------------------------------------------------------

function skirmish.start()
  local m = currentMap()
  if not m then
    return false, "no map"
  end
  local slots = {}
  for i = 1, math.min(m.players, BIG_ROWS) do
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
  print("skirmish: " .. (ok and ("starting on " .. m.name) or ("cannot start: " .. tostring(why))))
  return ok, why
end

-- --- the screen ------------------------------------------------------------------------------------

function skirmish.onShow(screen)
  s = { screen = screen, rows = {}, smallRows = {}, bigRows = {}, positions = {}, panelParts = {} }
  s.maps = game.maps()
  s.factions = game.factions()
  s.colors = game.colors()
  s.personalities = game.personalities()
  s.playerName = "Player"
  if not setup then
    setup = defaultSetup()
  end
  -- the title bar (its construct event names the title)
  for _, o in ipairs(screen:children()) do
    local p = o.kind == "movieclip" and o:params()
    if p and p.m_title then
      local title = str(p.m_title:gsub("^%$", ""), p.m_title)
      for _, name in ipairs({ "titleTF", "shadowTF" }) do
        local field = o:child(name)
        if field and field.kind == "text" then
          field.text = name == "titleTF" and (title .. "&Outline") or title
        end
      end
    end
  end
  notePanel(screen)
  local settings = screen:child("gameSettings")
  initMapPanel(settings)
  initRulesPanel(settings)
  local shell = require("shell.shell")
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
  local _, index = mapNamed(setup.map)
  skirmish.chooseMap(index or 1)
  if s.mapList and index then
    s.mapList:show(index)
  end
end

function skirmish.onHide(screen)
  if dropdown.opened then
    dropdown.opened:close(true)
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
  return s and s.maps or game.maps()
end

function skirmish.ui()
  if not s then
    return nil
  end
  local slots = {}
  for i, row in ipairs(s.rows) do
    slots[i] = row
  end
  return { mapList = s.mapList, slots = slots, positions = s.positions, money = s.moneyMenu, play = s.play,
           back = s.back, preview = s.preview, big = s.big }
end

-- (tests) a setup's maps instead of the game's: a map for twelve
function skirmish.useMaps(maps)
  if s then
    s.maps = maps
  end
end

return skirmish
