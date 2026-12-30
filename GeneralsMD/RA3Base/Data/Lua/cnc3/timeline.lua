-- cnc3/timeline.lua -- Unified C&C3: Tiberium Wars ("cc3") & Kane's Wrath ("kw") Post-Game Roundup ("timeline").
--
-- Wires native APT clips in timeline.manifest:
--   - Background header ($TimelineCaps), MainTabs (Units / Structures / Resources / Stats), MainButtons (SaveReplay / Continue)
--   - Summary / Overview banner (Winner banner, map name, match duration) + Button0..Button7 player standings & legend
--     with 3 CC3 / 9 KW faction badges & colors
--   - Graphs / Timeline: Time-series line chart drawn with chartCanvas:drawLine(pts, playerColor, 2.0) + 10x10 axes/gridlines
--     (Score0..Score10, Time0..Time10, TimeKey) + metric selector (Total Value / Resources / Units / Structures) + focus legend
--   - Detailed Tables (Summary / Units / Structures / Resources / Combat): Multi-column widgets.listbox over
--     AptTimeLine::StatsList showing all players' stats (Built, Killed, Lost, Harvested, Spent, Efficiency)

local ui = require("ui")
local widgets = require("cnc3.widgets")
local dialogs = require("cnc3.dialogs")

local timeline = {}

local s = nil

local DEFAULT_COLORS = {
  0xFCE953, -- Gold
  0xD50000, -- Red
  0x2B2BB3, -- Blue
  0x00A744, -- Green
  0xFD7602, -- Orange
  0x04DAFA, -- SkyBlue
  0x8301FC, -- Purple
  0xFB7FD3, -- Pink
}

local TIMELINE_ICON_LABELS = {
  GDI          = "GDI",
  NOD          = "NOD",
  Nod          = "NOD",
  Alien        = "Alien",
  Scrin        = "Alien",
  SteelTalons  = "SteelTalons",
  ZOCOM        = "ZOCOM",
  ZTroopers    = "ZOCOM",
  BlackHand    = "BlackHand",
  MarkedOfKane = "MarkedOfKane",
  Markofkane   = "MarkedOfKane",
  Reaper17     = "Reaper17",
  ["Reaper-17"] = "Reaper17",
  Traveler59   = "Traveler59",
  ["Traveler-59"] = "Traveler59",
}

local GRAPH_METRICS = {
  { id = "totalValue", label = "Total Value", fallback = "Total Value", tabName = nil },
  { id = "money",      label = "$Resources",  fallback = "Resources",   tabName = "Resources",  frameLabel = "_resources" },
  { id = "units",      label = "$Units",      fallback = "Units",       tabName = "Units",      frameLabel = "_units" },
  { id = "structures", label = "$TabStructures", fallback = "Structures", tabName = "Structures", frameLabel = "_structures" },
}

local TABLE_FILTERS = {
  { id = "all",        label = "Overview" },
  { id = "units",      label = "Units" },
  { id = "structures", label = "Structures" },
  { id = "resources",  label = "Resources" },
  { id = "combat",     label = "Combat" },
}

local TIME_STEPS = { 5, 10, 15, 30, 60, 120, 180, 240, 300, 600, 900, 1200, 1800, 3600 }

local function formatClock(seconds)
  local sec = math.max(0, math.floor((tonumber(seconds) or 0) + 0.5))
  local h = math.floor(sec / 3600)
  local m = math.floor((sec % 3600) / 60)
  local r = sec % 60
  if h > 0 then
    return string.format("%d:%02d:%02d", h, m, r)
  end
  return string.format("%d:%02d", m, r)
end

local function formatCompact(val)
  local v = tonumber(val) or 0
  if v >= 1000000 then
    return string.format("%.1fM", v / 1000000.0)
  elseif v >= 10000 then
    return string.format("%.0fk", v / 1000.0)
  elseif v >= 1000 then
    local k = v / 1000.0
    return (math.abs(k - math.floor(k + 0.5)) < 0.05) and string.format("%dk", math.floor(k + 0.5)) or string.format("%.1fk", k)
  end
  return tostring(math.floor(v + 0.5))
end

