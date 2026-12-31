-- shell/setupscreen.lua -- CustomSageEngine (R9.2): what the game setup screens share (their class GameSetupBase): the skirmish's
-- (fes_m_skirmishGameSetup, shell/skirmish.lua) and a network game's (fem_m_lanGameSetup, shell/lansetup.lua).
--
-- What is set up is the model's: the skirmish keeps its own setup, a network game's is the host's (game.lan.setup());
-- the screen shows it and gives the model what the player chooses, as GameSetupBase sent the game its %Set... commands
-- and asked it (QueryGameEngine?PLAYER_STATUS, ...) what to show.
--   The map panel ("mapPanel"): "mapList" (cafe/listbox.lua: the multiplayer maps, their names and players; alternate
--     backgrounds), "mapListScrollbar", "mapPreview" (the map's picture, <map>_art.tga), "startPosition0" ..
--     "startPosition5" (buttons on the picture at the start positions, showing the slot that starts there; a click: the
--     model's cyclePosition), the campaign's check box (hidden).
--   The rules panel ("rulesPanel"): "resourcesDropdown" (the starting money: MpGameRules), "cratesCheckbox" (random
--     crates: not yet in the game, disabled), "defaultRules"; commentary, VoIP and broadcast hidden.
--   The slots' rows ("slotMC_1" .. "slotMC_6"): "playerSlotOptions" (who plays it), "factionOptions", "personalityOptions"
--     (a computer's commander), "teamOptions" (-, 1 ..), "colorOptions" (random and the colours no other slot has);
--     the multiplayer rows (playerSlotMC) also "readyCheckBox" (a network game's: the player has accepted), "muteCheckBox"
--     and "voipCheckBox" (hidden).
-- Maps for more than 6 players (R7.7): the six rows give way to twelve multiplayer rows in two columns of six, scaled to
-- fit the panel; the start positions past the sixth are buttons attached to the map's picture.
-- CustomSageEngine (ours, not the original's: for watching the computers play) a screen may have a seventh row (layout.rows), and more
-- slots than the map has players (model.capacity: a player who watches takes no start position).
--
-- setupscreen.new(screen, settings, model, layout) -> view. settings: the screen's map and rules panels' holder
--   ("gameSettings"). model:
--     maps                                      the maps (game.maps())
--     slots() -> { { state ("player", "open", "closed", "easy" .. "brutal"), faction, color, team (0: none; 1 ..),
--                position, personality, name }, ... }
--     map() -> the chosen map's entry in maps   money() -> the starting money
--     status(i, capacity) -> shown, values, value, enabled   a row's "playerSlotOptions"
--     editable(i, what) -> bool                  what: "faction", "personality", "team", "color"
--     change(i, what, value)                     what: "status", "faction", "personality", "team", "color"
--     chooseMap(entry)  mapEditable() -> bool    setMoney(amount)  rulesEditable() -> bool  defaultMoney()
--     cyclePosition(position)                    (0 ..) a start position's button clicked
--     ready(i) -> nil (no ready box), or checked, enabled    setReady(i, on)     (optional)
--     capacity() -> the slots the map has room for (optional; else its players)
--   layout: rowOrigin (the screen's rows' x), playerRows (they are the multiplayer rows), parts(depth) -> kind ("back",
--     "line", "heading", "title"), extra (a line's row from 1; a heading's index), vertical (a line's), big = { scale, left,
--     right, top, rowX, depth }, bigHeadingX(part) -> x (where a heading goes over the first column's menus), rows (the
--     rows for a map for up to six: 6, or 7)
-- view:refresh()  view:chooseMap(index) (as a click on the list)  view:close()
-- view.mapList, view.rows ({ status, faction, personality, team, color, ready }), view.positions, view.moneyMenu,
-- view.preview, view.big, view.maps

local ui = require("ui")
local button = require("cafe.button")
local checkbox = require("cafe.checkbox")
local dropdown = require("cafe.dropdown")
local listbox = require("cafe.listbox")
local scrollbar = require("cafe.scrollbar")

local setupscreen = {}
local View = {}
View.__index = View

setupscreen.ROWS, setupscreen.BIG_ROWS = 6, 12

local ROWS, BIG_ROWS = setupscreen.ROWS, setupscreen.BIG_ROWS

-- --- helpers -------------------------------------------------------------------------------------

local function str(key, fallback)
  return ui.string(key) or fallback or key
end
setupscreen.str = str

local function hide(obj)
  if obj and obj.alive then
    obj.visible = false
  end
end

-- (R10.7) the starting money as the original's list shows it: the number alone ("40000")
function setupscreen.money(amount)
  return tostring(math.floor(amount))
end

local function indexOf(values, v)
  for i, x in ipairs(values) do
    if x == v then
      return i
    end
  end
  return nil
end
setupscreen.indexOf = indexOf

local function occupied(slot)
  return slot.state ~= "closed" and slot.state ~= "open"
end
setupscreen.occupied = occupied

local function playing(slot)
  return occupied(slot) and slot.faction ~= -2
end
setupscreen.playing = playing

function View:currentMap()
  return self.model.map() or self.maps[1]
end

function View:mapPlayers()
  local m = self:currentMap()
  return m and m.players or 2
end

function View:capacity()
  return self.model.capacity and self.model.capacity() or self:mapPlayers()
end

-- --- the choices a row's menus show -------------------------------------------------------------

local function sideOf(self, template)
  for _, f in ipairs(self.factions) do
    if f.template == template then
      return f.side
    end
  end
  return nil
end

local function factionChoices(self, slot, local_)
  local order = {}
  for _, f in ipairs(self.factions) do
    if f.template ~= -2 or local_ then
      order[#order + 1] = { shown = f.image or "GameSetup_flag_Random", value = f.template }
    end
  end
  -- (random first, as the original's list)
  table.sort(order, function(a, b)
    local ka = a.value == -1 and -10 or (a.value == -2 and 100 or a.value)
    local kb = b.value == -1 and -10 or (b.value == -2 and 100 or b.value)
    return ka < kb
  end)
  local shown, values = {}, {}
  for i, o in ipairs(order) do
    shown[i], values[i] = o.shown, o.value
  end
  return shown, values
end

local function personalityChoices(self, slot)
  local shown, values = { str("GUI:RandomSide", "Random") }, { "" }
  local side = sideOf(self, slot.faction)
  if side then
    for _, p in ipairs(self.personalities) do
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

local function colorTaken(slots, color, except)
  if color < 0 then
    return false
  end
  for i, slot in ipairs(slots) do
    if i ~= except and occupied(slot) and slot.color == color then
      return true
    end
  end
  return false
end
setupscreen.colorTaken = colorTaken

local function colorChoices(self, slots, i)
  local shown, values = { "random" }, { -1 }
  for k, c in ipairs(self.colors) do
    if not colorTaken(slots, k - 1, i) then
      shown[#shown + 1] = c.color
      values[#values + 1] = k - 1
    end
  end
  return shown, values
end

-- --- what is shown -------------------------------------------------------------------------------

local function refreshSlot(self, slots, i)
  local row = self.rows[i]
  if not row then
    return
  end
  local slot = slots[i] or { state = "closed", faction = -1, color = -1, team = 0, position = -1, personality = "" }
  local capacity = self:capacity()
  local model = self.model
  if row.status then
    local shown, values, value, enabled = model.status(i, capacity)
    row.status:setData(shown, values)
    row.status:select(indexOf(values, value))
    row.status:enable(enabled)
  end
  local open = occupied(slot)
  -- (R10.7) a closed slot's team and colour show their first entry ("-" and the random colour's question mark),
  -- disabled, as the original's; its other menus nothing
  local function fill(menu, shown, values, value, enabled, closedShows)
    if not menu then
      return
    end
    if not open then
      if closedShows then
        menu:setData({ shown[1] }, { values[1] })
        menu:select(1)
      else
        menu:setData({}, {})
        menu:select(nil)
      end
      menu:enable(false)
      return
    end
    menu:setData(shown, values)
    menu:select(indexOf(values, value))
    menu:enable(enabled)
  end
  local fs, fv = factionChoices(self, slot, slot.state == "player" and model.editable(i, "observe"))
  fill(row.faction, fs, fv, slot.faction, model.editable(i, "faction"))
  if slot.state == "player" then
    if row.personality then
      row.personality:setData({}, {})
      row.personality:enable(false)
    end
  else
    local ps, pv = personalityChoices(self, slot)
    local value = indexOf(pv, slot.personality) and slot.personality or ""
    fill(row.personality, ps, pv, value, #ps > 1 and model.editable(i, "personality"))
  end
  local ts, tv = teamChoices(self:mapPlayers())
  fill(row.team, ts, tv, slot.team, slot.faction ~= -2 and model.editable(i, "team"), true)
  local cs, cv = colorChoices(self, slots, i)
  local color = indexOf(cv, slot.color) and slot.color or -1
  fill(row.color, cs, cv, color, slot.faction ~= -2 and model.editable(i, "color"), true)
  if row.ready then
    local checked, enabled = nil, false
    if model.ready then
      checked, enabled = model.ready(i)
    end
    if checked == nil or not open then
      row.ready.content.visible = false
    else
      row.ready.content.visible = true
      row.ready:set(checked)
      row.ready:enable(enabled)
    end
  end
end

local function refreshPositions(self, slots)
  local m = self:currentMap()
  local preview = self.preview
  if not m or not preview then
    return
  end
  local px, py, sx, sy = preview.x, preview.y, preview.scaleX, preview.scaleY
  -- (the picture's own box is 100 x 100)
  for k, b in ipairs(self.positions) do
    local start = m.starts[k]
    local holder = b.holder
    if start and start.x then
      holder.visible = true
      holder.x = px + start.x * 100 * sx
      holder.y = py + start.y * 100 * sy
      local owner = nil
      for i, slot in ipairs(slots) do
        if slot.position == k - 1 and occupied(slot) then
          owner = i
        end
      end
      b:setLabel(owner and tostring(owner) or "")
    else
      holder.visible = false
    end
  end
end

-- --- the slots' rows -------------------------------------------------------------------------------

local function makeRow(self, i, holder, entries)
  local row = { holder = holder }
  local function menu(name, what)
    return dropdown.new(holder:child(name), {
      entries = entries,
      onChange = function(_, _, value)
        self.model.change(i, what, value)
        self:refresh()
      end,
    })
  end
  row.status = menu("playerSlotOptions", "status")
  row.faction = menu("factionOptions", "faction")
  row.personality = menu("personalityOptions", "personality")
  row.team = menu("teamOptions", "team")
  row.color = menu("colorOptions", "color")
  hide(holder:child("muteCheckBox"))
  hide(holder:child("voipCheckBox"))
  local ready = holder:child("readyCheckBox")
  if ready then
    if self.model.ready then
      row.ready = checkbox.new(ready, function(_, on)
        if self.model.setReady then
          self.model.setReady(i, on)
        end
        self:refresh()
      end)
    else
      hide(ready)
    end
  end
  return row
end

local function closeRow(row)
  for _, name in ipairs({ "status", "faction", "personality", "team", "color" }) do
    if row[name] then
      row[name]:close(true)
    end
  end
end

-- a seventh row (layout.rows), once: the screen's sixth goes a row down and a copy of it takes its place (the copy above
-- it, so that its open lists cover the row under them); the panel's plate and the lines between its columns are as much
-- longer, with a line between the two rows. There is room for one over the screen's buttons
local LINE_COLOR = 0xB01000
local function addSeventhRow(self)
  if self.seventh ~= nil or (self.layout.rows or ROWS) <= ROWS then
    return
  end
  self.seventh = false
  local screen = self.screen
  local fifth, sixth = screen:child("slotMC_" .. (ROWS - 1)), screen:child("slotMC_" .. ROWS)
  local copy = fifth and sixth and sixth:duplicate("slotMC_6b", sixth.depth + 1)
  if not copy then
    return
  end
  local pitch = sixth.y - fifth.y
  copy.x, copy.y = sixth.x, sixth.y
  sixth.y = sixth.y + pitch
  self.seventh = { holders = { [ROWS] = copy, [ROWS + 1] = sixth }, pitch = pitch, line = sixth.y - 1 }
end

-- the panel's pieces for seven rows (after they have been put back as placed)
local function stretchPanel(self)
  local S = self.seventh
  if not S then
    return
  end
  for _, o in ipairs(self.panelParts) do
    local tall = o.h * o.sy
    if (o.kind == "back" and tall > 100) or o.vertical then
      o.obj.scaleY = o.sy * (tall + S.pitch) / tall
      if o.kind == "back" then
        local y = (S.line - o.y) / o.obj.scaleY
        o.obj:clearLines()
        o.obj:drawLine({ o.x0, y, o.x0 + o.w, y }, LINE_COLOR, 3 / o.obj.scaleY)
      end
    end
  end
end

-- the rows of the screen, or twelve (fourteen, when more than twelve slots can be taken) in two columns (a map for more
-- than six)
local function layoutRows(self, big)
  local bigCount = big and (self:capacity() > BIG_ROWS and BIG_ROWS + 2 or BIG_ROWS) or 0
  if self.big == big and self.bigCount == bigCount and #self.rows > 0 then
    return
  end
  addSeventhRow(self)
  for _, row in ipairs(self.rows) do
    closeRow(row)
  end
  self.big, self.bigCount = big, bigCount
  self.rows = {}
  for _, row in pairs(self.bigRows) do
    row.holder.visible = false
  end
  local screen = self.screen
  for i = 1, self.seventh and ROWS + 1 or ROWS do
    local holder = self.seventh and self.seventh.holders[i] or screen:child("slotMC_" .. i)
    if holder then
      holder.visible = not big
      if not big then
        if not self.smallRows[i] then
          -- (the seventh's lists: as many entries as fit above the screen's lower edge)
          self.smallRows[i] = makeRow(self, i, holder, i > ROWS and 3 or nil)
        end
        self.rows[i] = self.smallRows[i]
      end
    end
  end
  -- the panel's own lines and headings, for six rows or two columns
  for _, o in ipairs(self.panelParts) do
    o.obj.x, o.obj.y, o.obj.scaleX, o.obj.scaleY, o.obj.visible = o.x, o.y, o.sx, o.sy, true
    if self.seventh and o.kind == "back" then
      o.obj:clearLines()
    end
  end
  if not big then
    stretchPanel(self)
    return
  end
  local perColumn = bigCount // 2
  local B = self.layout.big
  local width = B.right - B.left
  local column = (width - 20) / 2
  local pitch = 28 * B.scale
  for _, o in ipairs(self.panelParts) do
    if o.kind == "back" then
      o.obj.x = B.left
      o.obj.scaleX = o.sx * width / o.w
    elseif o.kind == "line" then
      if o.vertical then
        o.obj.visible = false
      else
        o.obj.x = B.left
        o.obj.scaleX = o.sx * width / o.w
        o.obj.y = B.top + (o.row - 1) * pitch - 1
      end
    elseif o.kind == "heading" then
      local x = self.layout.bigHeadingX(o)
      if x then
        o.obj.x = x
        o.obj.y = B.top - 20
        o.obj.scaleX, o.obj.scaleY = B.scale, B.scale
      else
        o.obj.visible = false
      end
    elseif o.kind == "title" then
      o.obj.x = B.left + 34
    end
  end
  -- (made once, then put where they go: the number of rows can change from one of their own menus. A row above the next
  -- one, for its open lists)
  for i = 1, bigCount do
    local col, r = (i - 1) // perColumn, (i - 1) % perColumn
    local row = self.bigRows[i]
    if not row then
      local holder = screen:attach("fe_m_assetsgamesetup:playerSlotMC", "bigSlot" .. i, B.depth - i)
      row = holder and makeRow(self, i, holder)
      self.bigRows[i] = row
    end
    if row then
      local holder = row.holder
      holder.x = B.left + col * (column + 20) + B.rowX * B.scale
      holder.y = B.top + r * pitch
      holder.scaleX, holder.scaleY = B.scale, B.scale
      holder.visible = true
      self.rows[i] = row
    end
  end
end

-- --- the map panel ---------------------------------------------------------------------------------

local function makePosition(self, k, holder)
  local b = button.make(holder, "", function()
    self.model.cyclePosition(k - 1)
    self:refresh()
  end, { content = "fe_m_assetsgamesetup:startPositionButtonContent", states = false })
  if b then
    b.holder = holder
  end
  return b
end

-- the chosen map shown: the list's entry, its picture, its start positions, the rows for it
local function showMap(self)
  local m, index = self:currentMap(), nil
  for i, x in ipairs(self.maps) do
    if x == m then
      index = i
    end
  end
  if self.mapList and index and self.mapList:selected() ~= index then
    self.mapList:select(index)
  end
  layoutRows(self, m ~= nil and m.players > ROWS)	-- (also when who watches changes)
  if self.shownMap == m then
    return
  end
  self.shownMap = m
  if self.mapList and index then
    self.mapList:show(index)		-- (a network game's map, chosen by its host)
  end
  if self.preview and m then
    self.preview.image = "file:" .. m.preview
  end
  -- the start positions: the screen's six, more attached to the picture
  for k = #self.positions + 1, m and #m.starts or 0 do
    local holder = self.mapPanel:attach("std_MousebuttonSymbol", "startPosition" .. (k - 1), 100 + k)
    local b = holder and makePosition(self, k, holder)
    if b then
      self.positions[k] = b
    end
  end
end

function View:chooseMap(index)
  local m = self.maps[index]
  if not m or not self.model.mapEditable() then
    return false
  end
  self.model.chooseMap(m)
  self:refresh()
  return true
end

local function initMapPanel(self, settings)
  local panel = settings and settings:child("mapPanel")
  self.mapPanel = panel
  if not panel then
    return
  end
  hide(panel:child("campaignCheckbox"))
  local listClip = panel:child("mapList")
  local p = listClip and listClip:params() or {}
  local bar = scrollbar.new(panel:child("mapListScrollbar"))
  self.mapList = listbox.new(listClip, {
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
      if not self:chooseMap(index) then
        self.shownMap = nil
        showMap(self)
      end
    end,
  })
  if self.mapList and bar then
    bar.clip.x = listClip.x + self.mapList.width - bar:width()
    bar.clip.y = listClip.y
    bar:setSize(self.mapList.height)
  end
  if self.mapList then
    local names, players = {}, {}
    for i, m in ipairs(self.maps) do
      names[i] = m.title
      players[i] = tostring(m.players)
    end
    self.mapList:setColumn(1, names)
    self.mapList:setColumn(2, players)
    self.mapList:refresh()
  end
  self.preview = panel:child("mapPreview")
  if self.preview then
    self.preview.imageFits = true
  end
  for k = 1, ROWS do
    local holder = panel:child("startPosition" .. (k - 1))
    local b = holder and makePosition(self, k, holder)
    if b then
      self.positions[k] = b
    end
  end
end

local function initRulesPanel(self, settings)
  local panel = settings and settings:child("rulesPanel")
  self.rulesPanel = panel
  if not panel then
    return
  end
  -- (commentary, VoIP, broadcasting: not in the game; their boxes and labels, several of a name)
  local HIDDEN = { commentaryCheckbox = true, enableVoipCheckbox = true, broadcastCheckbox = true,
                   broadcastCheckboxLabel = true, broadcastCheckboxShadowLabel = true, broadcastLabel = true,
                   broadcastShadowLabel = true }
  for _, o in ipairs(panel:children()) do
    if HIDDEN[o.name] then
      hide(o)
    end
  end
  local rules = game.skirmishRules()
  self.moneyValues = rules.money
  local shown = {}
  for i, v in ipairs(rules.money) do
    shown[i] = setupscreen.money(v)
  end
  self.moneyMenu = dropdown.new(panel:child("resourcesDropdown"), {
    onChange = function(_, _, value)
      self.model.setMoney(value)
      self:refresh()
    end,
  })
  if self.moneyMenu then
    self.moneyMenu:setData(shown, rules.money)
  end
  -- (random crates are not in the game yet)
  self.crates = checkbox.new(panel:child("cratesCheckbox"))
  if self.crates then
    self.crates:set(false)
    self.crates:enable(false)
  end
  self.defaults = button.make(panel:child("defaultRules"), "$Defaults", function()
    self.model.setMoney(rules.defaultMoney)
    self:refresh()
  end)
end

-- the panel's own pieces, as placed (the large layout moves them)
local function notePanel(self, screen)
  self.panelParts = {}
  for _, o in ipairs(screen:children()) do
    local kind, extra, vertical = self.layout.parts(o.depth)
    if kind then
      local x0, y0, x1, y1 = o:localBounds()
      local part = { obj = o, kind = kind, x = o.x, y = o.y, sx = o.scaleX, sy = o.scaleY,
                     w = x0 and (x1 - x0) or 1, vertical = vertical, x0 = x0 or 0, h = y0 and (y1 - y0) or 1 }
      if kind == "line" then
        part.row = extra
      elseif kind == "heading" then
        part.heading = extra
      end
      self.panelParts[#self.panelParts + 1] = part
    end
  end
end

-- --- the view --------------------------------------------------------------------------------------

function View:refresh()
  local slots = self.model.slots()
  showMap(self)
  for i = 1, #self.rows do
    refreshSlot(self, slots, i)
  end
  refreshPositions(self, slots)
  if self.moneyMenu then
    self.moneyMenu:select(indexOf(self.moneyValues, self.model.money()))
    self.moneyMenu:enable(self.model.rulesEditable())
  end
  if self.defaults then
    self.defaults:enable(self.model.rulesEditable())
  end
  if self.mapList then
    self.mapList:enable(self.model.mapEditable())
  end
  for _, b in ipairs(self.positions) do
    b:enable(self.model.positionsEditable == nil or self.model.positionsEditable())
  end
end

function View:close()
  if dropdown.opened then
    dropdown.opened:close(true)
  end
  for _, row in ipairs(self.rows) do
    closeRow(row)
  end
end

function setupscreen.new(screen, settings, model, layout)
  local self = setmetatable({ screen = screen, model = model, layout = layout, rows = {}, smallRows = {}, bigRows = {},
                              positions = {}, panelParts = {} }, View)
  self.maps = model.maps
  self.factions = game.factions()
  self.colors = game.colors()
  self.personalities = game.personalities()
  notePanel(self, screen)
  initMapPanel(self, settings)
  initRulesPanel(self, settings)
  self:refresh()
  if self.mapList then
    local index = self.mapList:selected()
    if index then
      self.mapList:show(index)
    end
  end
  return self
end

return setupscreen
