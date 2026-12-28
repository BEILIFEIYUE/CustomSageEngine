-- cnc3/skirmish.lua -- Unified Kane's Wrath ("kw") & C&C3: Tiberium Wars ("cc3") Skirmish controller.
--
-- Drives `skirmish.manifest` -> `OpenPlay:loadMovie("skirmishopenplay")` -> `MpGameSetup_Matrix` (8 player slots
-- `~0`..`~7` with Player/Difficulty, Faction, AI Personality, Team, Color swatch, and Handicap comboboxes) +
-- `MpGameSetup_Settings` (Map tab with sortable MapList, `file:<map.preview>` thumbnail, and clickable 1..N start
-- spots; Rules tab with Starting Cash, Game Speed slider, Random Crates checkbox, and Defaults reset), plus a
-- top-right Map Details / Custom Map / Reset panel and persistent `game.skirmishSaved()` / `game.saveSkirmish()`.

local ui = require("ui")
local widgets = require("cnc3.widgets")
local dialogs = require("cnc3.dialogs")
local shell = require("cnc3.shell")

local skirmish = {}

local SLOTS = 8
local DEFAULT_SPEED = 30

local AI_STATES = { "open", "easy", "medium", "hard", "brutal", "closed" }
local STATE_KEYS = {
  open   = { key = "GUI:Open",     fallback = "Open" },
  easy   = { key = "GUI:EasyAI",   fallback = "Easy AI" },
  medium = { key = "GUI:MediumAI", fallback = "Medium AI" },
  hard   = { key = "GUI:HardAI",   fallback = "Hard AI" },
  brutal = { key = "GUI:BrutalAI", fallback = "Brutal AI" },
  closed = { key = "GUI:Closed",   fallback = "Closed" },
}

local s = nil
local setup = nil
local mapsCache = nil

-- --- APT hierarchy & unscaled coordinate helpers ---------------------------------------------------

local function childAtDepth(parent, depth)
  if not parent or not parent.alive then
    return nil
  end
  for _, ch in ipairs(parent:children()) do
    if ch.depth == depth then
      return ch
    end
  end
  return nil
end

local function findChild(parent, name, fallbackDepth)
  if not parent or not parent.alive then
    return nil
  end
  if name and name ~= "" then
    local c = parent:child(name)
    if c then
      return c
    end
  end
  if fallbackDepth ~= nil then
    return childAtDepth(parent, fallbackDepth)
  end
  return nil
end

local function findDescendant(root, targetName, maxDepth)
  if not root or not root.alive or (maxDepth or 5) <= 0 then
    return nil
  end
  local direct = root:child(targetName)
  if direct then
    return direct
  end
  for _, ch in ipairs(root:children()) do
    if ch.kind == "movieclip" then
      local found = findDescendant(ch, targetName, (maxDepth or 5) - 1)
      if found then
        return found
      end
    end
  end
  return nil
end

local function hideClip(clip)
  if clip and clip.alive then
    clip.visible = false
    clip.enabled = false
  end
end

local function hideZombies(root)
  if not root or not root.alive then
    return
  end
  for _, ch in ipairs(root:children()) do
    if ch.kind == "movieclip" then
      local tf = widgets.findText(ch, 2)
      if tf and tf.text and tf.text:find("AptZombieClass", 1, true) then
        hideClip(ch)
      end
    end
  end
end

-- Measure `holder` in 1024x768 stage pixels relative to `targetParent` (which has scale 1,1)
-- so non-uniformly scaled APT wrapper clips (like MapsTab_Assorted.<d27>) never distort fonts.
local function gadgetRectIn(holder, targetParent, defaultW, defaultH)
  if not holder or not holder.alive then
    return nil
  end
  local hp = holder.parent
  if not hp or not hp.alive then
    return nil
  end
  local parent = (targetParent and targetParent.alive) and targetParent or hp
  local lx0, ly0, lx1, ly1 = holder:localBounds()
  local sx0, sy0, sx1, sy1
  if lx0 and lx1 and math.abs(lx1 - lx0) > 2 and math.abs(ly1 - ly0) > 2 then
    sx0, sy0 = widgets.toStage(hp, lx0, ly0)
    sx1, sy1 = widgets.toStage(hp, lx1, ly1)
  else
    sx0, sy0 = widgets.toStage(holder, 0, 0)
    sx1, sy1 = widgets.toStage(holder, defaultW or 154, defaultH or 26)
  end
  local px0, py0 = widgets.toStage(parent, 0, 0)
  holder.visible = false
  holder.enabled = false
  return {
    parent = parent,
    x = math.min(sx0, sx1) - px0,
    y = math.min(sy0, sy1) - py0,
    w = math.max(8, math.abs(sx1 - sx0)),
    h = math.max(8, math.abs(sy1 - sy0)),
    screenName = holder.screen,
  }
end