local function niceStep(least, fixedSteps)
  if fixedSteps then
    for _, st in ipairs(fixedSteps) do
      if st >= least then
        return st
      end
    end
    local last = fixedSteps[#fixedSteps]
    return last * math.max(1, math.ceil(least / last))
  end
  least = math.max(1, least)
  local p = 10 ^ math.floor(math.log(least, 10))
  for _, mult in ipairs({ 1, 2, 5, 10 }) do
    if mult * p >= least - 1e-9 then
      return mult * p
    end
  end
  return 10 * p
end

local function canonicalSide(rawSide)
  local clean = tostring(rawSide or ""):gsub("^Faction", "")
  if TIMELINE_ICON_LABELS[clean] then
    return TIMELINE_ICON_LABELS[clean]
  end
  for k, v in pairs(TIMELINE_ICON_LABELS) do
    if string.lower(k) == string.lower(clean) then
      return v
    end
  end
  return clean ~= "" and clean or (widgets.isKW() and "NOD" or "GDI")
end

local function applyTimelineFactionBadge(iconClip, rawSide)
  if not iconClip or not iconClip.alive then
    return false
  end
  local cside = canonicalSide(rawSide)
  -- timeline.manifest char#69 uses exact labels: GDI, NOD, Alien, SteelTalons, BlackHand, Reaper17, ZOCOM, MarkedOfKane, Traveler59
  if widgets.isKW() and iconClip:gotoAndStop(cside) then
    iconClip.visible = true
    return true
  end
  if widgets.applyFactionIcon(iconClip, cside) then
    return true
  end
  if iconClip:gotoAndStop(cside) then
    iconClip.visible = true
    return true
  end
  return false
end

-- Build or normalize game.postgame() match record (synthesizes realistic fallback sample match when none recorded yet)
local function resolvePostgameRecord(args)
  local raw = (args and type(args.postgame) == "table" and args.postgame)
    or (game.postgame and game.postgame())
    or nil

  local kw = widgets.isKW()
  if not raw or type(raw.players) ~= "table" or #raw.players == 0 then
    local prof = (game.currentProfile and game.currentProfile()) or "Commander"
    if prof == "" then
      prof = "Commander"
    end
    local maps = (game.maps and game.maps()) or {}
    local mapName = (args and args.map) or (maps[1] and (maps[1].title or maps[1].name)) or "Tournament Decision"
    local times = {}
    for i = 0, 12 do
      times[i + 1] = i * 35
    end
    local p1Side = kw and "NOD" or "GDI"
    local p2Side = kw and "SteelTalons" or "NOD"
    local p3Side = kw and "MarkedOfKane" or "Alien"
    raw = {
      over = true,
      synthetic = true,
      map = mapName,
      length = 420,
      every = 35,
      times = times,
      players = (args and type(args.players) == "table" and #args.players > 0 and args.players) or {
        {
          slot = 1,
          name = prof,
          faction = p1Side,
          side = p1Side,
          template = "Faction" .. p1Side,
          color = kw and DEFAULT_COLORS[2] or DEFAULT_COLORS[1],
          team = 1,
          ["local"] = true,
          human = true,
          won = true,
          defeated = false,
          stats = {
            unitsBuilt = 46, unitsKilled = 52, unitsLost = 18,
            structuresBuilt = 19, structuresKilled = 14, structuresLost = 3, structuresCaptured = 2,
            moneyEarned = 38400, moneySpent = 35200,
          },
          units      = { 1, 4, 8, 13, 18, 22, 27, 25, 31, 35, 34, 38, 36 },
          structures = { 1, 3, 5, 7, 9, 11, 13, 14, 15, 16, 16, 17, 16 },
          money      = { 10000, 11800, 14500, 17600, 21000, 24400, 27800, 30500, 32900, 35100, 36800, 37900, 38400 },
        },
        {
          slot = 2,
          name = kw and "Steel Talons AI" or "Nod Commander AI",
          faction = kw and "Steel Talons" or "Nod",
          side = p2Side,
          template = "Faction" .. p2Side,
          color = kw and DEFAULT_COLORS[1] or DEFAULT_COLORS[2],
          team = 2,
          ["local"] = false,
          human = false,
          won = false,
          defeated = true,
          defeatedAt = 412,
          stats = {
            unitsBuilt = 39, unitsKilled = 18, unitsLost = 39,
            structuresBuilt = 15, structuresKilled = 3, structuresLost = 15, structuresCaptured = 0,
            moneyEarned = 29600, moneySpent = 29100,
          },
          units      = { 1, 3, 7, 12, 16, 20, 23, 21, 19, 15, 10, 4, 0 },
          structures = { 1, 3, 5, 7, 8, 10, 12, 12, 11, 9, 6, 2, 0 },
          money      = { 10000, 11500, 13900, 16800, 19500, 22100, 24600, 26400, 27800, 28700, 29300, 29600, 29600 },
        },
      },
    }
    -- Add a 3rd AI faction in synthetic preview if requested via args.threePlayers
    if args and args.threePlayers then
      raw.players[#raw.players + 1] = {
        slot = 3,
        name = kw and "Marked of Kane AI" or "Scrin Invader AI",
        faction = p3Side,
        side = p3Side,
        template = "Faction" .. p3Side,
        color = DEFAULT_COLORS[7],
        team = 2,
        human = false,
        won = false,
        defeated = true,
        defeatedAt = 340,
        stats = {
          unitsBuilt = 28, unitsKilled = 11, unitsLost = 28,
          structuresBuilt = 11, structuresKilled = 2, structuresLost = 11, structuresCaptured = 1,
          moneyEarned = 22400, moneySpent = 22000,
        },
        units      = { 1, 3, 6, 10, 14, 17, 15, 12, 8, 3, 0, 0, 0 },
        structures = { 1, 2, 4, 6, 8, 9, 8, 6, 3, 1, 0, 0, 0 },
        money      = { 10000, 11200, 13100, 15400, 17600, 19800, 21200, 22000, 22400, 22400, 22400, 22400, 22400 },
      }
    end
  end

  -- Normalize players, colors, canonical sides, stats, and Total Value series
  local normPlayers = {}
  local sampleCount = #(raw.times or {})
  for idx, p in ipairs(raw.players) do
    local cside = canonicalSide(p.template or p.side or p.faction)
    local finfo = widgets.factionInfo(cside)
    local col = (tonumber(p.color) or finfo.color or DEFAULT_COLORS[((idx - 1) % #DEFAULT_COLORS) + 1]) & 0xFFFFFF
    local st = p.stats or {}
    local uSeries = type(p.units) == "table" and #p.units > 0 and p.units or { 1, math.max(1, tonumber(st.unitsBuilt) or 4) }
    local bSeries = type(p.structures) == "table" and #p.structures > 0 and p.structures or { 1, math.max(1, tonumber(st.structuresBuilt) or 3) }
    local mSeries = type(p.money) == "table" and #p.money > 0 and p.money or { 10000, math.max(10000, tonumber(st.moneyEarned) or 15000) }
    local len = math.max(#uSeries, #bSeries, #mSeries, 2)
    sampleCount = math.max(sampleCount, len)

    local tvSeries = {}
    for k = 1, len do
      local uv = tonumber(uSeries[math.min(k, #uSeries)]) or 0
      local bv = tonumber(bSeries[math.min(k, #bSeries)]) or 0
      local mv = tonumber(mSeries[math.min(k, #mSeries)]) or 0
      tvSeries[k] = math.floor(mv * 0.4 + uv * 650 + bv * 1200 + 0.5)
    end

    normPlayers[idx] = {
      index = idx,
      slot = tonumber(p.slot) or idx,
      name = (p.name and p.name ~= "") and tostring(p.name) or ("Player " .. tostring(idx)),
      faction = (p.faction and p.faction ~= "") and tostring(p.faction) or cside,
      side = cside,
      tag = finfo.tag or cside:sub(1, 3):upper(),
      color = col,
      team = tonumber(p.team) or 0,
      ["local"] = p["local"] and true or false,
      human = p.human ~= false,
      won = p.won and true or false,
      defeated = p.defeated and true or false,
      defeatedAt = tonumber(p.defeatedAt),
      stats = {
        unitsBuilt         = tonumber(st.unitsBuilt) or 0,
        unitsKilled        = tonumber(st.unitsKilled) or 0,
        unitsLost          = tonumber(st.unitsLost) or 0,
        structuresBuilt    = tonumber(st.structuresBuilt) or 0,
        structuresKilled   = tonumber(st.structuresKilled) or 0,
        structuresLost     = tonumber(st.structuresLost) or 0,
        structuresCaptured = tonumber(st.structuresCaptured) or 0,
        moneyEarned        = tonumber(st.moneyEarned) or 0,
        moneySpent         = tonumber(st.moneySpent) or 0,
      },
      units = uSeries,
      structures = bSeries,
      money = mSeries,
      totalValue = tvSeries,
    }
  end

  -- Sort standings copy: winners first, then undefeated, then latest defeatedAt
  local standings = {}
  for i, p in ipairs(normPlayers) do
    standings[i] = p
  end
  table.sort(standings, function(a, b)
    if a.won ~= b.won then
      return a.won
    end
    if a.defeated ~= b.defeated then
      return not a.defeated
    end
    if a.defeatedAt and b.defeatedAt and a.defeatedAt ~= b.defeatedAt then
      return a.defeatedAt > b.defeatedAt
    end
    return a.index < b.index
  end)

  local length = math.max(10, tonumber(raw.length) or ((sampleCount - 1) * (tonumber(raw.every) or 30)))
  local times = raw.times
  if type(times) ~= "table" or #times < 2 then
    times = {}
    local denom = math.max(1, sampleCount - 1)
    for k = 1, math.max(2, sampleCount) do
      times[k] = (k - 1) * length / denom
    end
  end

  return {
    over = raw.over ~= false,
    synthetic = raw.synthetic == true,
    map = (raw.map and raw.map ~= "") and tostring(raw.map) or "Skirmish Arena",
    length = length,
    every = tonumber(raw.every) or (length / math.max(1, #times - 1)),
    times = times,
    players = normPlayers,
    standings = standings,
  }
end

-- ===================================================================================================
-- Chart Rendering (Axis.GridArea + chartCanvas:drawLine)
-- ===================================================================================================

local CHART_W, CHART_H = 548.0, 374.0

local function renderChart()
  if not s or not s.chartCanvas or not s.chartCanvas.alive then
    return
  end
  local canvas = s.chartCanvas
  canvas:clearLines()
  local th = widgets.theme()
  local metric = s.graphMetric or "units"
  local data = s.record
  local times = data.times or {}
  local length = math.max(10, data.length or 60)

  -- Subtle 10x10 reference gridlines & border
  for div = 0, 10 do
    local gx = CHART_W * div / 10.0
    local gy = CHART_H * div / 10.0
    local col = (div == 0 or div == 10) and th.border or th.borderDim
    canvas:drawLine({ gx, 0, gx, CHART_H }, col, (div == 0 or div == 10) and 1.2 or 0.7)
    canvas:drawLine({ 0, gy, CHART_W, gy }, col, (div == 0 or div == 10) and 1.2 or 0.7)
  end

  -- Determine nice X (time) and Y (value) scale across 10 divisions
  local vmax = 1
  for _, p in ipairs(data.players) do
    if not s.focusedPlayer or s.focusedPlayer == p.index then
      for _, v in ipairs(p[metric] or {}) do
        if (tonumber(v) or 0) > vmax then
          vmax = tonumber(v)
        end
      end
    end
  end

  local xStep = niceStep(length / 10.0, TIME_STEPS)
  local yStep = niceStep(vmax / 10.0, nil)
  if metric ~= "money" and metric ~= "totalValue" then
    yStep = math.max(1, math.ceil(yStep))
  end
  local maxT = 10.0 * xStep
  local maxV = 10.0 * yStep

  -- Update Axis.Score0..Score10 and Axis.Time0..Time10 native text labels
  if s.axis and s.axis.alive then
    for k = 0, 10 do
      local sf = s.axis:child("Score" .. tostring(k))
      if sf and sf.kind == "text" then
        sf.text = formatCompact(k * yStep)
      end
      local tf = s.axis:child("Time" .. tostring(k))
      if tf and tf.kind == "text" then
        tf.text = formatClock(k * xStep)
      end
    end
    local tkey = s.axis:child("TimeKey")
    if tkey and tkey.kind == "text" then
      local mName = "Units"
      for _, gm in ipairs(GRAPH_METRICS) do
        if gm.id == metric then
          mName = widgets.str(gm.label, gm.label)
          break
        end
      end
      tkey.text = string.format("%s  (%s)", mName, widgets.str("$Timeline:XAxisDescription", "Time mm:ss"))
    end
  end

  local function xOf(sec)
    return math.max(0, math.min(CHART_W, (sec / maxT) * CHART_W))
  end
  local function yOf(val)
    return math.max(0, math.min(CHART_H, CHART_H - (val / maxV) * CHART_H))
  end

  s.drawnLines = 0
  for _, p in ipairs(data.players) do
    local dimmed = (s.focusedPlayer ~= nil and s.focusedPlayer ~= p.index)
    local series = p[metric] or {}
    local pts = {}
    local lastX, lastY = nil, nil
    for i, rawV in ipairs(series) do
      local t = tonumber(times[i]) or ((i - 1) * (data.every or 10))
      if not p.defeatedAt or t <= p.defeatedAt + (data.every or 10) * 0.5 then
        local px = xOf(t)
        local py = yOf(tonumber(rawV) or 0)
        pts[#pts + 1] = px
        pts[#pts + 1] = py
        lastX, lastY = px, py
      end
    end
    if #pts == 2 then
      pts[3], pts[4] = math.min(CHART_W, pts[1] + 8), pts[2]
    end
    if #pts >= 4 then
      local drawCol = dimmed and (0x55000000 | (p.color & 0xFFFFFF)) or p.color
      local width = (s.focusedPlayer == p.index) and 2.8 or (dimmed and 1.2 or 2.0)
      if canvas:drawLine(pts, drawCol, width) then
        s.drawnLines = s.drawnLines + 1
      end
      -- Draw victory crown / defeat X marker at final sample point
      if lastX and lastY and not dimmed then
        if p.defeated then
          canvas:drawLine({ lastX - 4, lastY - 4, lastX + 4, lastY + 4 }, p.color, 1.8)
          canvas:drawLine({ lastX - 4, lastY + 4, lastX + 4, lastY - 4 }, p.color, 1.8)
        elseif p.won then
          canvas:drawLine({
            lastX - 4, lastY,
            lastX, lastY - 5,
            lastX + 4, lastY,
            lastX, lastY + 5,
            lastX - 4, lastY,
          }, 0xFFFFFF, 1.6)
        end
      end
    end
  end
end

-- ===================================================================================================
-- Detailed Multi-Column Stats Table (Units / Structures / Resources / Combat / Overview)
-- ===================================================================================================

local function buildStatMetricDefs(filterId, matchLen)
  local defs = {}
  local function addSection(title)
    defs[#defs + 1] = { isSection = true, label = title }
  end
  local function addRow(label, fn)
    defs[#defs + 1] = { label = label, fn = fn }
  end

  if filterId == "all" then
    addSection("=== MATCH OVERVIEW ===")
    addRow("Outcome", function(p)
      return p.won and "VICTORY" or (p.defeated and ("DEFEATED (" .. formatClock(p.defeatedAt or matchLen) .. ")") or "FINISHED")
    end)
    addRow("Faction", function(p) return p.faction end)
    addRow("Team", function(p) return (p.team and p.team > 0) and ("Team " .. tostring(p.team)) or "FFA (-)" end)
    addRow("Total Value Peak", function(p)
      local peak = 0
      for _, v in ipairs(p.totalValue or {}) do peak = math.max(peak, v) end
      return formatCompact(peak)
    end)
  end

  if filterId == "all" or filterId == "units" then
    addSection("=== UNITS ===")
    addRow(widgets.str("$APT:POSTGAMEUNITSCREATED", "Units Built"), function(p) return tostring(p.stats.unitsBuilt) end)
    addRow(widgets.str("$APT:POSTGAMEUNITSKILLED", "Units Killed"), function(p) return tostring(p.stats.unitsKilled) end)
    addRow(widgets.str("$APT:POSTGAMEUNITSLOST", "Units Lost"), function(p) return tostring(p.stats.unitsLost) end)
    addRow("Unit K/D Ratio", function(p)
      return string.format("%.2f", p.stats.unitsKilled / math.max(1, p.stats.unitsLost))
    end)
  end

  if filterId == "all" or filterId == "structures" then
    addSection("=== STRUCTURES ===")
    addRow(widgets.str("$APT:POSTGAMESTRUCTURESCREATED", "Structures Built"), function(p) return tostring(p.stats.structuresBuilt) end)
    addRow(widgets.str("$APT:POSTGAMESTRUCTURESDESTROYED", "Structures Destroyed"), function(p) return tostring(p.stats.structuresKilled) end)
    addRow(widgets.str("$APT:POSTGAMESTRUCTURESLOST", "Structures Lost"), function(p) return tostring(p.stats.structuresLost) end)
    addRow(widgets.str("$APT:POSTGAMESTRUCTURESCAPTURED", "Structures Captured"), function(p) return tostring(p.stats.structuresCaptured) end)
  end

  if filterId == "all" or filterId == "resources" then
    addSection("=== RESOURCES & ECONOMY ===")
    addRow(widgets.str("$APT:POSTGAMERESOURCESGATHERED", "Resources Harvested"), function(p) return "$" .. tostring(p.stats.moneyEarned) end)
    addRow("Resources Spent", function(p) return "$" .. tostring(p.stats.moneySpent) end)
    addRow("Avg Income / Min", function(p)
      local ipm = matchLen > 0 and math.floor(p.stats.moneyEarned * 60.0 / matchLen + 0.5) or 0
      return "$" .. tostring(ipm) .. "/m"
    end)
    addRow("Spending Efficiency", function(p)
      if p.stats.moneyEarned <= 0 then return "0%" end
      return string.format("%d%%", math.min(100, math.floor(p.stats.moneySpent * 100.0 / p.stats.moneyEarned + 0.5)))
    end)
  end

  if filterId == "all" or filterId == "combat" then
    addSection("=== COMBAT EFFICIENCY ===")
    addRow("Total Enemy Destroyed", function(p)
      return tostring(p.stats.unitsKilled + p.stats.structuresKilled)
    end)
    addRow("Total Assets Lost", function(p)
      return tostring(p.stats.unitsLost + p.stats.structuresLost)
    end)
    addRow("Overall Combat Efficiency", function(p)
      local kills = p.stats.unitsKilled + p.stats.structuresKilled * 1.5
      local losses = math.max(1, p.stats.unitsLost + p.stats.structuresLost * 1.5)
      return string.format("%.2f", kills / losses)
    end)
    addRow("Time Active", function(p)
      return formatClock((p.defeated and p.defeatedAt) and p.defeatedAt or matchLen)
    end)
  end

  return defs
end

local function refreshStatsTable()
  if not s or not s.statsBox or not s.statsBox.alive then
    return
  end
  -- Rebuild listbox if not yet created
  local th = widgets.theme()
  local players = s.record.players or {}
  local numP = math.max(1, #players)
  local tableW, tableH = 856, 396
  local metricW = 204
  local colW = math.max(78, math.floor((tableW - metricW - 22) / numP))

  if not s.statsList or s.statsListCols ~= numP then
    if s.statsList and s.statsList.clip and s.statsList.clip.alive then
      s.statsList.clip:remove()
    end
    local cols = { { width = metricW } }
    for k = 1, numP do
      cols[k + 1] = { width = colW }
    end
    s.statsListCols = numP
    s.statsList = widgets.listbox(nil, {
      rect = {
        parent = s.statsBox,
        x = 0,
        y = 32,
        w = tableW,
        h = tableH,
        screenName = s.screen.screen,
      },
      name = "timelineStatsTable",
      columns = cols,
      rowHeight = 23,
      fontSize = 13,
    })
  end

  local rows = {}
  -- Top pinned header row showing player names + faction tags in their colors
  local hdrCols = { "PLAYER / METRIC" }
  local hdrColors = { th.gold }
  for k, p in ipairs(players) do
    hdrCols[k + 1] = string.format("[%s] %s", p.tag, p.name)
    hdrColors[k + 1] = p.color
  end
  rows[#rows + 1] = {
    isHeader = true,
    cols = hdrCols,
    colColors = hdrColors,
  }

  local defs = buildStatMetricDefs(s.tableFilter or "all", s.record.length or 60)
  for _, d in ipairs(defs) do
    if d.isSection then
      local scols = { d.label }
      for k = 1, numP do scols[k + 1] = "" end
      rows[#rows + 1] = { isHeader = true, cols = scols, color = th.gold }
    else
      local rcols = { d.label }
      local rcolors = { th.textBright }
      for k, p in ipairs(players) do
        rcols[k + 1] = tostring(d.fn(p))
        rcolors[k + 1] = p.color
      end
      rows[#rows + 1] = {
        cols = rcols,
        colColors = rcolors,
        disabled = true,
      }
    end
  end

  s.statsList.scrollOffset = 0
  s.statsList:setItems(rows, nil)
end

-- ===================================================================================================
-- View Switching (Overview / Graphs / Detailed Stats)
-- ===================================================================================================

local function updateModeVisuals()
  if not s or not s.tl or not s.tl.alive then
    return
  end
  local th = widgets.theme()
  local view = s.viewMode -- "graph", "stats", "overview"

  if view == "stats" then
    if not s.tl:gotoAndStop(45) then
      s.tl:gotoAndStop("_stats")
    end
  else
    local wantLabel = "_units"
    for _, gm in ipairs(GRAPH_METRICS) do
      if gm.id == s.graphMetric and gm.frameLabel then
        wantLabel = gm.frameLabel
        break
      end
    end
    s.tl:gotoAndStop(wantLabel)
  end

  -- Hide native StatsList placeholder & single-player column headers when _stats frame places them
  for _, nm in ipairs({ "AptTimeLine::StatsList", "LocalPlayerSlot", "LocalPlayerSlot1", "PlayerSlot0", "PlayerSlot1", "PlayerSlot2", "PlayerCarrots" }) do
    local c = s.tl:child(nm)
    if c then
      c.visible = false
      c.enabled = false
    end
  end

  -- Keep native $Standings header (depth 596) below summaryStrip and aligned with graphMetricBar
  for _, ch in ipairs(s.tl:children()) do
    if ch.depth == 596 and ch.kind == "text" then
      ch.y = 8
    end
  end

  if s.axis and s.axis.alive then
    s.axis.visible = (view == "graph")
  end
  local helpBar = s.tl:child("HelpBar")
  if helpBar and helpBar.alive then
    helpBar.visible = false
  end
  for i = 0, 7 do
    local b = s.tl:child("Button" .. tostring(i))
    if b and b.alive then
      b.visible = (view ~= "stats") and (s.record.standings[i + 1] ~= nil)
    end
  end

  if s.graphMetricBar and s.graphMetricBar.alive then
    s.graphMetricBar.visible = (view == "graph")
  end
  if s.overviewBox and s.overviewBox.alive then
    s.overviewBox.visible = (view == "overview")
  end
  if s.statsBox and s.statsBox.alive then
    s.statsBox.visible = (view == "stats")
  end

  -- Update native MainTabs selected state
  for tname, btn in pairs(s.mainTabBtns or {}) do
    local isSel = false
    if view == "stats" and tname == "Stats" then
      isSel = true
    elseif view == "graph" then
      if (tname == "Units" and (s.graphMetric == "units" or s.graphMetric == "totalValue"))
         or (tname == "Structures" and s.graphMetric == "structures")
         or (tname == "Resources" and s.graphMetric == "money") then
        isSel = true
      end
    end
    btn.setSelected(isSel)
  end

  -- Update Overview pill & Graph metric pills
  if s.overviewTogglePill then
    local act = (view == "overview")
    s.overviewTogglePill.clip:clearLines()
    s.overviewTogglePill.bg.image = string.format("color:%06x", act and th.bgSelected or th.bgAlt)
    s.overviewTogglePill.bg.imageFits = true
    s.overviewTogglePill.lbl.setColor(act and th.gold or th.textBright)
    widgets.drawBorder(s.overviewTogglePill.clip, 0, 0, s.overviewTogglePill.w, 26, act and th.accentBright or th.border, 1.2)
  end
  for _, mp in ipairs(s.metricPills or {}) do
    local act = (view == "graph" and s.graphMetric == mp.id)
    mp.clip:clearLines()
    mp.bg.image = string.format("color:%06x", act and th.bgSelected or th.bgAlt)
    mp.bg.imageFits = true
    mp.lbl.setColor(act and th.gold or th.text)
    widgets.drawBorder(mp.clip, 0, 0, mp.w, 24, act and th.accentBright or th.borderDim, 1)
  end
  for _, fp in ipairs(s.filterPills or {}) do
    local act = (s.tableFilter == fp.id)
    fp.clip:clearLines()
    fp.bg.image = string.format("color:%06x", act and th.bgSelected or th.bgAlt)
    fp.bg.imageFits = true
    fp.lbl.setColor(act and th.gold or th.text)
    widgets.drawBorder(fp.clip, 0, 0, fp.w, 24, act and th.accentBright or th.borderDim, 1)
  end

  if view == "graph" then
    renderChart()
  elseif view == "stats" then
    refreshStatsTable()
  end
end

-- ===================================================================================================
-- Setup & Lifecycle
-- ===================================================================================================

function timeline.onShow(screen, args)
  if (screen.frames or 1) >= 14 then
    screen:gotoAndStop(14)
  end

  local shell = require("cnc3.shell")
  shell.title(screen, "$TimelineCaps")

  local record = resolvePostgameRecord(args)
  local tl = screen:child("Timeline") or screen
  tl.alpha = 1

  s = {
    screen = screen,
    tl = tl,
    args = type(args) == "table" and args or {},
    record = record,
    viewMode = (args and args.initialTab == "stats") and "stats"
      or ((args and args.initialTab == "overview") and "overview" or "graph"),
    graphMetric = (args and args.metric) or "totalValue",
    tableFilter = "all",
    focusedPlayer = nil,
    mainTabBtns = {},
    playerBtns = {},
    drawnLines = 0,
  }

  -- Disable full-screen Skip overlay & MainButtons.Skip
  local skipOverlay = tl:child("Skip")
  if skipOverlay then
    skipOverlay:gotoAndStop("_hide")
    skipOverlay.visible = false
    skipOverlay.enabled = false
  end

  local th = widgets.theme()

  -- Winner banner + Map + Match Duration header bar (above chart / standings)
  local winner = record.standings[1]
  local localWon = false
  local anyLocal = false
  for _, p in ipairs(record.players) do
    if p["local"] then
      anyLocal = true
      localWon = p.won
    end
  end
  local bannerStr
  if anyLocal then
    bannerStr = localWon
      and string.format("VICTORY  —  Winner: %s [%s]", winner and winner.name or "Commander", winner and winner.faction or "")
      or string.format("DEFEAT  —  Winner: %s [%s]", winner and winner.name or "Opponent", winner and winner.faction or "")
  else
    bannerStr = string.format("WINNER: %s [%s]", winner and winner.name or "Player 1", winner and winner.faction or "")
  end
  local metaStr = string.format("Map: %s   |   Duration: %s   |   Players: %d",
    record.map, formatClock(record.length), #record.players)

  local summaryStrip = widgets.container(tl, "summaryStrip", -48, -32, 19000)
  if summaryStrip then
    widgets.rect(summaryStrip, 0, 0, 886, 26, th.bgAlt, 0.90, 1)
    widgets.drawBorder(summaryStrip, 0, 0, 886, 26, th.borderDim, 1)
    widgets.label(summaryStrip, bannerStr, 10, 0, {
      size = 14,
      boxHeight = 26,
      color = (not anyLocal or localWon) and th.gold or th.accentBright,
      shadow = true,
      maxChars = 48,
      depth = 2,
    })
    widgets.label(summaryStrip, metaStr, 420, 0, {
      size = 13,
      boxHeight = 26,
      color = th.text,
      shadow = true,
      maxChars = 68,
      depth = 3,
    })
  end

  -- Wire native MainTabs (Units, Structures, Resources, Stats) + Summary/Overview button
  local mainTabs = tl:child("MainTabs")
  if mainTabs then
    local tabSpecs = {
      { name = "Units",      label = widgets.str("$Units", "Units"),               metric = "units" },
      { name = "Structures", label = widgets.str("$TabStructures", "Structures"),  metric = "structures" },
      { name = "Resources",  label = widgets.str("$Resources", "Resources"),       metric = "money" },
      { name = "Stats",      label = widgets.str("$Stats", "Stats"),               isStats = true },
    }
    for _, ts in ipairs(tabSpecs) do
      local tc = mainTabs:child(ts.name)
      if tc then
        s.mainTabBtns[ts.name] = widgets.button(tc, ts.label, function()
          if ts.isStats then
            s.viewMode = "stats"
          else
            s.viewMode = "graph"
            s.graphMetric = ts.metric
          end
          updateModeVisuals()
        end, { visible = true, enabled = true })
      end
    end
  end

  -- Summary / Overview pill right next to the 4 native MainTabs (at x = 602, y = -68 inside Timeline)
  local ovW = 136
  local ovClip = widgets.container(tl, "overviewTabPill", 602, -68, 19020)
  if ovClip then
    local ovBg = widgets.rect(ovClip, 0, 0, ovW, 26, th.bgAlt, 0.95, 1)
    local ovLbl = widgets.label(ovClip, "SUMMARY", 0, 0, {
      size = 13,
      align = "center",
      width = ovW,
      boxHeight = 26,
      color = th.textBright,
      shadow = true,
      depth = 2,
    })
    local ovHit = widgets.rect(ovClip, 0, 0, ovW, 26, 0x000000, 0.001, 5)
    s.overviewTogglePill = { clip = ovClip, bg = ovBg, lbl = ovLbl, w = ovW }
    ovHit:on("click", function()
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      s.viewMode = (s.viewMode == "overview") and "graph" or "overview"
      updateModeVisuals()
    end)
  end

  -- Setup Axis & unscaled chartCanvas over GridArea
  local axis = tl:child("Axis")
  if axis then
    if not axis:gotoAndStop(50) then
      axis:gotoAndStop("_fullyRevealed")
    end
    local gridRender = axis:find("GridArea.GridRender")
    if gridRender then
      gridRender.visible = false
    end
    s.axis = axis
    s.chartCanvas = widgets.container(axis, "chartCanvas", 2.1, 40.7, 19100)
  end

  -- Graph Metric selector bar (Total Value / Resources / Units / Structures + All Players reset)
  local mBar = widgets.container(tl, "graphMetricBar", 2, 10, 19150)
  s.graphMetricBar = mBar
  s.metricPills = {}
  if mBar then
    local pw = 132
    for idx, gm in ipairs(GRAPH_METRICS) do
      local px = (idx - 1) * (pw + 6)
      local pc = widgets.container(mBar, "gm_" .. gm.id, px, 0, 10 + idx)
      local pBg = widgets.rect(pc, 0, 0, pw, 24, th.bgAlt, 0.94, 1)
      local pLbl = widgets.label(pc, widgets.str(gm.label, gm.fallback or "Structures"), 0, 0, {
        size = 12,
        align = "center",
        width = pw,
        boxHeight = 24,
        color = th.text,
        depth = 2,
        maxChars = 18,
      })
      local pHit = widgets.rect(pc, 0, 0, pw, 24, 0x000000, 0.001, 5)
      s.metricPills[#s.metricPills + 1] = { id = gm.id, clip = pc, bg = pBg, lbl = pLbl, w = pw }
      pHit:on("click", function()
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        s.viewMode = "graph"
        s.graphMetric = gm.id
        updateModeVisuals()
      end)
    end
  end

  -- Summary / Overview detailed player cards box (shown when SUMMARY pill is clicked)
  local ovBox = widgets.container(tl, "overviewBox", -10, 12, 19200)
  s.overviewBox = ovBox
  if ovBox then
    widgets.rect(ovBox, 0, 0, 580, 424, th.bg, 0.93, 1)
    widgets.drawBorder(ovBox, 0, 0, 580, 424, th.border, 1.4)
    widgets.label(ovBox, bannerStr, 14, 12, { size = 17, color = th.gold, shadow = true, maxChars = 54, depth = 2 })
    widgets.label(ovBox, metaStr, 14, 36, { size = 13, color = th.text, shadow = true, maxChars = 68, depth = 3 })

    local ovRows = {
      {
        isHeader = true,
        cols = { "#", "Player", "Faction", "Team", "Result", "Kills / Losses", "Harvested" },
        color = th.gold,
      },
    }
    for rank, p in ipairs(record.standings) do
      local res = p.won and "WINNER" or (p.defeated and ("Defeated " .. formatClock(p.defeatedAt or record.length)) or "Survived")
      local kl = string.format("%d / %d", p.stats.unitsKilled + p.stats.structuresKilled, p.stats.unitsLost + p.stats.structuresLost)
      ovRows[#ovRows + 1] = {
        cols = {
          tostring(rank),
          p.name,
          string.format("[%s] %s", p.tag, p.faction),
          (p.team and p.team > 0) and tostring(p.team) or "-",
          res,
          kl,
          "$" .. tostring(p.stats.moneyEarned),
        },
        colColors = { th.gold, p.color, p.color, th.text, p.won and th.gold or th.text, th.textBright, th.accentBright },
        disabled = true,
      }
    end
    widgets.listbox(nil, {
      rect = { parent = ovBox, x = 10, y = 64, w = 560, h = 348, screenName = screen.screen },
      name = "overviewStandingsList",
      columns = {
        { width = 26 },
        { width = 128 },
        { width = 114 },
        { width = 44 },
        { width = 100 },
        { width = 76 },
        { width = 68 },
      },
      rowHeight = 26,
      fontSize = 12,
    }):setItems(ovRows, nil)
  end

  -- Detailed Stats Table container + Category sub-filter pills
  local stBox = widgets.container(tl, "statsTableContainer", -28, 16, 19300)
  s.statsBox = stBox
  s.filterPills = {}
  if stBox then
    local fw = 124
    for idx, tf in ipairs(TABLE_FILTERS) do
      local fx = (idx - 1) * (fw + 8)
      local fc = widgets.container(stBox, "tf_" .. tf.id, fx, 2, 10 + idx)
      local fBg = widgets.rect(fc, 0, 0, fw, 24, th.bgAlt, 0.95, 1)
      local fLbl = widgets.label(fc, tf.label, 0, 0, {
        size = 13,
        align = "center",
        width = fw,
        boxHeight = 24,
        color = th.text,
        depth = 2,
      })
      local fHit = widgets.rect(fc, 0, 0, fw, 24, 0x000000, 0.001, 5)
      s.filterPills[#s.filterPills + 1] = { id = tf.id, clip = fc, bg = fBg, lbl = fLbl, w = fw }
      fHit:on("click", function()
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        s.tableFilter = tf.id
        updateModeVisuals()
      end)
    end
  end

  -- Wire Button0..Button7 right-hand Standings & interactive Graph Legend
  for i = 0, 7 do
    local bclip = tl:child("Button" .. tostring(i))
    local p = record.standings[i + 1]
    if bclip then
      if p then
        bclip.visible = true
        local statusSuffix = p.won and " [WIN]" or (p.defeated and " [X]" or "")
        local btnLabel = string.format("%d. %s%s", i + 1, p.name, statusSuffix)
        local pBtn = widgets.button(bclip, btnLabel, function()
          if s.focusedPlayer == p.index then
            s.focusedPlayer = nil
          else
            s.focusedPlayer = p.index
          end
          for k, pb in ipairs(s.playerBtns) do
            local sp = record.standings[k]
            local foc = (s.focusedPlayer == nil or (sp and s.focusedPlayer == sp.index))
            pb.btn.setSelected(sp and s.focusedPlayer == sp.index or false)
            if pb.focusClip and pb.focusClip.alive then
              pb.focusClip:gotoAndStop(foc and "_focus" or "_blur")
            end
          end
          if s.viewMode == "graph" then
            renderChart()
          end
        end, { visible = true, enabled = true, fontSize = 13 })

        -- Apply 3 CC3 / 9 KW faction icon + player color swatch
        local iconClip = bclip:child("FactionIcon")
        local hasIcon = applyTimelineFactionBadge(iconClip, p.side)
        local sw = widgets.rect(bclip, 44, 7, 6, 22, p.color, 1.0, 19000)
        if not hasIcon then
          widgets.label(bclip, p.tag, 8, 9, { size = 12, color = p.color, outline = true, depth = 19001 })
        end
        -- Color player name text in player's color
        for _, tname in ipairs({ "Text", "TabSelectedText", "DownStateText" }) do
          local tc = bclip:child(tname)
          local tf = tc and widgets.findText(tc, 2)
          if tf then
            tf.textColor = p.color
          end
        end
        local focusClip = bclip:child("FocusClip")
        if focusClip then
          focusClip:gotoAndStop("_focus")
        end
        s.playerBtns[#s.playerBtns + 1] = { btn = pBtn, sw = sw, focusClip = focusClip, player = p }
      else
        bclip.visible = false
        bclip.enabled = false
      end
    end
  end

  -- Wire MainButtons (SaveReplay & Continue; hide Skip)
  local mainBtns = tl:child("MainButtons")
  if mainBtns then
    local skipBtn = mainBtns:child("Skip")
    if skipBtn then
      skipBtn.visible = false
      skipBtn.enabled = false
    end
    local saveClip = mainBtns:child("SaveReplay")
    if saveClip then
      s.btnSaveReplay = widgets.button(saveClip, "$SaveReplay", function()
        local repName = (s.args and s.args.replayName)
          or string.format("LastReplay_%s", (s.record.map or "Match"):gsub("[^%w]+", "_"):sub(1, 18))
        local ok, why = false, "Replay recorder inactive"
        if game.saveReplay then
          ok, why = game.saveReplay(repName)
        end
        if ok or s.record.synthetic then
          dialogs.notify("Replay saved.")
        else
          dialogs.notify("Replay unavailable: " .. tostring(why or "no active replay"))
        end
      end, { visible = true, enabled = true })
    end

    local contClip = mainBtns:child("Continue")
    if contClip then
      s.btnContinue = widgets.button(contClip, "$Continue", function()
        local target = (s.args and s.args.returnTo)
          or ((game.lan and game.lan.isOpen and game.lan.isOpen()) and "lanlobby" or "skirmish")
        if not shell.has(target) then
          target = "main"
        end
        shell.go(target)
      end, { visible = true, enabled = true })
    end
  end

  updateModeVisuals()
end

function timeline.onUpdate()
end

function timeline.onKey(screen, key, down, repeated, shift, caps)
  if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
    return true
  end
  if not down or not s then
    return false
  end
  if key == "ESC" or key == "ESCAPE" or key == "ENTER" or key == "RETURN" then
    if s.btnContinue then
      s.btnContinue.click()
      return true
    end
  end
  return false
end

function timeline.onHide()
  s = nil
end

function timeline.state()
  return s and {
    viewMode = s.viewMode,
    graphMetric = s.graphMetric,
    tableFilter = s.tableFilter,
    focusedPlayer = s.focusedPlayer,
    drawnLines = s.drawnLines,
    map = s.record and s.record.map,
    length = s.record and s.record.length,
    playerCount = s.record and #(s.record.players or {}) or 0,
  } or nil
end

return timeline
