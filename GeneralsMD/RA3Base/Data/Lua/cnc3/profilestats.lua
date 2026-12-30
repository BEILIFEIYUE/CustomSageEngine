-- cnc3/profilestats.lua -- Unified C&C3: Tiberium Wars ("cc3") & Kane's Wrath ("kw") Career Stats controller.
--
-- Supports all 4 main tabs (`Campaign`, `Skirmish`, `LAN`, `Online`) + the 6 `Online` game-type sub-tabs
-- (`Unranked`, `Ranked1v1`, `Ranked2v2`, `Clan1v1`, `Clan2v2`, `Summary`), reading `game.careerStats(mode)`.
--
-- KW vs CC3 handling:
--   - CC3: Fixed 3-faction columns (`GDI`, `NOD`, `Alien`) matching static headers `$APT:GDIHd`, `$APT:NodHd`, `$APT:AliensHd`.
--   - KW : Binds the 3 dynamic faction `ComboBox`es (`comboBox1a..3a` through `comboBox1d..3d`, defaulting to
--          `GDI`, `NOD`, `Alien`) with all 9 playable KW factions, dynamically refreshing the 3 faction stat columns!

local ui = require("ui")
local widgets = require("cnc3.widgets")
local dialogs = require("cnc3.dialogs")
local shell = require("cnc3.shell")

local profilestats = {}

local MAIN_TABS = {
  { id = "campaign", index = 1, btn = "CampaignTab", frame = "_loadCampaignStats", list = "CampaignListBox",
    comboSuffix = "a", mode = "campaign", label = "$TabCampaign", fallback = "Campaign" },
  { id = "skirmish", index = 2, btn = "SkirmishTab", frame = "_loadSkirmishStats", list = "SkirmishListBox",
    comboSuffix = "b", mode = "skirmish", label = "$TabSkirmish", fallback = "Skirmish" },
  { id = "lan",      index = 3, btn = "LANTab",      frame = "_loadLANStats",      list = "LANListBox",
    comboSuffix = "c", mode = "lan",      label = "$LANTab",      fallback = "Network" },
  { id = "online",   index = 4, btn = "OnlineTab",   frame = "_loadOnlineStats",   list = nil,
    comboSuffix = "d", mode = "unranked", label = "$OnlineTab",   fallback = "Online" },
}

local ONLINE_SUBTABS = {
  { id = "unranked",  clip = "Unranked",  frame = "Unranked",  list = "UnrankedListBox",  mode = "unranked",
    keys = { "APT:Unranked" },  fallback = "Unranked" },
  { id = "ranked1v1", clip = "Ranked1v1", frame = "Ranked1v1", list = "Ranked1v1ListBox", mode = "ranked1v1",
    keys = { "APT:Ranked1v1" }, fallback = "Ranked 1v1" },
  { id = "ranked2v2", clip = "Ranked2v2", frame = "Ranked2v2", list = "Ranked2v2ListBox", mode = "ranked2v2",
    keys = { "APT:Ranked2v2" }, fallback = "Ranked 2v2" },
  { id = "clan1v1",   clip = "Clan1v1",   frame = "Clan1v1",   list = "Clan1v1ListBox",   mode = "clan1v1",
    keys = { "APT:Clan1v1" },   fallback = "Clan 1v1" },
  { id = "clan2v2",   clip = "Clan2v2",   frame = "Clan2v2",   list = "Clan2v2ListBox",   mode = "clan2v2",
    keys = { "APT:Clan2v2" },   fallback = "Clan 2v2" },
  { id = "summary",   clip = "Summary",   frame = "Summary",   list = "SummaryListBox",   mode = "summary",
    keys = { "APT:Summary" },   fallback = "Summary" },
}