local function wrapLines(text, maxChars, maxLines)
  local out = {}
  local raw = tostring(text or ""):gsub("\r\n", "\n"):gsub("\r", "\n")
  for para in (raw .. "\n"):gmatch("([^\n]*)\n") do
    local line = ""
    for word in para:gmatch("%S+") do
      if line == "" then
        line = word
      elseif #line + 1 + #word <= maxChars then
        line = line .. " " .. word
      else
        out[#out + 1] = line
        if maxLines and #out >= maxLines then
          return out
        end
        line = word
      end
    end
    if line ~= "" or #out == 0 then
      out[#out + 1] = line
      if maxLines and #out >= maxLines then
        return out
      end
    end
  end
  return out
end

-- --- Skirmish model & persistence ------------------------------------------------------------------

local function isOccupied(slot)
  return slot and slot.state ~= "closed" and slot.state ~= "open"
end

local function isAIState(st)
  return st == "easy" or st == "medium" or st == "hard" or st == "brutal"
end

local function isPlaying(slot)
  return isOccupied(slot) and slot.faction ~= -2
end

local function newSlot(st)
  return {
    state = st or "closed",
    faction = -1,
    color = -1,
    team = 0,
    position = -1,
    personality = "",
    handicap = 0,
  }
end

local function allMaps()
  if not mapsCache then
    mapsCache = game.maps and game.maps() or {}
  end
  return mapsCache
end

local function findMap(key)
  if not key or key == "" then
    return nil, nil
  end
  local q = string.lower(tostring(key))
  for i, m in ipairs(allMaps()) do
    if string.lower(m.file or "") == q or string.lower(m.name or "") == q then
      return m, i
    end
  end
  return nil, nil
end

local function defaultMapFile()
  local list = allMaps()
  for _, m in ipairs(list) do
    if m.official and m.players == 2 then
      return m.file
    end
  end
  return (list[1] and list[1].file) or ""
end

local function defaultSetup()
  local rules = (game.skirmishRules and game.skirmishRules()) or { money = { 10000 }, defaultMoney = 10000 }
  local d = {
    map = defaultMapFile(),
    money = rules.defaultMoney or (rules.money and rules.money[1]) or 10000,
    randomCrates = false,
    gameSpeed = DEFAULT_SPEED,
    slots = {},
  }
  for i = 1, SLOTS do
    d.slots[i] = newSlot(i == 1 and "player" or (i == 2 and "medium" or "closed"))
  end
  return d
end

local function currentMap()
  local list = allMaps()
  if setup and setup.map then
    local m = findMap(setup.map)
    if m then
      return m
    end
  end
  return list[1]
end

local function slotCapacity()
  local m = currentMap()
  local maxP = (m and m.players) or 2
  local obsBonus = (setup and setup.slots[1] and setup.slots[1].faction == -2) and 1 or 0
  return math.min(SLOTS, maxP + obsBonus)
end

local function normalizeHandicap(v)
  if type(v) ~= "number" then
    return 0
  end
  local n = math.floor(v + 0.5)
  if n > 0 then
    n = -n
  end
  if n < -95 then
    n = -95
  end
  n = -math.floor((-n) / 5 + 0.5) * 5
  if n == 0 then
    return 0
  end
  return n
end

local function factionSideMatches(ps, factionEntry)
  if not ps or not factionEntry then
    return false
  end
  local a = string.lower(tostring(ps)):gsub("^faction", "")
  local bSide = string.lower(tostring(factionEntry.side or "")):gsub("^faction", "")
  local bName = string.lower(tostring(factionEntry.name or "")):gsub("^faction", "")
  return (a ~= "" and (a == bSide or a == bName))
end

local function filteredPersonalities(factions, personalities, factionTemplate)
  local fEntry = nil
  for _, f in ipairs(factions or {}) do
    if f.template == factionTemplate then
      fEntry = f
      break
    end
  end

  local specific = {}
  local seenLabels = {}
  local universal = {}

  for _, p in ipairs(personalities or {}) do
    local sides = p.sides or {}
    if #sides == 0 then
      universal[#universal + 1] = p
    else
      local isRandomSide = false
      local matchesFaction = false
      for _, ps in ipairs(sides) do
        local clean = string.lower(tostring(ps)):gsub("^faction", "")
        if clean == "random" then
          isRandomSide = true
        end
        if fEntry and factionSideMatches(ps, fEntry) then
          matchesFaction = true
        end
      end
      if factionTemplate == -1 and isRandomSide then
        universal[#universal + 1] = p
      elseif matchesFaction then
        specific[#specific + 1] = p
        if p.label and p.label ~= "" then
          seenLabels[p.label] = true
        end
      end
    end
  end

  local out = {}
  if factionTemplate >= 0 and #specific > 0 then
    for _, p in ipairs(specific) do
      out[#out + 1] = p
    end
    for _, p in ipairs(universal) do
      if not (p.label and seenLabels[p.label]) then
        out[#out + 1] = p
      end
    end
  else
    for _, p in ipairs(universal) do
      out[#out + 1] = p
    end
  end
  return out
end

local function syncSlotPersonality(slot, factions, personalities)
  if not slot or slot.personality == "" then
    return
  end
  local allowed = filteredPersonalities(factions, personalities, slot.faction)
  for _, p in ipairs(allowed) do
    if p.name == slot.personality then
      return
    end
  end
  -- Remap across factions by matching UI label key (e.g. 1GDIOptimal -> 1NODOptimal)
  local prevLabel = nil
  for _, p in ipairs(personalities or {}) do
    if p.name == slot.personality then
      prevLabel = p.label
      break
    end
  end
  if prevLabel and prevLabel ~= "" then
    for _, p in ipairs(allowed) do
      if p.label == prevLabel then
        slot.personality = p.name
        return
      end
    end
  end
  slot.personality = ""
end

local function fitToMap(factions, personalities)
  if not setup then
    return
  end
  local m = currentMap()
  if m and setup.map ~= m.file then
    setup.map = m.file
  end
  local maxPos = (m and m.players) or 2
  local cap = slotCapacity()
  local usedColors = {}
  local usedPositions = {}

  for i = 1, SLOTS do
    local slot = setup.slots[i]
    if not slot then
      slot = newSlot(i == 1 and "player" or "closed")
      setup.slots[i] = slot
    end
    if i == 1 then
      slot.state = "player"
    elseif i > cap then
      setup.slots[i] = newSlot("closed")
      slot = setup.slots[i]
    end

    if isOccupied(slot) then
      if slot.faction == -2 and i > 1 then
        slot.faction = -1
      end
      if slot.faction == -2 then
        slot.color = -1
        slot.team = 0
        slot.position = -1
        slot.handicap = 0
      else
        if type(slot.color) ~= "number" or slot.color < -1 or usedColors[slot.color] then
          slot.color = -1
        elseif slot.color >= 0 then
          usedColors[slot.color] = true
        end
        if type(slot.position) ~= "number" or slot.position < -1 or slot.position >= maxPos or usedPositions[slot.position] then
          slot.position = -1
        elseif slot.position >= 0 then
          usedPositions[slot.position] = true
        end
        if type(slot.team) ~= "number" or slot.team < 0 or slot.team > 4 then
          slot.team = 0
        end
        slot.handicap = normalizeHandicap(slot.handicap)
      end
      if isAIState(slot.state) and factions and personalities then
        syncSlotPersonality(slot, factions, personalities)
      elseif slot.state == "player" then
        slot.personality = ""
      end
    else
      slot.faction = -1
      slot.color = -1
      slot.team = 0
      slot.position = -1
      slot.personality = ""
      slot.handicap = 0
    end
  end
end

local function loadSavedSetup()
  local saved = game.skirmishSaved and game.skirmishSaved() or nil
  if type(saved) ~= "table" or type(saved.slots) ~= "table" then
    return nil
  end
  local d = defaultSetup()
  if type(saved.map) == "string" and saved.map ~= "" then
    local m = findMap(saved.map)
    if m then
      d.map = m.file
    end
  end
  local rules = (game.skirmishRules and game.skirmishRules()) or {}
  for _, cash in ipairs(rules.money or {}) do
    if cash == saved.money then
      d.money = cash
      break
    end
  end
  if saved.randomCrates ~= nil then
    d.randomCrates = saved.randomCrates and true or false
  end

  local validTemplates = { [-1] = true, [-2] = true }
  for _, f in ipairs(game.factions and game.factions() or {}) do
    validTemplates[f.template] = true
  end
  local numColors = #(game.colors and game.colors() or {})
  local validStates = { open = true, easy = true, medium = true, hard = true, brutal = true, closed = true }

  for i = 1, SLOTS do
    local sv = saved.slots[i]
    local sl = d.slots[i]
    if type(sv) == "table" then
      if i == 1 then
        sl.state = "player"
      elseif type(sv.state) == "string" and validStates[sv.state] then
        sl.state = sv.state
      else
        sl.state = "closed"
      end
      if type(sv.faction) == "number" and validTemplates[sv.faction] and (sv.faction ~= -2 or i == 1) then
        sl.faction = sv.faction
      end
      if type(sv.color) == "number" and sv.color >= -1 and sv.color < numColors then
        sl.color = sv.color
      end
      if type(sv.team) == "number" and sv.team >= 0 and sv.team <= 4 then
        sl.team = sv.team
      end
      if type(sv.position) == "number" and sv.position >= -1 then
        sl.position = sv.position
      end
      if type(sv.personality) == "string" then
        sl.personality = sv.personality
      end
      sl.handicap = normalizeHandicap(sv.handicap or 0)
    end
  end
  return d
end

local function saveSetup()
  if setup and game.saveSkirmish then
    game.saveSkirmish(setup)
  end
end

local function cycleStartPosition(pos0)
  if not setup then
    return
  end
  local owner = nil
  for i = 1, SLOTS do
    local sl = setup.slots[i]
    if sl and isPlaying(sl) and sl.position == pos0 then
      owner = i
      break
    end
  end
  local cap = slotCapacity()
  local startIdx = owner or 0
  for i = startIdx + 1, cap do
    local sl = setup.slots[i]
    if sl and isPlaying(sl) then
      if owner then
        setup.slots[owner].position = -1
      end
      sl.position = pos0
      saveSetup()
      return
    end
  end
  if owner then
    setup.slots[owner].position = -1
    saveSetup()
  end
end

-- --- Item builders for slot comboboxes -------------------------------------------------------------

local function buildStateItems(slotIdx, cap)
  if slotIdx == 1 then
    local pname = (s and s.playerName) or "Player"
    return { { label = pname, value = "player" } }, 1, false
  end
  if slotIdx > cap then
    local closedLabel = widgets.str(STATE_KEYS.closed.key, STATE_KEYS.closed.fallback)
    return { { label = closedLabel, value = "closed" } }, 1, false
  end
  local items = {}
  local sel = 1
  local cur = setup.slots[slotIdx].state
  for idx, st in ipairs(AI_STATES) do
    local spec = STATE_KEYS[st]
    items[idx] = { label = widgets.str(spec.key, spec.fallback), value = st }
    if st == cur then
      sel = idx
    end
  end
  return items, sel, true
end

local function buildFactionItems(slotIdx, slot)
  local factions = (s and s.factions) or {}
  local items = {}
  -- Random first
  local randomLabel = widgets.str("GUI:RandomSide", "Random")
  local observerLabel = widgets.str("INI:FactionObserver", "Observer")
  for _, f in ipairs(factions) do
    if f.template == -1 and f.label and f.label ~= "" then
      randomLabel = f.label
    elseif f.template == -2 and f.label and f.label ~= "" then
      observerLabel = f.label
    end
  end
  items[#items + 1] = { label = randomLabel, value = -1, side = "Random" }
  for _, f in ipairs(factions) do
    if f.template >= 0 then
      items[#items + 1] = {
        label = (f.label and f.label ~= "") and f.label or widgets.str(f.name, f.side or f.name),
        value = f.template,
        side = f.side or f.name,
      }
    end
  end
  if slotIdx == 1 then
    items[#items + 1] = { label = observerLabel, value = -2, side = "Observer" }
  end
  local sel = 1
  for idx, it in ipairs(items) do
    if it.value == slot.faction then
      sel = idx
      break
    end
  end
  return items, sel
end

local function buildPersonalityItems(slot)
  if not isAIState(slot.state) then
    return { { label = "-", value = "" } }, 1, false
  end
  local list = filteredPersonalities(s.factions, s.personalities, slot.faction)
  local items = {
    { label = widgets.str("GUI:Random", "Random"), value = "" },
  }
  local sel = 1
  for _, p in ipairs(list) do
    items[#items + 1] = {
      label = widgets.str(p.label, p.name),
      value = p.name,
    }
    if p.name == slot.personality then
      sel = #items
    end
  end
  return items, sel, #items > 1
end

local function buildTeamItems(slot)
  local items = {
    { label = widgets.str("Team:0", "-"), value = 0 },
    { label = widgets.str("Team:1", "1"), value = 1 },
    { label = widgets.str("Team:2", "2"), value = 2 },
    { label = widgets.str("Team:3", "3"), value = 3 },
    { label = widgets.str("Team:4", "4"), value = 4 },
  }
  local sel = 1
  for idx, it in ipairs(items) do
    if it.value == slot.team then
      sel = idx
      break
    end
  end
  return items, sel
end

local function buildColorItems(slotIdx, slot)
  local taken = {}
  for i = 1, SLOTS do
    if i ~= slotIdx then
      local other = setup.slots[i]
      if isPlaying(other) and other.color >= 0 then
        taken[other.color] = true
      end
    end
  end
  local items = {
    { label = "?", value = -1 },
  }
  local sel = 1
  for idx, c in ipairs((s and s.colors) or {}) do
    local cIdx = idx - 1
    if not taken[cIdx] or slot.color == cIdx then
      items[#items + 1] = {
        label = c.label or ("Color " .. tostring(idx)),
        value = cIdx,
        color = c.color,
      }
      if slot.color == cIdx then
        sel = #items
      end
    end
  end
  return items, sel
end

local function buildHandicapItems(slot)
  local items = {}
  local sel = 1
  for step = 0, 95, 5 do
    local val = (step == 0) and 0 or -step
    local fallback = (step == 0) and "0%" or ("-" .. tostring(step) .. "%")
    items[#items + 1] = {
      label = widgets.str("GUI:Handicap" .. tostring(step), fallback),
      value = val,
    }
    if val == slot.handicap then
      sel = #items
    end
  end
  return items, sel
end

-- --- Sorted map view list --------------------------------------------------------------------------

local function sortedMaps()
  local list = {}
  for i, m in ipairs(allMaps()) do
    list[i] = m
  end
  local mode = (s and s.sortMode) or "players"
  local asc = not (s and s.sortDesc)
  table.sort(list, function(a, b)
    if mode == "name" then
      local ta, tb = string.lower(a.title or a.name or ""), string.lower(b.title or b.name or "")
      if ta ~= tb then
        if asc then return ta < tb else return ta > tb end
      end
      if (a.players or 0) ~= (b.players or 0) then
        return (a.players or 0) < (b.players or 0)
      end
      return tostring(a.file or "") < tostring(b.file or "")
    elseif mode == "official" then
      local oa, ob = (a.official and 1 or 0), (b.official and 1 or 0)
      if oa ~= ob then
        if asc then return oa > ob else return oa < ob end
      end
    end
    local pa, pb = (a.players or 0), (b.players or 0)
    if pa ~= pb then
      if asc then return pa < pb else return pa > pb end
    end
    local ta, tb = string.lower(a.title or a.name or ""), string.lower(b.title or b.name or "")
    if ta ~= tb then
      return ta < tb
    end
    return tostring(a.file or "") < tostring(b.file or "")
  end)
  return list
end

local function mapDescriptionText(m)
  if not m then
    return ""
  end
  if m.description and m.description ~= "" then
    return m.description
  end
  local kind = m.official and widgets.str("GUI:Official", "Official") or widgets.str("GUI:Custom", "Custom")
  return string.format("%s %d-player skirmish map (%s).", kind, m.players or 2, m.name or "")
end

-- --- UI Refresh & Interactive Start-Spot Markers ---------------------------------------------------

local refreshAll

local function contrastTextColor(rgb)
  if not rgb then
    return 0xFFFFFF
  end
  local r = (rgb >> 16) & 0xFF
  local g = (rgb >> 8) & 0xFF
  local b = rgb & 0xFF
  local lum = 0.299 * r + 0.587 * g + 0.114 * b
  return lum > 155 and 0x120808 or 0xFFFFFF
end

local function slotDisplayColor(slotIdx)
  local sl = setup and setup.slots[slotIdx]
  if sl and sl.color and sl.color >= 0 and s and s.colors and s.colors[sl.color + 1] then
    return s.colors[sl.color + 1].color
  end
  local th = widgets.theme()
  return (slotIdx == 1) and th.gold or th.accent
end

local function fallbackStartCoord(k, count)
  local angle = ((k - 1) / math.max(1, count)) * math.pi * 2 - math.pi * 0.75
  return 0.5 + 0.34 * math.cos(angle), 0.5 + 0.34 * math.sin(angle)
end

local function rebuildStartMarkers()
  if not s then
    return
  end
  if s.markersRoot and s.markersRoot.alive then
    s.markersRoot:remove()
  end
  s.markersRoot = nil
  s.positionButtons = {}

  if s.activeTab ~= "map" or not s.previewClip or not s.previewClip.alive then
    return
  end

  local m = currentMap()
  if not m then
    return
  end
  if m.preview and m.preview ~= "" then
    s.previewClip.image = "file:" .. m.preview
    s.previewClip.imageFits = true
  else
    s.previewClip.image = nil
  end

  -- Attach unscaled (1,1) overlay container on `s.contentRoot` aligned over `s.previewClip`
  local anchor = s.contentRoot or s.screen
  if not anchor or not anchor.alive then
    return
  end
  local hp = s.previewClip.parent
  local lx0, ly0, lx1, ly1 = s.previewClip:localBounds()
  local sx0, sy0, sx1, sy1
  if hp and lx0 and lx1 and math.abs(lx1 - lx0) > 4 then
    sx0, sy0 = widgets.toStage(hp, lx0, ly0)
    sx1, sy1 = widgets.toStage(hp, lx1, ly1)
  else
    sx0, sy0 = widgets.toStage(s.previewClip, 0, 0)
    sx1, sy1 = widgets.toStage(s.previewClip, 128, 128)
  end
  local ax0, ay0 = widgets.toStage(anchor, 0, 0)
  local px = math.min(sx0, sx1) - ax0
  local py = math.min(sy0, sy1) - ay0
  local pw = math.max(32, math.abs(sx1 - sx0))
  local ph = math.max(32, math.abs(sy1 - sy0))

  local root = widgets.container(anchor, "skirmish_start_spots", px, py)
  if not root then
    return
  end
  s.markersRoot = root

  local th = widgets.theme()
  local count = math.min(SLOTS, math.max(m.players or 2, #(m.starts or {})))
  local badgeSize = 22
  local half = math.floor(badgeSize * 0.5)

  for k = 1, count do
    local pos0 = k - 1
    local st = m.starts and m.starts[k]
    local nx, ny
    if st and type(st.x) == "number" and type(st.y) == "number" then
      nx, ny = st.x, st.y
    else
      nx, ny = fallbackStartCoord(k, count)
    end
    local cx = math.max(half + 2, math.min(pw - half - 2, math.floor(nx * pw + 0.5)))
    local cy = math.max(half + 2, math.min(ph - half - 2, math.floor(ny * ph + 0.5)))
    local bx, by = cx - half, cy - half

    local owner = nil
    for i = 1, SLOTS do
      local sl = setup.slots[i]
      if isPlaying(sl) and sl.position == pos0 then
        owner = i
        break
      end
    end

    local marker = widgets.container(root, "spot_" .. tostring(k), bx, by, 100 + k * 4)
    local fillCol = owner and slotDisplayColor(owner) or th.bg
    local fillAlpha = owner and 0.96 or 0.84
    local bg = widgets.rect(marker, 0, 0, badgeSize, badgeSize, fillCol, fillAlpha, 1)
    local txtStr = owner and tostring(owner) or "X"
    local txtCol = owner and contrastTextColor(fillCol) or th.textDim
    local lbl = widgets.label(marker, txtStr, owner and 7 or 6, 3, {
      size = 13,
      color = txtCol,
      outline = owner == nil,
      shadow = owner ~= nil,
      depth = 2,
    })
    local hit = widgets.rect(marker, 0, 0, badgeSize, badgeSize, 0x000000, 0.001, 5)

    local mState = { over = false }
    local function drawMarkerBorder()
      if not marker.alive then
        return
      end
      marker:clearLines()
      local bcol = mState.over and th.gold or (owner and 0xFFFFFF or th.border)
      widgets.drawBorder(marker, 0, 0, badgeSize, badgeSize, bcol, mState.over and 1.8 or 1.2)
      if not owner and lbl then
        lbl.setColor(mState.over and th.gold or th.textDim)
      end
      if bg and bg.alive and not owner then
        bg.alpha = mState.over and 0.95 or 0.84
      end
    end

    if hit then
      hit:on("enter", function()
        mState.over = true
        widgets.playSound("Gui_ShellButtonHover", "GuiShellButtonHover")
        drawMarkerBorder()
      end)
      hit:on("leave", function()
        mState.over = false
        drawMarkerBorder()
      end)
      hit:on("click", function()
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        cycleStartPosition(pos0)
        refreshAll()
      end)
      hit:on("rightClick", function()
        if owner and setup.slots[owner] then
          widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
          setup.slots[owner].position = -1
          saveSetup()
          refreshAll()
        end
      end)
    end

    drawMarkerBorder()
    s.positionButtons[k] = {
      clip = marker,
      owner = owner,
      position = pos0,
      click = function()
        cycleStartPosition(pos0)
        refreshAll()
      end,
    }
  end
end

local function refreshInfoPanel()
  if not s or not s.infoLabels then
    return
  end
  local m = currentMap()
  if not m then
    return
  end
  s.infoLabels.title.setText(m.title or m.name or "")
  local tag = m.official and widgets.str("GUI:Official", "Official") or widgets.str("GUI:Custom", "Custom")
  s.infoLabels.meta.setText(string.format("[%dP]  %s", m.players or 2, tag))
  local lines = wrapLines(mapDescriptionText(m), 38, #(s.infoLabels.descLines or {}))
  for idx, lineLbl in ipairs(s.infoLabels.descLines) do
    lineLbl.setText(lines[idx] or "")
  end
end

local function refreshMapList()
  if not s or not s.mapList then
    return
  end
  s.displayedMaps = sortedMaps()
  local cur = currentMap()
  local rows = {}
  local selIdx = 1
  local th = widgets.theme()
  for i, m in ipairs(s.displayedMaps) do
    local prefix = m.official and "" or "* "
    local pTag = string.format("[%dP]", m.players or 2)
    rows[i] = {
      label = string.format("%s %s%s", pTag, prefix, m.title or m.name or ""),
      cols = { prefix .. (m.title or m.name or ""), pTag },
      colColors = { nil, th.gold },
      map = m,
    }
    if cur and string.lower(m.file or "") == string.lower(cur.file or "") then
      selIdx = i
    end
  end
  s.mapList:setItems(rows, selIdx)
end

local function refreshMatrixRows()
  if not s or not s.rows then
    return
  end
  fitToMap(s.factions, s.personalities)
  local cap = slotCapacity()
  for i = 1, SLOTS do
    local row = s.rows[i]
    local slot = setup.slots[i]
    if row and slot then
      local occ = isOccupied(slot)
      local playing = isPlaying(slot)

      if row.status then
        local stItems, stSel, stEnabled = buildStateItems(i, cap)
        row.status:setItems(stItems, stSel)
        row.status:setEnabled(stEnabled)
      end

      if row.faction then
        if occ then
          local fItems, fSel = buildFactionItems(i, slot)
          row.faction:setItems(fItems, fSel)
          row.faction:setEnabled(true)
        else
          row.faction:setItems({ { label = "-", value = -1 } }, 1)
          row.faction:setEnabled(false)
        end
      end

      if row.personality then
        if occ and isAIState(slot.state) then
          local pItems, pSel, pEnabled = buildPersonalityItems(slot)
          row.personality:setItems(pItems, pSel)
          row.personality:setEnabled(pEnabled)
        else
          row.personality:setItems({ { label = "-", value = "" } }, 1)
          row.personality:setEnabled(false)
        end
      end

      if row.team then
        local tItems, tSel = buildTeamItems(slot)
        row.team:setItems(tItems, occ and tSel or 1)
        row.team:setEnabled(playing)
      end

      if row.color then
        local cItems, cSel = buildColorItems(i, slot)
        row.color:setItems(cItems, playing and cSel or 1)
        row.color:setEnabled(playing)
      end

      if row.handicap then
        local hItems, hSel = buildHandicapItems(slot)
        row.handicap:setItems(hItems, playing and hSel or 1)
        row.handicap:setEnabled(playing)
      end
    end
  end
end

local function refreshRulesControls()
  if not s or s.activeTab ~= "rules" then
    return
  end
  if s.moneyMenu then
    local sel = 1
    for i, v in ipairs(s.moneyValues or {}) do
      if v == setup.money then
        sel = i
        break
      end
    end
    s.moneyMenu:select(sel)
  end
  if s.speedSlider then
    s.speedSlider.setValue(setup.gameSpeed or DEFAULT_SPEED)
  end
  if s.speedRuleTextClip then
    local base = widgets.str("GUI:GameSpeed", "Game Speed")
    widgets.setText(s.speedRuleTextClip, string.format("%s (%d FPS)", base, setup.gameSpeed or DEFAULT_SPEED))
  end
  if s.cratesCheck then
    s.cratesCheck.setChecked(setup.randomCrates and true or false)
  end
end

refreshAll = function()
  if not s then
    return
  end
  refreshMatrixRows()
  refreshInfoPanel()
  if s.activeTab == "map" then
    refreshMapList()
    rebuildStartMarkers()
  else
    refreshRulesControls()
  end
end

-- --- CC3 Fallback Modal Map Picker (for CC3 where loadcustommap.manifest is KW-only) ---------------

local function closeMapModal()
  if s and s.mapModal and s.mapModal.alive then
    if s.moneyMenu and s.moneyMenu.close then
    s.moneyMenu:close(true)
  end
  widgets.resetScreenState("skirmish")
    s.mapModal:remove()
  end
  if s then
    s.mapModal = nil
  end
end

local function openMapModal()
  if not s or not s.screen or not s.screen.alive then
    return
  end
  closeMapModal()
  if s.moneyMenu and s.moneyMenu.close then
    s.moneyMenu:close(true)
  end
  widgets.resetScreenState("skirmish")

  local th = widgets.theme()
  local modal = widgets.container(s.screen, "skirmish_map_modal", 0, 0, 58000)
  if not modal then
    return
  end
  s.mapModal = modal

  -- Full-screen dim backdrop blocking clicks beneath
  local shade = widgets.rect(modal, 0, 0, 1024, 768, 0x000000, 0.78, 1)
  if shade then
    shade:on("press", function() end)
  end

  local px, py, pw, ph = 112, 104, 800, 560
  widgets.rect(modal, px, py, pw, ph, th.popupBg, 0.98, 2)
  widgets.rect(modal, px + 2, py + 2, pw - 4, 40, th.bgAlt, 0.98, 3)
  widgets.drawBorder(modal, px, py, pw, ph, th.borderFocus, 1.6)
  modal:drawLine({ px + 2, py + 42, px + pw - 2, py + 42 }, th.border, 1.0)

  widgets.label(modal, widgets.str("$CustomMapTitle", "SELECT MAP"), px + 20, py + 11, {
    size = 18,
    color = th.gold,
    depth = 5,
  })

  local filterMode = "all"
  local filtered = {}
  local chosenMap = currentMap()

  -- Filter buttons
  local filterBtns = {}
  local filterDefs = {
    { id = "all",      label = widgets.str("GUI:All", "All Maps") },
    { id = "official", label = widgets.str("GUI:Official", "Official") },
    { id = "custom",   label = widgets.str("GUI:Custom", "Custom") },
  }

  -- Right preview box (164x164) & details
  local prevX, prevY, prevS = px + 530, py + 92, 180
  widgets.rect(modal, prevX - 2, prevY - 2, prevS + 4, prevS + 4, th.bgAlt, 1.0, 6)
  widgets.drawBorder(modal, prevX - 2, prevY - 2, prevS + 4, prevS + 4, th.border, 1.2)
  local prevImg = widgets.rect(modal, prevX, prevY, prevS, prevS, 0x000000, 1.0, 7)

  local titleLbl = widgets.label(modal, "", px + 480, py + 286, { size = 15, color = th.gold, maxChars = 34, depth = 8 })
  local playersLbl = widgets.label(modal, "", px + 480, py + 310, { size = 13, color = th.textBright, depth = 9 })
  local descLbls = {}
  for ln = 1, 5 do
    descLbls[ln] = widgets.label(modal, "", px + 480, py + 334 + (ln - 1) * 19, {
      size = 12,
      color = th.text,
      depth = 10 + ln,
    })
  end

  local function updateModalPreview(m)
    chosenMap = m
    if not m then
      prevImg.image = "color:000000"
      titleLbl.setText(widgets.str("GUI:NoMaps", "No maps in this category"))
      playersLbl.setText("")
      for _, dl in ipairs(descLbls) do
        dl.setText("")
      end
      return
    end
    if m.preview and m.preview ~= "" then
      prevImg.image = "file:" .. m.preview
      prevImg.imageFits = true
    end
    titleLbl.setText(m.title or m.name or "")
    local kind = m.official and widgets.str("GUI:Official", "Official") or widgets.str("GUI:Custom", "Custom")
    playersLbl.setText(string.format("%s: %d  |  %s", widgets.str("$Players", "Max Players"), m.players or 2, kind))
    local wrapped = wrapLines(mapDescriptionText(m), 38, 5)
    for idx, dl in ipairs(descLbls) do
      dl.setText(wrapped[idx] or "")
    end
  end

  local function commitModalMap(m)
    if m then
      setup.map = m.file
      fitToMap(s.factions, s.personalities)
      saveSetup()
    end
    closeMapModal()
    refreshAll()
  end

  local modalList = widgets.listbox(nil, {
    rect = {
      parent = modal,
      x = px + 20,
      y = py + 90,
      w = 436,
      h = 392,
      screenName = s.screen.screen,
    },
    rowHeight = 24,
    fontSize = 13,
    columns = {
      { width = 54, left = 2 },
      { width = 290, left = 2 },
      { width = 68, left = 2 },
    },
    onSelect = function(_, row)
      if row and row.map then
        updateModalPreview(row.map)
      end
    end,
    onDoubleClick = function(_, row)
      if row and row.map then
        commitModalMap(row.map)
      end
    end,
  })

  local function rebuildModalList()
    filtered = {}
    for _, m in ipairs(allMaps()) do
      if filterMode == "all"
         or (filterMode == "official" and m.official)
         or (filterMode == "custom" and not m.official) then
        filtered[#filtered + 1] = m
      end
    end
    local rows = {}
    local sel = (#filtered > 0) and 1 or nil
    for i, m in ipairs(filtered) do
      local tag = m.official and widgets.str("GUI:Official", "Official") or widgets.str("GUI:Custom", "Custom")
      rows[i] = {
        label = string.format("[%dP]  %s", m.players or 2, m.title or m.name or ""),
        cols = { string.format("[%dP]", m.players or 2), m.title or m.name or "", tag },
        colColors = { th.gold, nil, m.official and th.textDim or th.accentBright },
        map = m,
      }
      if chosenMap and string.lower(m.file or "") == string.lower(chosenMap.file or "") then
        sel = i
      end
    end
    for _, fb in ipairs(filterBtns) do
      fb.setActive(fb.id == filterMode)
    end
    if modalList then
      modalList:setItems(rows, sel)
    end
    updateModalPreview(sel and filtered[sel] or nil)
  end

  for idx, fd in ipairs(filterDefs) do
    local bx = px + 20 + (idx - 1) * 148
    local by = py + 54
    local bw, bh = 140, 28
    local bRoot = widgets.container(modal, "mfilter_" .. fd.id, bx, by, 30 + idx)
    local bBg = widgets.rect(bRoot, 0, 0, bw, bh, th.bgAlt, 0.95, 1)
    local bLbl = widgets.label(bRoot, fd.label, 14, 6, { size = 13, color = th.text, depth = 2 })
    local bHit = widgets.rect(bRoot, 0, 0, bw, bh, 0x000000, 0.001, 4)
    local active = false
    local over = false
    local function drawTab()
      if not bRoot.alive then
        return
      end
      bRoot:clearLines()
      local col = active and th.bgSelected or (over and th.bgHover or th.bgAlt)
      bBg.image = string.format("color:%06x", col)
      bBg.imageFits = true
      widgets.drawBorder(bRoot, 0, 0, bw, bh, active and th.borderFocus or (over and th.accentBright or th.border), 1.2)
      bLbl.setColor((active or over) and th.textBright or th.text)
    end
    bHit:on("enter", function()
      over = true
      drawTab()
    end)
    bHit:on("leave", function()
      over = false
      drawTab()
    end)
    bHit:on("click", function()
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      filterMode = fd.id
      rebuildModalList()
    end)
    filterBtns[idx] = {
      id = fd.id,
      setActive = function(on)
        active = on
        drawTab()
      end,
    }
  end

  local cancelClip = modal:attach("shellbuttons:ShellButtons Small", "ModalCancel", 80)
  if cancelClip then
    cancelClip.x = px + 20
    cancelClip.y = py + ph - 58
    widgets.button(cancelClip, "$Cancel", function()
      closeMapModal()
    end)
  end

  local selectClip = modal:attach("shellbuttons:ShellButtons Small", "ModalSelect", 81)
  if selectClip then
    selectClip.x = px + pw - 200
    selectClip.y = py + ph - 58
    widgets.button(selectClip, "$Select", function()
      commitModalMap(chosenMap)
    end)
  end

  rebuildModalList()
end

-- --- MpGameSetup_Settings Tab Switching (`map` vs `rules`) -----------------------------------------

local function bindSettingsTabButtons(settings)
  if not settings or not settings.alive then
    return
  end
  local twoTabsFrame = childAtDepth(settings, 15)
  if twoTabsFrame then
    twoTabsFrame:gotoAndStop("_twoTabs")
  end
  local tabButtons = settings:child("TabButtons")
  if not tabButtons then
    return
  end
  hideClip(tabButtons:child("BroadcastTab"))

  local mapTabBtn = tabButtons:child("MapTab")
  local rulesTabBtn = tabButtons:child("RulesTab")
  local mapLabel = widgets.str("$TabMap", "Map")
  local rulesLabel = widgets.str("$TabRules", "Rules")

  if mapTabBtn then
    widgets.setText(mapTabBtn, mapLabel)
    mapTabBtn.visible = (s.activeTab ~= "map")
    local hit = mapTabBtn:child("bttn") or mapTabBtn
    hit:on("click", function()
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      skirmish.selectTab("map")
    end)
  end
  if rulesTabBtn then
    widgets.setText(rulesTabBtn, rulesLabel)
    rulesTabBtn.visible = (s.activeTab ~= "rules")
    local hit = rulesTabBtn:child("bttn") or rulesTabBtn
    hit:on("click", function()
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      skirmish.selectTab("rules")
    end)
  end

  local activeMapHdr = settings:child("TabMap")
  if activeMapHdr then
    widgets.setText(activeMapHdr, mapLabel)
  end
  local activeRulesHdr = settings:child("TabRules")
  if activeRulesHdr then
    widgets.setText(activeRulesHdr, rulesLabel)
  end
end

local function buildActiveSettingsTab()
  if not s or not s.settings or not s.settings.alive then
    return
  end
  if s.moneyMenu and s.moneyMenu.close then
    s.moneyMenu:close(true)
  end
  widgets.resetScreenState("skirmish")
  if s.markersRoot and s.markersRoot.alive then
    s.markersRoot:remove()
  end
  s.markersRoot = nil
  s.mapList = nil
  s.previewClip = nil
  s.moneyMenu = nil
  s.speedSlider = nil
  s.speedRuleTextClip = nil
  s.cratesCheck = nil
  s.defaultsBtn = nil

  local settings = s.settings

  if s.activeTab == "map" then
    settings:gotoAndStop(14) -- settled `_MapTabSelected`
    bindSettingsTabButtons(settings)

    local mapsTab = settings:child("MapsTabSelected")
    if mapsTab then
      mapsTab:gotoAndStop(10) -- settled `_host`
      local assorted = mapsTab:child("MapsTab_Assorted")
      if assorted then
        local sortNameClip = assorted:child("MapName")
        if sortNameClip then
          widgets.button(sortNameClip, widgets.str("$Name", "Map Name"), function()
            if s.sortMode == "name" then
              s.sortDesc = not s.sortDesc
            else
              s.sortMode = "name"
              s.sortDesc = false
            end
            refreshMapList()
          end)
        end
        local sortPlayersClip = assorted:child("Players")
        if sortPlayersClip then
          widgets.button(sortPlayersClip, widgets.str("$Players", "Players"), function()
            if s.sortMode == "players" then
              s.sortDesc = not s.sortDesc
            else
              s.sortMode = "players"
              s.sortDesc = false
            end
            refreshMapList()
          end)
        end
        local sortIconsClip = assorted:child("ArrowTab")
        if sortIconsClip then
          widgets.button(sortIconsClip, "", function()
            if s.sortMode == "official" then
              s.sortDesc = not s.sortDesc
            else
              s.sortMode = "official"
              s.sortDesc = false
            end
            refreshMapList()
          end, { isKick = true })
        end

        local mapListClip = findDescendant(assorted, "MapList", 3)
        if mapListClip then
          s.mapList = widgets.listbox(nil, {
            rect = gadgetRectIn(mapListClip, assorted, 342, 158),
            rowHeight = 22,
            fontSize = 13,
            columns = {
              { width = 266, left = 2 },
              { width = 52, left = 4 },
            },
            onSelect = function(_, row)
              if row and row.map then
                setup.map = row.map.file
                fitToMap(s.factions, s.personalities)
                saveSetup()
                refreshMatrixRows()
                refreshInfoPanel()
                rebuildStartMarkers()
              end
            end,
          })
        end
      end

      local picker = childAtDepth(mapsTab, 1)
      if picker then
        local promptClip = childAtDepth(picker, 5)
        if promptClip then
          widgets.setText(promptClip, widgets.str("$SelectStartPoint", "Select Start Spot"))
        end
        s.previewClip = findDescendant(picker, "CurrentMap", 3)
      end
    end

    refreshMapList()
    rebuildStartMarkers()
  else
    settings:gotoAndStop(29) -- settled `_SettingsTabSelected`
    bindSettingsTabButtons(settings)

    local resetClip = settings:child("ResetBttn")
    if resetClip then
      s.defaultsBtn = widgets.button(resetClip, "$Defaults", function()
        local rules = (game.skirmishRules and game.skirmishRules()) or { money = { 10000 }, defaultMoney = 10000 }
        setup.money = rules.defaultMoney or (rules.money and rules.money[1]) or 10000
        setup.randomCrates = false
        setup.gameSpeed = DEFAULT_SPEED
        saveSetup()
        refreshRulesControls()
      end)
    end

    local rulesContainer = childAtDepth(settings, 60)
    if rulesContainer then
      -- Hide demo overlay (`$Demo:RulesDisabled` at d=85)
      for _, ch in ipairs(rulesContainer:children()) do
        if ch.name == "" then
          hideClip(ch)
        end
      end

      -- Row 0: Starting Cash (ComboBox over rules.money)
      local row0 = rulesContainer:child("0")
      if row0 then
        row0.visible = true
        hideClip(row0:child("RuleHorzSlider"))
        hideClip(row0:child("RuleCheckBox"))
        widgets.setText(row0:child("RuleText"), widgets.str("GUI:StartingCash", "Starting Cash"))
        local cbWrap = row0:child("RuleComboBox")
        local gadget = cbWrap and cbWrap:child("Gadget")
        if gadget then
          local rules = (game.skirmishRules and game.skirmishRules()) or { money = { 10000 }, defaultMoney = 10000 }
          s.moneyValues = rules.money or { 10000 }
          local items = {}
          local sel = 1
          for idx, val in ipairs(s.moneyValues) do
            items[idx] = { label = tostring(math.floor(val)), value = val }
            if val == setup.money then
              sel = idx
            end
          end
          s.moneyMenu = widgets.combobox(nil, items, sel, function(_, val)
            setup.money = val
            saveSetup()
          end, { rect = gadgetRectIn(gadget, row0, 268, 26) })
        end
      end

      -- Row 1: Game Speed (HorzSlider)
      local row1 = rulesContainer:child("1")
      if row1 then
        row1.visible = true
        hideClip(row1:child("RuleComboBox"))
        hideClip(row1:child("RuleCheckBox"))
        local rt = row1:child("RuleText")
        s.speedRuleTextClip = rt
        local baseSpeedLbl = widgets.str("GUI:GameSpeed", "Game Speed")
        widgets.setText(rt, string.format("%s (%d FPS)", baseSpeedLbl, setup.gameSpeed or DEFAULT_SPEED))
        local slWrap = row1:child("RuleHorzSlider")
        local gadget = slWrap and slWrap:child("Gadget")
        if gadget then
          s.speedSlider = widgets.slider(nil, 15, 60, setup.gameSpeed or DEFAULT_SPEED, function(val)
            setup.gameSpeed = val
            if s.speedRuleTextClip then
              widgets.setText(s.speedRuleTextClip, string.format("%s (%d FPS)", baseSpeedLbl, val))
            end
            saveSetup()
          end, {
            rect = gadgetRectIn(gadget, row1, 268, 24),
            step = 5,
            onDrag = function(val)
              if s.speedRuleTextClip then
                widgets.setText(s.speedRuleTextClip, string.format("%s (%d FPS)", baseSpeedLbl, val))
              end
            end,
          })
        end
      end

      -- Row 2: Random Crates (CheckBox)
      local row2 = rulesContainer:child("2")
      if row2 then
        row2.visible = true
        hideClip(row2:child("RuleHorzSlider"))
        hideClip(row2:child("RuleComboBox"))
        widgets.setText(row2:child("RuleText"), widgets.str("GUI:RandomCrates", "Random Crates"))
        local chkWrap = row2:child("RuleCheckBox")
        local gadget = chkWrap and chkWrap:child("Gadget")
        if gadget then
          s.cratesCheck = widgets.checkbox(nil, setup.randomCrates, function(checked)
            setup.randomCrates = checked and true or false
            saveSetup()
          end, { rect = gadgetRectIn(gadget, row2, 26, 26) })
        end
      end

      -- Hide unused rule rows 3..5
      for idx = 3, 5 do
        hideClip(rulesContainer:child(tostring(idx)))
      end
    end

    refreshRulesControls()
  end
end

-- --- Matrix Construction (`~0`..`~7`) & Top-Right Info/Actions Panel -------------------------------

local function buildMatrix(matrix)
  if not matrix or not matrix.alive then
    return
  end
  -- Localize 6 column headers
  local hdrFrame = childAtDepth(matrix, 1)
  if hdrFrame then
    local hdrMap = {
      Player        = { "$Player",        "Player" },
      Faction       = { "$HeaderFaction", "Faction" },
      AiPersonality = { "$AiPersonality", "AI Personality" },
      Team          = { "$GUI:Team",      "Team" },
      Colors        = { "$Color",         "Color" },
      Handicap      = { "$HdrHandicap",   "Handicap" },
    }
    for hName, spec in pairs(hdrMap) do
      local hc = findDescendant(hdrFrame, hName, 3)
      if hc then
        widgets.setText(hc, widgets.str(spec[1], spec[2]))
      end
    end
  end

  local readyCol = matrix:child("ReadyColumn")
  if readyCol then
    readyCol:gotoAndStop("_noReady")
  end
  local kickCol = childAtDepth(matrix, 11) or childAtDepth(matrix, 10)
  if kickCol then
    kickCol:gotoAndStop("_show")
  end

  local playerList = matrix:child("PlayerList") or childAtDepth(matrix, 16) or childAtDepth(matrix, 123)
  s.rows = {}
  if not playerList then
    return
  end

  for i = 1, SLOTS do
    local rowClip = playerList:child("~" .. tostring(i - 1))
    if rowClip then
      hideClip(rowClip:child("ConnectionIcon"))
      local readyClip = rowClip:child("Ready")
      if readyClip then
        readyClip:gotoAndStop(9)
        hideClip(readyClip)
      end

      local row = { holder = rowClip }
      local pHolder = rowClip:child("Player")
      local fHolder = rowClip:child("PlayerTemplate")
      local aHolder = rowClip:child("AiPersonality")
      local tHolder = rowClip:child("Team")
      local cHolder = rowClip:child("Color")
      local hHolder = rowClip:child("Handicap")

      if pHolder then
        row.status = widgets.combobox(nil, {}, 1, function(_, val)
          if i > 1 then
            local prev = setup.slots[i].state
            setup.slots[i].state = val
            if val == "closed" or val == "open" then
              local stKeep = val
              setup.slots[i] = newSlot(stKeep)
            elseif not isAIState(prev) and isAIState(val) then
              setup.slots[i].personality = ""
            end
            saveSetup()
            refreshAll()
          end
        end, { rect = gadgetRectIn(pHolder, rowClip, 233, 27), maxVisible = 6 })
      end

      if fHolder then
        row.faction = widgets.combobox(nil, {}, 1, function(_, val)
          local sl = setup.slots[i]
          sl.faction = val
          if val == -2 then
            sl.color = -1
            sl.team = 0
            sl.position = -1
            sl.handicap = 0
          end
          syncSlotPersonality(sl, s.factions, s.personalities)
          fitToMap(s.factions, s.personalities)
          saveSetup()
          refreshAll()
        end, { rect = gadgetRectIn(fHolder, rowClip, 167, 27), popupWidth = 186, maxVisible = 11 })
      end

      if aHolder then
        row.personality = widgets.combobox(nil, {}, 1, function(_, val)
          setup.slots[i].personality = val or ""
          saveSetup()
          refreshMatrixRows()
        end, { rect = gadgetRectIn(aHolder, rowClip, 191, 27), maxVisible = 8 })
      end

      if tHolder then
        row.team = widgets.combobox(nil, {}, 1, function(_, val)
          setup.slots[i].team = val or 0
          saveSetup()
          refreshMatrixRows()
        end, { rect = gadgetRectIn(tHolder, rowClip, 57, 27), maxVisible = 5 })
      end

      if cHolder then
        row.color = widgets.combobox(nil, {}, 1, function(_, val)
          setup.slots[i].color = val
          saveSetup()
          refreshAll()
        end, { rect = gadgetRectIn(cHolder, rowClip, 56, 27), colorOnly = true, maxVisible = 9 })
      end

      if hHolder then
        row.handicap = widgets.combobox(nil, {}, 1, function(_, val)
          setup.slots[i].handicap = val or 0
          saveSetup()
          refreshMatrixRows()
        end, { rect = gadgetRectIn(hHolder, rowClip, 89, 27), maxVisible = 8 })
      end

      s.rows[i] = row
    end
  end
end

local function buildTopRightPanel(contentRoot)
  if not contentRoot or not contentRoot.alive then
    return
  end
  local deco = childAtDepth(contentRoot, 400)
  if deco then
    hideClip(deco:child("SkirmishSetupMovie"))
  end

  -- Stage rect of top-right frame is (623.6, 186.6, 937.7, 416.6)
  local ax0, ay0 = widgets.toStage(contentRoot, 0, 0)
  local px, py = 626 - ax0, 190 - ay0
  local panel = widgets.container(contentRoot, "skirmish_info_panel", px, py)
  if not panel then
    return
  end
  local th = widgets.theme()

  local titleLbl = widgets.label(panel, "", 14, 12, { size = 15, color = th.gold, maxChars = 34 })
  local metaLbl = widgets.label(panel, "", 14, 34, { size = 13, color = th.textBright })
  panel:drawLine({ 12, 56, 298, 56 }, th.borderDim, 1)

  local descLines = {}
  for ln = 1, 5 do
    descLines[ln] = widgets.label(panel, "", 14, 64 + (ln - 1) * 18, {
      size = 12,
      color = th.text,
    })
  end
  s.infoLabels = { title = titleLbl, meta = metaLbl, descLines = descLines }

  -- Action buttons: Select Map / Custom Map + Reset (aligned horizontally with ResetBttn)
  local selectMapClip = panel:attach("shellbuttons:ShellButtons Small", "SelectMapBtn", 50)
  if selectMapClip then
    selectMapClip.x = 6
    selectMapClip.y = 172
    selectMapClip.scaleX = 0.84
    selectMapClip.scaleY = 0.88
    s.selectMapBtn = widgets.button(selectMapClip, widgets.str("$CustomMap", "Custom Map"), function()
      saveSetup()
      if widgets.isKW() and shell.has("custommap") then
        local m = currentMap()
        shell.go("custommap", { selectedMap = m and m.file or nil })
      else
        openMapModal()
      end
    end)
  end

  local resetClip = panel:attach("shellbuttons:ShellButtons Small", "ResetAllBtn", 51)
  if resetClip then
    resetClip.x = 154
    resetClip.y = 172
    resetClip.scaleX = 0.84
    resetClip.scaleY = 0.88
    s.resetBtn = widgets.button(resetClip, "$Reset", function()
      skirmish.reset()
    end)
  end
end

-- --- Validation & Launching ------------------------------------------------------------------------

function skirmish.reset()
  local curMapFile = setup and setup.map or nil
  setup = defaultSetup()
  if curMapFile and findMap(curMapFile) then
    setup.map = curMapFile
  end
  if s then
    fitToMap(s.factions, s.personalities)
  end
  saveSetup()
  refreshAll()
  return setup
end

function skirmish.start()
  if not setup then
    setup = defaultSetup()
  end
  local m = currentMap()
  if not m then
    dialogs.alert("$Warning", widgets.str("GUI:NoMaps", "No skirmish map is available."))
    return false, "no map"
  end

  local cap = slotCapacity()
  local playingSlots = {}
  for i = 1, cap do
    local sl = setup.slots[i]
    if sl and isPlaying(sl) then
      playingSlots[#playingSlots + 1] = sl
    end
  end

  if #playingSlots < 2 then
    local msg = widgets.str("GUI:NeedMorePlayers", "At least 2 active players are required to start a skirmish match.")
    dialogs.alert("$Warning", msg)
    return false, "need at least 2 active players"
  end

  local firstTeam = playingSlots[1].team
  local hasOpponent = (firstTeam == 0)
  if not hasOpponent then
    for k = 2, #playingSlots do
      if playingSlots[k].team == 0 or playingSlots[k].team ~= firstTeam then
        hasOpponent = true
        break
      end
    end
  end
  if not hasOpponent then
    local msg = widgets.str("GUI:NeedOpposingTeams", "At least 2 opposing players or teams are required to start the match.")
    dialogs.alert("$Warning", msg)
    return false, "need opposing teams"
  end

  local launchSlots = {}
  for i = 1, cap do
    local sl = setup.slots[i]
    launchSlots[i] = {
      state = sl.state,
      faction = sl.faction,
      color = sl.color,
      team = (sl.team and sl.team > 0) and (sl.team - 1) or -1,
      position = sl.position,
      personality = sl.personality or "",
      handicap = normalizeHandicap(sl.handicap),
    }
  end

  local ok, why = game.startSkirmish({
    map = m.file,
    money = setup.money,
    randomCrates = setup.randomCrates and true or false,
    slots = launchSlots,
  })
  if ok then
    saveSetup()
  else
    dialogs.alert("$Warning", tostring(why or "Unable to start skirmish."))
  end
  return ok, why
end

-- --- Screen lifecycle ------------------------------------------------------------------------------

function skirmish.onShow(screen, args)
  mapsCache = game.maps and game.maps() or {}
  s = {
    screen = screen,
    factions = (game.factions and game.factions()) or {},
    colors = (game.colors and game.colors()) or {},
    personalities = (game.personalities and game.personalities()) or {},
    playerName = (game.currentProfile and game.currentProfile()) or "Player",
    activeTab = "map",
    sortMode = "players",
    sortDesc = false,
    rows = {},
    positionButtons = {},
  }

  if not setup then
    setup = loadSavedSetup() or defaultSetup()
  end
  if type(args) == "table" then
    if args.selectedMap and args.selectedMap ~= "" then
      local matched = findMap(args.selectedMap)
      if matched then
        setup.map = matched.file
      end
    end
    if type(args.difficulty) == "string" and isAIState(args.difficulty) and setup.slots[2] then
      if not isOccupied(setup.slots[2]) or isAIState(setup.slots[2].state) then
        setup.slots[2].state = args.difficulty
      end
    end
  end
  if not findMap(setup.map) and mapsCache[1] then
    setup.map = mapsCache[1].file
  end
  fitToMap(s.factions, s.personalities)
  saveSetup()

  -- Settle `skirmish` root timeline at stop frame (f9 -> Lua frame 10)
  screen:gotoAndStop(10)
  hideZombies(screen)
  hideClip(screen:child("Difficulty"))
  hideClip(screen:child("Strategic"))

  -- Clear ShellBackground's unused 'TITLE\r' and set SkirmishTitle.Header cleanly
  shell.title(screen, "")
  local titleClip = screen:child("SkirmishTitle")
  if titleClip then
    titleClip.alpha = 1
    widgets.setText(titleClip:child("Header") or titleClip, widgets.str("$Skirmish", "Skirmish"))
  end

  -- Load `skirmishopenplay` into `OpenPlay` if not yet loaded
  local openPlay = screen:child("OpenPlay")
  if openPlay then
    if #openPlay:children() == 0 then
      openPlay:loadMovie("skirmishopenplay")
    end
    openPlay:gotoAndStop(6) -- f5 stop frame (alpha = 1)
    hideZombies(openPlay)
    s.contentRoot = childAtDepth(openPlay, 1)
  end

  if s.contentRoot then
    local matrix = findChild(s.contentRoot, "MpPlayerMatrix", 1)
    if matrix and #matrix:children() == 0 then
      matrix:loadMovie("mpgamesetup")
    end
    s.matrix = matrix

    local settings = findChild(s.contentRoot, "MpMapAndSettings", 316)
    if settings and #settings:children() == 0 then
      settings:loadMovie("mpgamesetup")
    end
    s.settings = settings

    buildMatrix(s.matrix)
    buildTopRightPanel(s.contentRoot)
    buildActiveSettingsTab()
  end

  -- Bottom navigation bar (`lobby.Nav.MainMenu` & `lobby.Nav.StartGame`)
  local nav = screen:find("lobby.Nav")
  if nav then
    s.backBtn = widgets.button(nav:child("MainMenu"), "$MainMenu", function()
      saveSetup()
      shell.go("main")
    end)
    s.playBtn = widgets.button(nav:child("StartGame"), "$StartGame", function()
      local ok = skirmish.start()
      if ok and s and s.playBtn then
        s.playBtn.setEnabled(false)
      end
    end)
  end

  refreshAll()
end

function skirmish.onHide()
  closeMapModal()
  if s.moneyMenu and s.moneyMenu.close then
    s.moneyMenu:close(true)
  end
  widgets.resetScreenState("skirmish")
  s = nil
end

function skirmish.onKey(screen, key, down, repeated, shift, caps)
  if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
    return true
  end
  if not down then
    return false
  end
  if key == "ESC" or key == "ESCAPE" then
    if s and s.mapModal then
      closeMapModal()
      return true
    end
    saveSetup()
    shell.go("main")
    return true
  end
  return false
end

-- --- Test & external controller helpers ------------------------------------------------------------

function skirmish.selectTab(tab)
  if not s then
    return false
  end
  local t = string.lower(tostring(tab or ""))
  local target
  if t == "2" or t == "settings" or t == "_settings" or t == "rules" or t == "_rules" or t == "_settingstabselected" then
    target = "rules"
  elseif t == "1" or t == "players" or t == "_players" or t == "map" or t == "_map" or t == "_maptabselected" then
    target = "map"
  else
    return false
  end
  if s.activeTab ~= target then
    s.activeTab = target
    buildActiveSettingsTab()
  end
  refreshAll()
  return true
end

function skirmish.setMapIndex(index)
  local list = (s and s.displayedMaps) or allMaps()
  local m = list[index]
  if not m then
    return false
  end
  if not setup then
    setup = defaultSetup()
  end
  setup.map = m.file
  if s then
    fitToMap(s.factions, s.personalities)
    saveSetup()
    refreshAll()
  else
    saveSetup()
  end
  return true
end

skirmish.chooseMap = skirmish.setMapIndex

function skirmish.setup()
  if not setup then
    setup = loadSavedSetup() or defaultSetup()
  end
  return setup
end

function skirmish.maps()
  return (s and s.displayedMaps) or allMaps()
end

function skirmish.ui()
  if not s then
    return nil
  end
  return {
    activeTab = s.activeTab,
    mapList = s.mapList,
    slots = s.rows,
    positions = s.positionButtons,
    money = s.moneyMenu,
    speed = s.speedSlider,
    crates = s.cratesCheck,
    defaults = s.defaultsBtn,
    reset = s.resetBtn,
    selectMap = s.selectMapBtn,
    play = s.playBtn,
    back = s.backBtn,
    preview = s.previewClip,
  }
end

return skirmish
