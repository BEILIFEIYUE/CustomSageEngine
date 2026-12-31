-- shell/postgame.lua -- CustomSageEngine (R7.7): the statistics after a game (fem_m_postgameRoundup, Red Alert 3's skirmish and
-- multiplayer roundup: STATISTICS), the controller of the screen "postgame", shown once a game has been left (main.lua).
--
-- The screen, and what its class (fem_m_postgameRoundup) did, done here with the game's record of the game
-- (game.postgame(): the original asked the game for POSTGAME_PLAYER_COUNT, POSTGAME_PLAYERNAMES, POSTGAME_PLAYERCOLORS
-- and POSTGAME_STATS):
-- - the title bar (STATISTICS);
-- - four tabs, the radio buttons "radUnits", "radStructures", "radResources", "radStats" (controller "rctlTop"; the
--   first checked; their label in the box, "labelMC", moved above it, not shown): the first three show "mcGraph", the players' units, structures (alive, those that count for the
--   score) and the money they had earned, over the game, a line each in their colours (the game drew them in the clip
--   "PostGame_Graph": here lines drawn over "mcGraph", the clip's placeholder hidden); the ticks "tf_X0" .. "tf_X7" the
--   time, "tf_Y0" .. "tf_Y7" the values, each at a line of the grid (steps that keep the lines inside it). The fourth
--   shows "mcStats": the table "lbStats" (a row a statistic, its name and then a column a player, the values in the
--   player's colour; Lucida Sans 14, 22 high) and over the columns the players' numbers in their colours
--   ("mcPlayerCircleNumber": "mcPlayerCircle0" .. 5, "tfPlayerNumber0" .. 5).
-- - the players, "mcPlayers": "mcPlayerInfo0" .. 5 (two columns of three) each the player's name ("tfPlayerName"),
--   number ("tfPlayerNumber" on "mcPlayerColor", in the player's colour) and faction's flag ("mcPlayerFlag", a RenderImage:
--   the faction's picture); "mcPlayerIcon" (an online player's picture) is not shown. The players' radio buttons only
--   traced in the original: left out.
-- - MAIN MENU ("btnMainMenu"), CONTINUE ("btnNext": back to the skirmish's setup; R9.2: after a network game, its
--   lobby), SAVE ("btnSaveReplay", R7.8: the last game's replay kept under a name, shell/saveload.lua).
-- More than six players (R7.7: twelve): the table's player columns narrower, numbers over all of them (copies of the
-- first circle), its lines between them (copies); the players in two grids side by side (the screen's export
-- "mcPlayersGrid" again: four columns of three), scaled to fit; the graph's legend (Victory, Defeat, Superweapon) under
-- them hidden.
-- The statistics: units created, lost, enemy units killed, their ratio, structures created, lost, destroyed, captured,
-- ore collected, the average income a minute, the session's length (what Red Alert 3 showed besides, structures sold,
-- infiltrated, powers and abilities used, the efficiency, is not recorded). The music: StatsWinTrack when the local
-- player won, else StatsLoseTrack, by the local player's faction (game.musicEvent("SetPlayerSoviet") ... first).
--
-- For scripts (tests): postgame.state() -> { tab ("units", "structures", "money", "stats"), players = { { name,
-- number, color, flag, visible } }, rows = { { label, values = { ... } } }, columns (the table's player columns),
-- circles = { { number, color, visible } }, lines (drawn on the graph), xticks, yticks (their texts) };
-- postgame.tab(name) checks a tab as a press does; postgame.tabs() -> { name = radio button }; postgame.buttons() ->
-- { mainMenu, next, save }; postgame.music() -> the music it asked for.

local ui = require("ui")
local button = require("cafe.button")
local listbox = require("cafe.listbox")
local scrollbar = require("cafe.scrollbar")
local radio = require("cafe.radio")

local postgame = {}

local SIX = 6
local SCREEN = "fem_m_postgameroundup"
local TABS = {
  { holder = "radUnits", name = "units", series = "units" },
  { holder = "radStructures", name = "structures", series = "structures" },
  { holder = "radResources", name = "money", series = "money" },
  { holder = "radStats", name = "stats" },
}
-- the table (initStatsTable): its columns' widths and margins, the font
local NAME_COLUMN = 230
local PLAYER_COLUMNS = { { 5, 115 }, { 5, 115 }, { 0, 115 }, { 5, 115 }, { 5, 115 }, { 5, 115 } }	-- (left, width)
local TABLE_FONT = 14
local SEPARATORS = { 24, 31 }	-- the depths of the lines between the columns ("mcStats")
local LEGEND = { 124, 127 }		-- ... of the graph's legend (the screen)
local GRID_GAP = 6				-- between the two grids of players
local NAME_FONT_BIG = 18		-- the players' names in the two grids (scaled down)
local GRAPH_LINE = 2
local TIME_STEPS = { 5, 10, 15, 30, 60, 120, 180, 240, 300, 600, 900, 1200, 1800, 3600, 7200, 10800 }

local function retailStatsOn()
  if game and game.postgameStatsOn then
    return game.postgameStatsOn()
  end
  if game and game.ruleSwitch then
    return game.ruleSwitch("CSE_RA3_POSTGAME_STATS_OLD")
  end
  return true
end

local function clock(seconds)
  seconds = math.floor((seconds or 0) + 0.5)
  local h, m, sec = seconds // 3600, (seconds // 60) % 60, seconds % 60
  if h > 0 then
    return string.format("%d:%02d:%02d", h, m, sec)
  end
  return string.format("%d:%02d", m, sec)
end

local function compact(v)
  if v >= 1000 then
    local k = v / 1000
    return (k == math.floor(k) and string.format("%dk", k) or string.format("%.1fk", k))
  end
  return tostring(math.floor(v))
end

-- Legacy 11-row table (CSE_RA3_POSTGAME_STATS_OLD=1)
local LEGACY_STATS = {
  { "APT:POSTGAMEUNITSCREATED", function(p) return p.stats.unitsBuilt end },
  { "APT:POSTGAMEUNITSLOST", function(p) return p.stats.unitsLost end },
  { "APT:POSTGAMEUNITSKILLED", function(p) return p.stats.unitsKilled end },
  { "APT:POSTGAMEUNITKILLDEATHRATIO", function(p)
      return string.format("%.2f", p.stats.unitsKilled / math.max(1, p.stats.unitsLost))
    end },
  { "APT:POSTGAMESTRUCTURESCREATED", function(p) return p.stats.structuresBuilt end },
  { "APT:POSTGAMESTRUCTURESLOST", function(p) return p.stats.structuresLost end },
  { "APT:POSTGAMESTRUCTURESDESTROYED", function(p) return p.stats.structuresKilled end },
  { "APT:POSTGAMESTRUCTURESCAPTURED", function(p) return p.stats.structuresCaptured end },
  { "APT:POSTGAMERESOURCESGATHERED", function(p) return p.stats.moneyEarned end },
  { "APT:POSTGAMEAVGINCOMEPERMINUTE", function(p, length)
      return length > 0 and math.floor(p.stats.moneyEarned * 60 / length + 0.5) or 0
    end },
  { "APT:POSTGAMESESSIONLENGTH", function(_, length) return clock(length) end },
}

-- Retail UIComponentPostGame default 16-row list (RA3 1.12 & Uprising 1.0, 0xE9D43F6C)
local RETAIL_STAT_DEFS = {
  { type = "SessionLength",              label = "APT:PostGameSessionLength" },
  { type = "StructuresCreated",          label = "APT:PostGameStructuresCreated" },
  { type = "StructuresLost",             label = "APT:PostGameStructuresLost" },
  { type = "StructuresDestroyed",        label = "APT:PostGameStructuresDestroyed" },
  { type = "StructuresCaptured",         label = "APT:PostGameStructuresCaptured" },
  { type = "StructuresSold",             label = "APT:PostGameStructuresSold" },
  { type = "UnitsCreated",               label = "APT:PostGameUnitsCreated" },
  { type = "UnitsLost",                  label = "APT:PostGameUnitsLost" },
  { type = "UnitsKilled",                label = "APT:PostGameUnitsKilled" },
  { type = "UnitKillDeathRatio",         label = "APT:PostGameUnitKillDeathRatio" },
  { type = "AvgIncomePerMinute",         label = "APT:PostGameAvgIncomePerMinute" },
  { type = "ResourcesGathered",          label = "APT:PostGameResourcesGathered" },
  { type = "EfficiencyRatio",            label = "APT:PostGameEfficiencyRatio" },
  { type = "EnemyStructuresInfiltrated", label = "APT:PostGameEnemyStructuresInfiltrated" },
  { type = "UnitAbilitiesUsed",          label = "APT:PostGameUnitAbilitiesUsed" },
  { type = "CommanderPowersUsed",        label = "APT:PostGameCommanderPowersUsed" },
}

-- Retail ratio formatter (RA3 1.12 0x00918090 / Uprising 1.0 0x0092B390, E1): "-" when numerator == 0, else "%1.2f"
local function formatRetailRatio(num, den)
  num = tonumber(num) or 0
  den = tonumber(den) or 1
  if math.abs(num) < 0.0001 then
    return "-"
  end
  if math.abs(den) < 0.0001 then
    den = 1.0
  end
  return string.format("%.2f", num / den)
end

local function playerSessionSec(p, data)
  if p and p.length ~= nil then
    return math.max(0, math.floor(tonumber(p.length) or 0))
  end
  local raw = (p and p.defeated and p.defeatedAt) or (data and data.length) or 0
  return math.max(0, math.floor(tonumber(raw) or 0))
end

local function isUprisingMode(data)
  if data and data.isUprising ~= nil then
    return data.isUprising == true
  end
  return game and game.uprisingMode and game.uprisingMode() == "pure" or false
end

-- Retail 17-case PostGameStatType switch (RA3 1.12 0x00AA6A10 / Uprising 1.0 0x00AB95F0, E1 + E2)
local function formatRetailStat(statType, p, data)
  local st = (p and p.stats) or {}
  local sec = playerSessionSec(p, data)
  if statType == "SessionLength" then
    if isUprisingMode(data) then
      -- Uprising 1.0 0x00AB96FD -> 0x0092C7D0(..., 1, 2) -> 0x0092B620
      local sep = (data and data.elapsedTimeSeparator) or ui.string("GUI:ElapsedTimeSeparator") or ":"
      return string.format("%02d%s%02d%s%02d", sec // 3600, sep, (sec % 3600) // 60, sep, sec % 60)
    end
    -- RA3 1.12 0x00AA6B17..0x00AA6BAA
    local days = sec // 86400
    local hours = (sec % 86400) // 3600
    local mins = (sec % 3600) // 60
    local secs = sec % 60
    if days > 0 then
      return string.format("%02d:%02d:%02d:%02d", days, hours, mins, secs)
    end
    return string.format("%02d:%02d:%02d", hours, mins, secs)
  elseif statType == "StructuresCreated" then
    return string.format("%d", math.floor(st.structuresBuilt or 0))
  elseif statType == "StructuresLost" then
    return string.format("%d", math.floor(st.structuresLost or 0))
  elseif statType == "StructuresDestroyed" then
    return string.format("%d", math.floor(st.structuresKilled or 0))
  elseif statType == "StructuresCaptured" then
    return string.format("%d", math.floor(st.structuresCaptured or 0))
  elseif statType == "StructuresSold" then
    return string.format("%d", math.floor(st.structuresSold or 0))
  elseif statType == "UnitsCreated" then
    return string.format("%d", math.floor(st.unitsBuilt or 0))
  elseif statType == "UnitsLost" then
    return string.format("%d", math.floor(st.unitsLost or 0))
  elseif statType == "UnitsKilled" then
    return string.format("%d", math.floor(st.unitsKilled or 0))
  elseif statType == "UnitKillDeathRatio" then
    return formatRetailRatio(st.unitsKilled or 0, math.max(1, st.unitsLost or 0))
  elseif statType == "AvgIncomePerMinute" then
    local res = math.floor(st.moneyEarned or 0)
    local mins = sec // 60
    return string.format("%d", mins ~= 0 and (res // mins) or res)
  elseif statType == "AvgIncomePerSecond" then
    local res = math.floor(st.moneyEarned or 0)
    return string.format("%d", res // math.max(1, sec))
  elseif statType == "ResourcesGathered" then
    return string.format("%d", math.floor(st.moneyEarned or 0))
  elseif statType == "EfficiencyRatio" then
    return formatRetailRatio(st.valueOfUnitsKilled or 0, math.max(1, st.valueOfUnitsLost or 0))
  elseif statType == "EnemyStructuresInfiltrated" then
    return string.format("%d", math.floor(st.enemyStructuresInfiltrated or 0))
  elseif statType == "UnitAbilitiesUsed" then
    return string.format("%d", math.floor(st.unitAbilitiesUsed or 0))
  elseif statType == "CommanderPowersUsed" then
    return string.format("%d", math.floor(st.commanderPowersUsed or 0))
  end
  return "0"
end

-- Retail X-axis localized time label (RA3 1.12 0x00AA7150 / Uprising 1.0 0x00AB9CF0, E1)
local function formatRetailAxisTime(sec, maxSec)
  sec = math.max(0, math.floor(sec or 0))
  maxSec = math.max(0, math.floor(maxSec or 0))
  local tmpl
  if maxSec >= 86400 then
    tmpl = ui.string("APT:TimeDaysHoursMinute") or "d:h:m"
  elseif maxSec >= 3600 then
    tmpl = ui.string("APT:TimeHoursMinute") or "h:m"
  else
    tmpl = ui.string("APT:TimeMinuteSecond") or "m:s"
  end
  local map = {
    s = string.format("%02d", sec % 60),
    m = string.format("%02d", (sec // 60) % 60),
    h = string.format("%02d", (sec // 3600) % 24),
    d = string.format("%d", sec // 86400),
  }
  return (tmpl:gsub("[smhd]", map))
end

local OUTCOME_ICONS = {
  [0] = "AptTimelineVictorious",
  [1] = "AptTimelineDefeated",
  [2] = "AptTimelineDisconnected",
}

local s = nil

local function text(field, value)
  if field and field.kind == "text" then
    field.text = value or ""
  end
end

-- the children of an object at depths from .. to, by depth
local function atDepths(obj, from, to)
  local found = {}
  for _, c in ipairs(obj and obj:children() or {}) do
    if c.depth >= from and c.depth <= to then
      found[#found + 1] = c
    end
  end
  table.sort(found, function(a, b)
    return a.depth < b.depth
  end)
  return found
end

-- the children with a name, by depth
local function named(obj, name)
  local found = {}
  for _, c in ipairs(obj and obj:children() or {}) do
    if c.name == name then
      found[#found + 1] = c
    end
  end
  table.sort(found, function(a, b)
    return a.depth < b.depth
  end)
  return found
end

-- --- the players ---------------------------------------------------------------------------------------------------

local function fillPanel(panel, i, p)
  text(panel:child("tfPlayerName"), p.name)
  text(panel:child("tfPlayerNumber"), i .. "&Outline")
  local swatch = panel:child("mcPlayerColor")
  if swatch then
    swatch.color = p.color or 0xFFFFFF
  end
  local flag = panel:child("mcPlayerFlag")
  if flag then
    flag.image = p.image
    flag.visible = p.image ~= nil
  end
  local icon = panel:child("mcPlayerIcon")
  if icon then
    icon.visible = false
  end
  panel.visible = true
  s.shown.players[i] = { name = p.name, number = i, color = p.color, flag = p.image, visible = true }
end

local function initPlayers()
  local screen = s.screen
  local grid = screen:child("mcPlayers")
  if not grid then
    return
  end
  local players = s.players
  local panels = {}
  if #players > SIX then
    -- two grids side by side, each two columns of three, scaled to fit where the one was (and the legend)
    local second = screen:attach("mcPlayersGrid", "mcPlayers2", grid.depth + 1)
    local x0, y0, x1, y1 = grid:localBounds()
    if second and x0 then
      local width, height = x1 - x0, y1 - y0
      local left, right = x0 - 10, 1167.3		-- (the screen's panel: its frame's right)
      local scale = (right - left - GRID_GAP) / (2 * width)
      local top, bottom = y0, 682				-- (above the bottom bar)
      local y = top + ((bottom - top) - height * scale) / 2
      grid.scaleX, grid.scaleY = scale, scale
      second.scaleX, second.scaleY = scale, scale
      grid.x, grid.y = left, y
      second.x, second.y = left + width * scale + GRID_GAP, y
      for _, o in ipairs(atDepths(screen, LEGEND[1], LEGEND[2])) do
        o.visible = false
      end
      s.grids = { grid, second }
    else
      s.grids = { grid }
    end
    for _, g in ipairs(s.grids) do
      for k = 0, SIX - 1 do
        panels[#panels + 1] = g:child("mcPlayerInfo" .. k)
      end
    end
  else
    s.grids = { grid }
    for k = 0, SIX - 1 do
      panels[#panels + 1] = grid:child("mcPlayerInfo" .. k)
    end
  end
  for i, panel in ipairs(panels) do
    local p = players[i]
    if p then
      fillPanel(panel, i, p)
      if #players > SIX then
        local name = panel:child("tfPlayerName")
        if name then
          name.fontHeight = NAME_FONT_BIG
        end
      end
    elseif panel then
      panel.visible = false
    end
  end
end

-- --- the table ---------------------------------------------------------------------------------------------------

-- the columns of the players: { left, width } each
local function playerColumns(n, total)
  if n <= SIX then
    return PLAYER_COLUMNS
  end
  local columns = {}
  local width = math.floor((total - NAME_COLUMN - 5 * n) / n)
  for k = 1, n do
    columns[k] = { 5, width }
  end
  return columns
end

local function initTable()
  local stats = s.screen:child("mcStats")
  local clip = stats and stats:child("lbStats")
  if not clip then
    return
  end
  local p = clip:params() or {}
  local total = tonumber(p.m_renderWidth) or 944
  local n = #s.players
  local players = playerColumns(n, total)
  local columns = { { width = NAME_COLUMN, fontSize = TABLE_FONT } }
  for k, c in ipairs(players) do
    columns[k + 1] = { left = c[1], width = c[2], fontSize = TABLE_FONT }
  end
  local bar = scrollbar.new(stats:child("scrollBar"))
  s.table = listbox.new(clip, {
    columns = columns,
    entryHeight = 22,
    entries = tonumber(p.m_numEntries) or 11,
    width = total,
    height = tonumber(p.m_renderHeight),
    margin = tonumber(p.m_backgroundMargin) or 2,
    background = p.m_BgVisible == "true",
    alternate = p.m_alternateBackgroundColors == "true"
                and { tonumber(p.m_backgroundColor1) or 0x280607, tonumber(p.m_backgroundColor2) or 0 } or nil,
    scrollbar = bar,
  })
  if not s.table then
    return
  end
  if bar then
    bar:setSize(s.table.height)
  end
  local labels = {}
  s.shown.rows = {}
  if retailStatsOn() then
    local defs = (s.data.statDefs and #s.data.statDefs > 0) and s.data.statDefs or RETAIL_STAT_DEFS
    for r, def in ipairs(defs) do
      labels[r] = ui.string(def.label) or def.label
      s.shown.rows[r] = { label = labels[r], type = def.type, values = {} }
    end
    s.table:setColumn(1, labels)
    for k = 1, #players do
      local values = {}
      local player = s.players[k]
      for r, def in ipairs(defs) do
        if player then
          local v = tostring(formatRetailStat(def.type, player, s.data))
          values[r] = { v, player.color }
          s.shown.rows[r].values[k] = v
        else
          values[r] = ""
        end
      end
      s.table:setColumn(k + 1, values)
    end
  else
    for r, row in ipairs(LEGACY_STATS) do
      labels[r] = ui.string(row[1]) or row[1]
      s.shown.rows[r] = { label = labels[r], values = {} }
    end
    s.table:setColumn(1, labels)
    for k = 1, #players do
      local values = {}
      local player = s.players[k]
      for r, row in ipairs(LEGACY_STATS) do
        if player then
          local v = tostring(row[2](player, s.data.length or 0))
          values[r] = { v, player.color }
          s.shown.rows[r].values[k] = v
        else
          values[r] = ""
        end
      end
      s.table:setColumn(k + 1, values)
    end
  end
  s.table:refresh()
  s.shown.columns = #players
  -- the lines between the columns (more players: moved, and copies of them)
  local lines = atDepths(stats, SEPARATORS[1], SEPARATORS[2])
  if n > SIX and #lines > 0 then
    table.sort(lines, function(a, b)
      return a.x < b.x
    end)
    local edges = { lines[1].x }	-- the table's left edge, then after each column
    local x = clip.x
    for c, col in ipairs(columns) do
      x = x + (col.left or 0) + col.width
      edges[c + 1] = x + 1
    end
    for k = #lines + 1, #edges do
      lines[k] = lines[1]:duplicate("separator" .. k, 200 + k)
    end
    for k, line in ipairs(lines) do
      if line then
        line.x = edges[k] or line.x
      end
    end
  end
  -- the players' numbers over their columns
  local group = s.screen:child("mcPlayerCircleNumber")
  if not group then
    return
  end
  local circles = {}
  for k = 0, SIX - 1 do
    circles[k + 1] = { circle = group:child("mcPlayerCircle" .. k), fields = named(group, "tfPlayerNumber" .. k) }
  end
  if n > SIX and circles[1].circle then
    -- copies of the first, over each column
    local first = circles[1]
    for k = SIX + 1, n do
      local copy = { circle = first.circle:duplicate("mcPlayerCircle" .. (k - 1), 100 + k), fields = {} }
      for f, field in ipairs(first.fields) do
        copy.fields[f] = field:duplicate("tfPlayerNumber" .. (k - 1), 120 + 2 * k + f)
      end
      circles[k] = copy
    end
    local x = clip.x + stats.x - group.x
    local cx0, _, cx1 = first.circle:localBounds()
    local half = cx0 and (cx1 - cx0) / 2 or 13
    local fieldOffset = first.fields[1] and (first.fields[1].x - first.circle.x) or 9.85
    for c = 2, #columns do
      x = x + (columns[c - 1].left or 0) + columns[c - 1].width
      local center = x + (columns[c].left or 0) + columns[c].width / 2
      local ci = circles[c - 1]
      if ci and ci.circle then
        ci.circle.x = center - half
        for _, field in ipairs(ci.fields) do
          field.x = ci.circle.x + fieldOffset
        end
      end
    end
  end
  s.shown.circles = {}
  for k, ci in ipairs(circles) do
    local player = s.players[k]
    if ci.circle then
      ci.circle.visible = player ~= nil
      if player then
        ci.circle.color = player.color or 0xFFFFFF
      end
    end
    -- (two fields of that name: the first, white, shows the number outlined, as the original's eval found it)
    for f, field in ipairs(ci.fields) do
      field.visible = player ~= nil
      text(field, (player and f == 1) and (k .. "&Outline") or "")
    end
    s.shown.circles[k] = { number = player and k or nil, color = player and player.color, visible = player ~= nil }
  end
end

-- --- the graph ---------------------------------------------------------------------------------------------------

local function niceStep(least, steps)
  if steps then
    for _, v in ipairs(steps) do
      if v >= least then
        return v
      end
    end
    return steps[#steps] * math.ceil(least / steps[#steps])
  end
  least = math.max(least, 1)
  local p = 10 ^ math.floor(math.log(least, 10))
  for _, m in ipairs({ 1, 2, 5, 10 }) do
    if m * p >= least - 1e-9 then
      return m * p
    end
  end
  return 10 * p
end

local function findGraphArea(graph)
  for _, o in ipairs(graph:children()) do
    local p = o.kind == "movieclip" and o:params()
    if p and p._type == "PostGame_Graph" then
      return o
    end
  end
  return nil
end

local function drawRetailGraph(series, ax0, ay0, ax1, ay1)
  local graph = s.graph
  local data = s.data
  local uprising = isUprisingMode(data)
  local left, top = ax0, ay0
  local width, height = ax1 - ax0, ay1 - ay0
  if width <= 0 or height <= 0 then
    return
  end

  local maxSamples = 0
  local maxSec = 0
  local vmax = 0
  for _, p in ipairs(s.players) do
    local values = p[series] or {}
    if #values > maxSamples then
      maxSamples = #values
    end
    if #values > 0 then
      local pSec = playerSessionSec(p, data)
      if pSec > maxSec then
        maxSec = pSec
      end
      for _, v in ipairs(values) do
        if v > vmax then
          vmax = v
        end
      end
    end
  end

  -- Y-axis step and ceiling (RA3 1.12 0x00AA7150 vs Uprising 1.0 0x00AB9CF0, E1)
  local iv = math.max(0, math.floor(vmax))
  local ystep, yMax
  if uprising then
    ystep = (iv // 8) + 1
    yMax = 8 * ystep
  else
    local digits = #tostring(iv)
    local exp = math.max(1, digits - 2)
    local unit = math.floor(10 ^ exp + 0.5)
    ystep = (unit * ((iv // unit) + 1)) // 10
    if ystep < 1 then
      ystep = 1
    end
    yMax = 10 * ystep
  end

  local yTickCount = uprising and 9 or 8
  for k = 0, yTickCount - 1 do
    local fy = graph:child("tf_Y" .. k)
    local label = string.format("%d", k * ystep)
    if k < 8 or fy then
      s.shown.yticks[k + 1] = label
    end
    text(fy, label)
  end

  -- X-axis labels (0x00AA7150 / 0x00AB9CF0: v41 = 4*k for k = 0..7, sec = maxSec * v41 // 31, E1)
  for k = 0, 7 do
    local fx = graph:child("tf_X" .. k)
    local sec = (maxSec * (4 * k)) // 31
    local label = formatRetailAxisTime(sec, maxSec)
    s.shown.xticks[k + 1] = label
    text(fx, label)
  end
  local fx8 = graph:child("tf_X8")
  if fx8 then
    text(fx8, formatRetailAxisTime(maxSec, maxSec))
  end

  if maxSamples <= 0 then
    return
  end

  -- Player polylines (RA3 1.12 0x00AA6730 dual-stroke 3.0@0x7F + 1.0@0xFF; Uprising 1.0 0x00AB9330 single-stroke 1.0@0xFF, E1)
  for _, p in ipairs(s.players) do
    local values = p[series] or {}
    local nSamples = #values
    if nSamples >= 1 then
      local points = {}
      local step = 0
      while true do
        local px = left + step
        local idx = math.floor((maxSamples / width) * (px - left))
        if idx < 0 then
          idx = 0
        end
        local done = false
        if idx >= nSamples then
          done = true
          idx = nSamples - 1
        end
        local py = (top + height) - values[idx + 1] * (height / yMax)
        local n = #points
        if n >= 4 and points[n - 1] == py and points[n - 3] == py then
          points[n - 2] = px
        else
          points[n + 1] = px
          points[n + 2] = py
        end
        if done or (left + width) <= px then
          break
        end
        step = step + 1
      end
      if #points == 2 then
        points[3] = math.min(left + width, points[1] + 1)
        points[4] = points[2]
      end
      local rgb = (p.color or 0xFFFFFF) & 0xFFFFFF
      local drawn = false
      if not uprising then
        graph:drawLine(points, 0x7F000000 | rgb, 3.0)
        drawn = graph:drawLine(points, 0xFF000000 | rgb, 1.0)
      else
        drawn = graph:drawLine(points, 0xFF000000 | rgb, 1.0)
      end
      if drawn then
        s.shown.lines = s.shown.lines + 1
      end
    end
  end

  -- Outcome & superweapon markers (RA3 1.12 0x00AA6910 @ 1.0x; Uprising 1.0 0x00AB9510 @ 0.6x, E1)
  local iconScale = uprising and 0.6 or 1.0
  local function plotIcon(pIdx, values, sampleIdx0, imgName)
    if not imgName or #values < 1 or not graph.drawImage then
      return
    end
    local clamped = math.max(0, math.min(#values - 1, math.floor(sampleIdx0)))
    local cx = left + ((sampleIdx0 + 1) / maxSamples) * width
    if cx > left + width then
      cx = left + width
    elseif cx < left then
      cx = left
    end
    local cy = (top + height) - values[clamped + 1] * (height / yMax)
    local ok = graph:drawImage(imgName, cx, cy, iconScale)
    s.shown.icons[#s.shown.icons + 1] = {
      player = pIdx,
      image = imgName,
      x = cx,
      y = cy,
      sample = sampleIdx0,
      scale = iconScale,
      valid = ok,
    }
  end

  for pIdx, p in ipairs(s.players) do
    local values = p[series] or {}
    if #values >= 1 then
      local outcome = p.outcome
      if outcome == nil then
        outcome = p.won and 0 or (p.defeated and 1 or 3)
      end
      if outcome ~= 3 and OUTCOME_ICONS[outcome] then
        plotIcon(pIdx, values, #values - 1, OUTCOME_ICONS[outcome])
      end
      for _, swSample in ipairs(p.superweaponSamples or {}) do
        plotIcon(pIdx, values, swSample, "AptTimelineSuperWeapon")
      end
    end
  end
end

local function drawGraph(series)
  local graph = s.graph
  if not graph then
    return
  end
  graph:clearLines()
  if graph.clearImages then
    graph:clearImages()
  end
  s.shown.lines = 0
  s.shown.icons = {}
  s.shown.xticks, s.shown.yticks = {}, {}
  local ax0, ay0, ax1, ay1
  if s.area then
    ax0, ay0, ax1, ay1 = s.area:localBounds()
  end
  local x0f, x7f = graph:child("tf_X0"), graph:child("tf_X7")
  local y0f, y7f = graph:child("tf_Y0"), graph:child("tf_Y7")
  if not (ax0 and x0f and x7f and y0f and y7f) then
    return
  end
  if retailStatsOn() then
    drawRetailGraph(series, ax0, ay0, ax1, ay1)
    return
  end
  -- the ticks' places: the grid's lines (the time's under each label's middle, the values' under each label)
  local bx0 = select(1, x0f:localBounds())
  local bx7 = select(1, x7f:localBounds())
  local xa, xb = bx0 + 17, bx7 + 17
  local _, _, _, by0 = y0f:localBounds()
  local _, _, _, by7 = y7f:localBounds()
  local ya, yb = by0, by7
  local data = s.data
  local times = data.times or {}
  local length = data.length or 0
  local vmax = 0
  for _, p in ipairs(s.players) do
    for _, v in ipairs(p[series] or {}) do
      vmax = math.max(vmax, v)
    end
  end
  local xstep = niceStep(math.max(length, 1) * (xb - xa) / (7 * math.max(1, ax1 - 2 - xa)), TIME_STEPS)
  local ystep = niceStep(math.max(vmax, 1) * (ya - yb) / (7 * math.max(1, ya - (ay0 + 2))))
  if series ~= "money" then
    ystep = math.max(1, math.ceil(ystep))
  end
  for k = 0, 7 do
    local fx, fy = graph:child("tf_X" .. k), graph:child("tf_Y" .. k)
    s.shown.xticks[k + 1] = clock(k * xstep)
    s.shown.yticks[k + 1] = compact(k * ystep)
    text(fx, s.shown.xticks[k + 1])
    text(fy, s.shown.yticks[k + 1])
  end
  local function xOf(t)
    return xa + (xb - xa) * t / (7 * xstep)
  end
  local function yOf(v)
    return ya + (yb - ya) * v / (7 * ystep)
  end
  for _, p in ipairs(s.players) do
    local values = p[series] or {}
    local points = {}
    for i, v in ipairs(values) do
      local t = times[i] or ((i - 1) * (data.every or 1))
      points[#points + 1] = math.min(xOf(t), ax1 - 1)
      points[#points + 1] = math.max(yOf(v), ay0 + 1)
    end
    if #points >= 4 and graph:drawLine(points, p.color or 0xFFFFFF, GRAPH_LINE) then
      s.shown.lines = s.shown.lines + 1
    end
  end
end

local function initGraph()
  s.graph = s.screen:child("mcGraph")
  if not s.graph then
    return
  end
  -- (the game drew the graph in its clip: its placeholder is not shown)
  s.area = findGraphArea(s.graph)
  if s.area then
    s.area.visible = false
  end
end

-- --- the tabs and the buttons -------------------------------------------------------------------------------------

local function setTab(def)
  s.tab = def.name
  s.shown.tab = def.name
  local stats, graph = s.screen:child("mcStats"), s.graph
  local circles = s.screen:child("mcPlayerCircleNumber")
  local isTable = def.series == nil
  if stats then
    stats.visible = isTable
  end
  if graph then
    graph.visible = not isTable
  end
  if circles then
    circles.visible = isTable
  end
  if not isTable then
    drawGraph(def.series)
  end
end

local function initTabs()
  s.tabs = {}
  local byButton = {}
  s.radios = radio.group(function(_, b)
    setTab(byButton[b])
  end)
  for _, def in ipairs(TABS) do
    local b = s.radios:add(s.screen:child(def.holder))
    if b then
      s.tabs[def.name] = b
      byButton[b] = def
      -- (this screen's tab content shows its label in its box: checkBoxMC's field; its labelMC is moved up out of
      -- the tab, under the title bar, where it would show through)
      local outside = b.content:child("labelMC")
      if outside then
        outside.visible = false
      end
    end
  end
  if s.tabs.units then
    s.radios:check(s.tabs.units)
  end
  setTab(TABS[1])
end

local function initButtons()
  local shell = require("shell.shell")
  local screen = s.screen
  s.buttons = {}
  -- (R9.2) after a network game: CONTINUE back to its lobby; MAIN MENU leaves the lobby
  local lan = game.lan.isOpen()
  s.buttons.mainMenu = button.make(screen:child("btnMainMenu"), "$MAIN_MENU", function()
    if lan then
      game.lan.close()
    end
    shell.go("main")
  end)
  s.buttons.next = button.make(screen:child("btnNext"), "$NEXT", function()
    shell.go(lan and "lanlobby" or "skirmish")
  end)
  -- (R7.8) the last game's replay kept under a name
  s.buttons.save = button.make(screen:child("btnSaveReplay"), "$SAVE", function()
    shell.go("saveload", { mode = "save", from = "postgame" })
  end)
  if s.buttons.save then
    s.buttons.save:enable(shell.has("saveload"))
  end
end

-- the music (playStatsMusic): StatsWinTrack or StatsLoseTrack (DID_LOCAL_PLAYER_WIN), by the local player's faction
-- (the music's SetPlayerAllied, SetPlayerSoviet, SetPlayerJapan first, as the game did when it started)
local FACTION_MUSIC = { Allies = "SetPlayerAllied", Soviet = "SetPlayerSoviet", Japan = "SetPlayerJapan" }

local function playStatsMusic()
  local me = nil
  for _, p in ipairs(s.players) do
    if p["local"] then
      me = p
    end
  end
  local faction = me and FACTION_MUSIC[me.side or ""]
  if faction then
    game.musicEvent(faction)
  end
  s.music = (me and me.won) and "StatsWinTrack" or "StatsLoseTrack"
  game.music(s.music)
end

function postgame.onShow(screen)
  local data = game.postgame() or {}
  s = { screen = screen, data = data, players = data.players or {}, shown = { players = {}, rows = {}, circles = {} } }
  require("shell.shell").title(screen)
  initPlayers()
  initTable()
  initGraph()
  initTabs()
  initButtons()
  playStatsMusic()
end

function postgame.onHide(screen)
  s = nil
end

function postgame.state()
  return s and s.shown
end

-- the music it asked for
function postgame.music()
  return s and s.music
end

function postgame.tab(name)
  if not s then
    return false
  end
  for _, def in ipairs(TABS) do
    if def.name == name and s.tabs[name] then
      s.radios:check(s.tabs[name])
      setTab(def)
      return true
    end
  end
  return false
end

function postgame.tabs()
  return s and s.tabs or {}
end

function postgame.buttons()
  return s and s.buttons or {}
end

postgame.SCREEN = SCREEN

return postgame