local KW_CANONICAL_FACTIONS = {
  { side = "GDI",          keys = { "Side:GDI", "INI:FactionGDI", "APT:GDIHd" },                   fallback = "GDI" },
  { side = "SteelTalons",  keys = { "Side:SteelTalons", "INI:FactionSteelTalons" },                fallback = "Steel Talons" },
  { side = "ZOCOM",        keys = { "Side:ZOCOM", "INI:FactionZOCOM" },                            fallback = "ZOCOM" },
  { side = "NOD",          keys = { "Side:NOD", "INI:FactionNOD", "APT:NodHd" },                   fallback = "Nod" },
  { side = "BlackHand",    keys = { "Side:BlackHand", "INI:FactionBlackHand" },                    fallback = "Black Hand" },
  { side = "MarkedOfKane", keys = { "Side:MarkedOfKane", "INI:FactionMarkedOfKane" },              fallback = "Marked of Kane" },
  { side = "Alien",        keys = { "Side:Alien", "INI:FactionAlien", "APT:AliensHd" },            fallback = "Scrin" },
  { side = "Reaper17",     keys = { "Side:Reaper17", "INI:FactionReaper17" },                      fallback = "Reaper-17" },
  { side = "Traveler59",   keys = { "Side:Traveler59", "INI:FactionTraveler59" },                  fallback = "Traveler-59" },
}

-- 5 columns aligned with `$APT:StatHd` (x=31.5), the 3 faction headers/combos (x=319, 469, 620), and `$APT:OverallHd` (x=772)
local TABLE_COLUMNS = {
  { width = 288 },
  { width = 150 },
  { width = 150 },
  { width = 150 },
  { width = 140 },
}

local s = nil

local function tr(candidates, fallback)
  if type(candidates) == "string" then
    return widgets.str(candidates, fallback)
  end
  for _, k in ipairs(candidates or {}) do
    local clean = k:gsub("^%$", "")
    local got = ui.string(clean)
    if got and got ~= "" then
      return (got:gsub("[\r\n]+$", ""))
    end
  end
  if candidates and candidates[1] then
    return widgets.str(candidates[1], fallback)
  end
  return fallback or ""
end

local function normalizeSideKey(raw)
  local low = string.lower(tostring(raw or "")):gsub("^faction", "")
  if low:find("steeltalon", 1, true) or low:find("steel_talon", 1, true) then
    return "SteelTalons"
  elseif low:find("zocom", 1, true) then
    return "ZOCOM"
  elseif low:find("blackhand", 1, true) or low:find("black_hand", 1, true) then
    return "BlackHand"
  elseif low:find("markedofkane", 1, true) or low:find("marked_of_kane", 1, true) or low == "mok" then
    return "MarkedOfKane"
  elseif low:find("reaper", 1, true) then
    return "Reaper17"
  elseif low:find("traveler", 1, true) then
    return "Traveler59"
  elseif low:find("gdi", 1, true) then
    return "GDI"
  elseif low:find("nod", 1, true) then
    return "NOD"
  elseif low:find("alien", 1, true) or low:find("scrin", 1, true) then
    return "Alien"
  end
  return nil
end

local function buildKwFactionsList()
  local out = {}
  local seen = {}
  if game.factions then
    for _, f in ipairs(game.factions() or {}) do
      if (f.template or -1) >= 0 then
        local sk = normalizeSideKey(f.side or f.name)
        if sk and not seen[sk] then
          seen[sk] = true
          local label = (f.label and f.label ~= "") and f.label or sk
          out[#out + 1] = {
            side = sk,
            label = label,
            value = sk,
            color = widgets.factionInfo(sk).color,
          }
        end
      end
    end
  end
  for _, cf in ipairs(KW_CANONICAL_FACTIONS) do
    if not seen[cf.side] then
      seen[cf.side] = true
      out[#out + 1] = {
        side = cf.side,
        label = tr(cf.keys, cf.fallback),
        value = cf.side,
        color = widgets.factionInfo(cf.side).color,
      }
    end
  end
  return out
end

local function findFactionIndex(list, wantSide, fallbackIdx)
  for i, item in ipairs(list or {}) do
    if string.lower(item.side) == string.lower(wantSide) then
      return i
    end
  end
  return math.min(fallbackIdx or 1, math.max(1, #(list or {})))
end

local function localizeStaticTexts(clip, overrides, maxDepth)
  if not clip or not clip.alive then
    return
  end
  local limit = maxDepth or 5
  if clip.kind == "text" then
    local raw = (clip.text or ""):gsub("[\r\n]+$", "")
    if overrides and overrides[raw] ~= nil then
      clip.text = overrides[raw]
    elseif raw:sub(1, 1) == "$" then
      clip.text = widgets.str(raw)
    end
    return
  end
  if limit <= 0 or clip.kind ~= "movieclip" then
    return
  end
  if (clip.frames or 1) == 2 and clip.playing then
    clip:gotoAndStop(1)
  end
  for _, ch in ipairs(clip:children()) do
    localizeStaticTexts(ch, overrides, limit - 1)
  end
end

local function cleanupTabWidgets()
  if not s then
    return
  end
  widgets.resetScreenState("profilestats")
  for _, c in ipairs(s.dynamicClips or {}) do
    if c and c.alive then
      c:remove()
    end
  end
  s.dynamicClips = {}
  s.list = nil
  s.combos = {}
end

local function cleanupOnlineListOnly()
  if not s then
    return
  end
  if s.list and s.list.clip and s.list.clip.alive then
    s.list.clip:remove()
  end
  s.list = nil
end

local function activeColumnSides()
  if not s then
    return "GDI", "NOD", "Alien"
  end
  if not s.useDynamicCombos then
    return "GDI", "NOD", "Alien"
  end
  local f1 = s.factions[s.selectedFactions[1]]
  local f2 = s.factions[s.selectedFactions[2]]
  local f3 = s.factions[s.selectedFactions[3]]
  return (f1 and f1.side or "GDI"), (f2 and f2.side or "NOD"), (f3 and f3.side or "Alien")
end

local function sideValueOfRow(row, sideKey)
  if row.sides and row.sides[sideKey] ~= nil then
    return tostring(row.sides[sideKey])
  end
  if sideKey == "GDI" and row.allies ~= nil then
    return tostring(row.allies)
  elseif sideKey == "NOD" and row.soviet ~= nil then
    return tostring(row.soviet)
  elseif sideKey == "Alien" and row.japan ~= nil then
    return tostring(row.japan)
  end
  return "0"
end

local function refreshStatsTable()
  if not s or not s.list then
    return
  end
  local mode = (s.activeTab == "online") and s.onlineMode or s.activeTabSpec.mode
  local rawRows = (game.careerStats and game.careerStats(mode)) or {}
  s.rows = rawRows
  local side1, side2, side3 = activeColumnSides()
  local th = widgets.theme()

  local items = {}
  for i, r in ipairs(rawRows) do
    local statLabel = (r.label and r.label ~= "") and r.label or widgets.str(r.labelKey or "", "")
    if statLabel:find("^[A-Z0-9]+:[A-Z0-9_]+$") then
      local after = statLabel:match(":(.+)$") or statLabel
      statLabel = after:lower():gsub("_", " "):gsub("(%a)([%w']*)", function(a, b)
        return a:upper() .. b
      end)
    end
    local overall = tostring(r.summary or r.value or "0")
    items[i] = {
      cols = {
        statLabel,
        sideValueOfRow(r, side1),
        sideValueOfRow(r, side2),
        sideValueOfRow(r, side3),
        overall,
      },
      colColors = {
        th.textBright,
        th.text,
        th.text,
        th.text,
        th.gold,
      },
    }
  end
  s.list:setItems(items, nil)
end

local function mountStatsListBox(holder)
  if not holder or not holder.alive then
    return nil
  end
  local lb = widgets.listbox(holder, {
    rowHeight = 22,
    fontSize = 13,
    columns = TABLE_COLUMNS,
  })
  if lb and lb.clip then
    table.insert(s.dynamicClips, lb.clip)
  end
  return lb
end

local function applyOnlineSubTab(subId)
  if not s or s.activeTab ~= "online" or not s.statsFrame or not s.statsFrame.alive then
    return false
  end
  local radioClip = s.statsFrame:child("RadioButtons")
  if not radioClip or not radioClip.alive then
    return false
  end
  local target = nil
  for _, st in ipairs(ONLINE_SUBTABS) do
    if st.id == string.lower(tostring(subId or "")) then
      target = st
      break
    end
  end
  target = target or ONLINE_SUBTABS[1]

  s.onlineMode = target.mode
  cleanupOnlineListOnly()
  radioClip:gotoAndStop(target.frame)

  for id, btn in pairs(s.onlineButtons or {}) do
    btn.setSelected(id == target.id)
  end

  local listHolder = radioClip:child(target.list)
  s.list = mountStatsListBox(listHolder)
  refreshStatsTable()
  return true
end

local function mountFactionCombosIfPresent(suffix)
  s.combos = {}
  local h1 = s.statsFrame:child("comboBox1" .. suffix)
  local h2 = s.statsFrame:child("comboBox2" .. suffix)
  local h3 = s.statsFrame:child("comboBox3" .. suffix)
  if not (widgets.isKW() and h1 and h1.alive) then
    s.useDynamicCombos = false
    if h1 then h1.visible = false end
    if h2 then h2.visible = false end
    if h3 then h3.visible = false end
    return
  end

  s.useDynamicCombos = true
  local holders = { h1, h2, h3 }
  for col = 1, 3 do
    local holder = holders[col]
    if holder and holder.alive then
      local cb = widgets.combobox(holder, s.factions, s.selectedFactions[col], function(newIdx)
        if not s then
          return
        end
        s.selectedFactions[col] = newIdx
        refreshStatsTable()
      end, { maxVisible = 9, popupWidth = 166 })
      if cb then
        s.combos[col] = cb
        table.insert(s.dynamicClips, cb.clip)
      end
    end
  end
end

local function wireMainTabBar()
  if not s or not s.statsFrame or not s.statsFrame.alive then
    return
  end
  local tabBar = nil
  for _, ch in ipairs(s.statsFrame:children()) do
    if ch.kind == "movieclip" and ch:child("CampaignTab") then
      tabBar = ch
      break
    end
  end
  if not tabBar or not tabBar.alive then
    return
  end
  if (tabBar.frames or 1) > 1 then
    tabBar:gotoAndStop(1)
  end
  s.tabButtons = {}
  for _, t in ipairs(MAIN_TABS) do
    local bc = tabBar:child(t.btn)
    if bc and bc.alive then
      s.tabButtons[t.id] = widgets.button(bc, tr({ t.label }, t.fallback), function()
        profilestats.selectTab(t.id)
      end, { selected = (s.activeTab == t.id) })
    end
  end
end

function profilestats.selectTab(tabOrIndex)
  if not s or not s.statsFrame or not s.statsFrame.alive then
    return false
  end

  -- Support Online sub-tab names directly (`"unranked"`, `"ranked1v1"`, ..., `"summary"`)
  if type(tabOrIndex) == "string" then
    local low = string.lower(tabOrIndex)
    for _, ost in ipairs(ONLINE_SUBTABS) do
      if ost.id == low then
        if s.activeTab ~= "online" then
          s.onlineMode = ost.mode
          return profilestats.selectTab("online")
        end
        return applyOnlineSubTab(ost.id)
      end
    end
  end

  local spec = nil
  if type(tabOrIndex) == "number" then
    spec = MAIN_TABS[tabOrIndex]
  else
    local q = string.lower(tostring(tabOrIndex or ""))
    for _, t in ipairs(MAIN_TABS) do
      if t.id == q or string.lower(t.btn) == q or string.lower(t.frame) == q then
        spec = t
        break
      end
    end
  end
  spec = spec or MAIN_TABS[1]

  cleanupTabWidgets()
  s.activeTab = spec.id
  s.activeTabSpec = spec

  s.statsFrame:gotoAndStop(spec.frame)
  wireMainTabBar()
  localizeStaticTexts(s.statsFrame, {
    ["Current\rRank"] = tr({ "APT:CurrentRank" }, "Rank 1"),
    ["Next\rRank"]    = tr({ "APT:NextRank" },    "Rank 2"),
  })

  mountFactionCombosIfPresent(spec.comboSuffix)

  if spec.id == "online" then
    s.onlineButtons = {}
    local radioClip = s.statsFrame:child("RadioButtons")
    if radioClip and radioClip.alive then
      for _, ost in ipairs(ONLINE_SUBTABS) do
        local bc = radioClip:child(ost.clip)
        if bc and bc.alive then
          local selOver = bc:child("SelectedOverState")
          if selOver then
            selOver.visible = false
          end
          for _, iconStateName in ipairs({ "SelectedUpState", "OverState", "UpState" }) do
            local ic = bc:child(iconStateName)
            if ic and ic.kind == "movieclip" then
              ic:gotoAndStop(ost.frame)
            end
          end
          s.onlineButtons[ost.id] = widgets.button(bc, tr(ost.keys, ost.fallback), function()
            applyOnlineSubTab(ost.id)
          end)
        end
      end
      applyOnlineSubTab(s.onlineMode or "unranked")
    end
  else
    s.list = mountStatsListBox(s.statsFrame:child(spec.list))
    refreshStatsTable()
  end

  return true
end

function profilestats.selectOnlineMode(mode)
  return applyOnlineSubTab(mode)
end

function profilestats.selectFactionColumn(colIdx, sideOrIndex)
  if not s or not s.useDynamicCombos or colIdx < 1 or colIdx > 3 then
    return false
  end
  local idx = nil
  if type(sideOrIndex) == "number" then
    idx = sideOrIndex
  else
    local norm = normalizeSideKey(sideOrIndex) or tostring(sideOrIndex or "")
    idx = findFactionIndex(s.factions, norm, nil)
  end
  if not idx or not s.factions[idx] then
    return false
  end
  s.selectedFactions[colIdx] = idx
  if s.combos[colIdx] then
    s.combos[colIdx]:select(idx)
  end
  refreshStatsTable()
  return true
end

function profilestats.onShow(screen, args)
  args = args or {}
  screen:gotoAndStop(2) -- `_skipInit` (removes authoring `temp` clip)

  -- Hide authoring `AptZombieClass` debug text clip placed off-stage at root depth 745
  for _, ch in ipairs(screen:children()) do
    if ch.name == "" and ch.kind == "movieclip" and ch.depth ~= 1 then
      ch.visible = false
    end
  end

  shell.title(screen, "$ProfileStats")

  local psClip = screen:child("ProfileStats") or screen
  local statsFrame = psClip:child("StatsFrame")
  local profileName = (game.currentProfile and game.currentProfile()) or "Player"
  local factions = buildKwFactionsList()

  s = {
    screen = screen,
    args = args,
    psClip = psClip,
    statsFrame = statsFrame,
    profile = profileName,
    factions = factions,
    selectedFactions = {
      findFactionIndex(factions, "GDI", 1),
      findFactionIndex(factions, "NOD", 4),
      findFactionIndex(factions, "Alien", 7),
    },
    useDynamicCombos = widgets.isKW(),
    activeTab = nil,
    activeTabSpec = nil,
    onlineMode = args.onlineMode or "unranked",
    tabButtons = {},
    onlineButtons = {},
    combos = {},
    dynamicClips = {},
    list = nil,
    rows = {},
  }

  -- Active Commander Profile header badge above the stats tabs row
  if statsFrame and statsFrame.alive then
    local th = widgets.theme()
    local hdrText = widgets.formatCommander(profileName, { "APT:CommanderProfileName", "APT:WelcomeCommanderName" }, "Commander:")
    s.profileHeader = widgets.label(statsFrame, hdrText, 648, -68, {
      size = 14,
      width = 280,
      color = th.gold,
      name = "cnc3_profile_header",
      depth = 61000,
    })
  end

  local mainBtns = psClip:child("MainButtons")
  local backClip = mainBtns and mainBtns:child("Back")
  if backClip and backClip.alive then
    s.btnBack = widgets.button(backClip, "$Back", function()
      shell.back(args.from or "main", args.fromArgs)
    end)
  end

  profilestats.selectTab(args.tab or "campaign")
end

function profilestats.onHide()
  cleanupTabWidgets()
  if s and s.profileHeader then
    s.profileHeader.remove()
  end
  s = nil
end

function profilestats.onKey(screen, key, down, repeated, shift, caps)
  if not s then
    return false
  end
  if dialogs.isOpen() then
    return false
  end
  if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
    return true
  end
  if down and not repeated and (key == "ESC" or key == "ESCAPE") then
    widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
    shell.back((s and s.args and s.args.from) or "main", s and s.args and s.args.fromArgs)
    return true
  end
  return false
end

function profilestats.state()
  local c1, c2, c3 = activeColumnSides()
  return s and {
    profile = s.profile,
    tab = s.activeTab,
    onlineMode = s.onlineMode,
    isKW = widgets.isKW(),
    useDynamicCombos = s.useDynamicCombos,
    columns = { c1, c2, c3 },
    rowCount = #(s.rows or {}),
  } or nil
end

return profilestats
