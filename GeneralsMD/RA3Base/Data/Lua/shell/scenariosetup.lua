-- shell/scenariosetup.lua -- OpenCNC: Uprising Commander's Challenge Mission Setup & Briefing
-- (fes_m_scenarioGameSetup), controller of "fes_m_scenariogamesetup".
--
-- Screen structure & behaviour (matching fes_m_scenarioGameSetup):
--   - "screenTitleMC": scenario localized title ($SCENARIO:TITLE_XX)
--   - "mapRender" (395 x 315 at 248, 136): challenge map preview TGA + "playerIcon0".."playerIcon5" positioned at
--     map start waypoints (player faction icon + AI commander portraits)
--   - Stats panel: "recordTimeDataTF", "parTimeDataTF", "unlockedUnitNameTF", "unitPreview"
--   - Faction selector ("factionController"): "sovietFaction", "alliedFaction", "japanFaction"
--   - "descriptionTextListBox" + "scrollBar": wrapped challenge briefing text ($SCENARIO:DESCRIPTION_XX)
--   - Bottom buttons: "btnBack" ($BACK -> scenariomap), "btnUnlocks" ($UNLOCKS -> scenariounlocks),
--     "btnPlay" ($PLAY -> records challenge completion, shows EngagingContent load screen, transitions to post-game)
--
-- For scripts (tests): scenariosetup.state(), scenariosetup.ui(), scenariosetup.selectFaction(side),
-- scenariosetup.unlocks(), scenariosetup.play(), scenariosetup.back().

local ui = require("ui")
local button = require("cafe.button")
local listbox = require("cafe.listbox")
local radio = require("cafe.radio")
local scrollbar = require("cafe.scrollbar")

local scenariosetup = {}

local FACTION_SPECS = {
  { side = "Soviet", holder = "sovietFaction", color = 0xEE2B2B },
  { side = "Allies", holder = "alliedFaction", color = 0x2F84FF },
  { side = "Japan", holder = "japanFaction", color = 0xFF9E1B },
}

local MAP_X, MAP_Y, MAP_W, MAP_H = 248, 136, 395, 315
local DESC_DEFAULT_W, DESC_DEFAULT_H, DESC_ENTRIES, DESC_ENTRY_H, DESC_FONT = 936, 162, 8, 20, 16

local s = nil

local function fetchText(key)
  local clean = tostring(key or ""):gsub("^%$", "")
  return ui.string(clean) or ui.string("APT:" .. clean) or clean
end

local function trimLeadingSpace(str)
  local out = tostring(str or ""):gsub("^%s+", "")
  while out:sub(1, 3) == "\227\128\128" do
    out = out:sub(4):gsub("^%s+", "")
  end
  return out
end

local function normalizeSide(raw)
  local low = tostring(raw or ""):lower()
  if low:find("allies", 1, true) or low:find("allied", 1, true) then
    return "Allies"
  elseif low:find("japan", 1, true) or low:find("empire", 1, true) or low:find("rising", 1, true) then
    return "Japan"
  end
  return "Soviet"
end

local function utf8Chars(str)
  local out = {}
  local i, len = 1, #(str or "")
  while i <= len do
    local b = str:byte(i)
    local step = (b >= 0xF0 and 4) or (b >= 0xE0 and 3) or (b >= 0xC0 and 2) or 1
    out[#out + 1] = { ch = str:sub(i, i + step - 1), cjk = (step >= 3) }
    i = i + step
  end
  return out
end

local function wrapLines(rawText, availPx, fontSize)
  local lines = {}
  local text = tostring(rawText or ""):gsub("\r\n", "\n"):gsub("\r", "\n")
  local latinW = fontSize * 0.62
  local cjkW = fontSize * 1.015
  for rawPara in (text .. "\n"):gmatch("([^\n]*)\n") do
    local para = trimLeadingSpace(rawPara)
    if para:match("^%s*$") then
      if #lines > 0 then
        lines[#lines + 1] = " "
      end
    else
      local chars = utf8Chars(para)
      local cur, curW = "", 0
      local k = 1
      while k <= #chars do
        if chars[k].cjk then
          if cur ~= "" and curW + cjkW > availPx then
            lines[#lines + 1] = (cur:gsub("%s+$", ""))
            cur, curW = chars[k].ch, cjkW
          else
            cur = cur .. chars[k].ch
            curW = curW + cjkW
          end
          k = k + 1
        elseif chars[k].ch:match("%s") then
          while k <= #chars and not chars[k].cjk and chars[k].ch:match("%s") do
            k = k + 1
          end
          if cur ~= "" and curW + fontSize * 0.32 <= availPx then
            cur = cur .. " "
            curW = curW + fontSize * 0.32
          end
        else
          local word = {}
          while k <= #chars and not chars[k].cjk and not chars[k].ch:match("%s") do
            word[#word + 1] = chars[k].ch
            k = k + 1
          end
          local wStr = table.concat(word)
          local wPx = #word * latinW
          if cur ~= "" and curW + wPx > availPx then
            lines[#lines + 1] = (cur:gsub("%s+$", ""))
            cur, curW = wStr, wPx
          else
            cur = cur .. wStr
            curW = curW + wPx
          end
        end
      end
      if cur ~= "" then
        lines[#lines + 1] = (cur:gsub("%s+$", ""))
      end
    end
  end
  if #lines == 0 then
    lines[1] = " "
  end
  return lines
end

local function playerIconImage(side)
  local cat = s and s.catalog or {}
  if side == "Allies" then
    return cat.playerIconAllies or "Scenario_Allied"
  elseif side == "Japan" then
    return cat.playerIconJapan or "Scenario_Japan"
  end
  return cat.playerIconSoviet or "Scenario_Soviet"
end

local function factionColor(side)
  for _, f in ipairs(FACTION_SPECS) do
    if f.side == side then
      return f.color
    end
  end
  return 0xFFFFFF
end

local function startCoordForPos(sc, posIndex, fallbackSlot)
  for _, sp in ipairs((sc and sc.mapStarts) or {}) do
    if sp.index == posIndex then
      return MAP_X + math.max(0.08, math.min(0.92, sp.x)) * MAP_W,
             MAP_Y + math.max(0.10, math.min(0.90, sp.y)) * MAP_H
    end
  end
  local defaults = {
    { 0.25, 0.25 }, { 0.75, 0.25 }, { 0.22, 0.72 },
    { 0.78, 0.72 }, { 0.50, 0.22 }, { 0.50, 0.78 },
  }
  local d = defaults[((fallbackSlot - 1) % #defaults) + 1]
  return MAP_X + d[1] * MAP_W, MAP_Y + d[2] * MAP_H
end

local function updateMapIcons()
  if not s or not s.scenario then
    return
  end
  local sc = s.scenario
  local entries = {
    {
      pos = sc.playerStartPosition or 1,
      image = playerIconImage(s.faction),
      color = factionColor(s.faction),
    },
  }
  for _, ei in ipairs(sc.enemies or {}) do
    if #entries < 6 then
      entries[#entries + 1] = {
        pos = ei.startPosition or (#entries + 1),
        image = (ei.portrait ~= "" and ei.portrait) or playerIconImage(ei.faction),
        color = factionColor(ei.faction),
      }
    end
  end

  for idx = 0, 5 do
    local icon = s.playerIcons[idx + 1]
    if icon and icon.alive then
      local entry = entries[idx + 1]
      if entry then
        local px, py = startCoordForPos(sc, entry.pos, idx + 1)
        icon.x, icon.y = px, py
        icon.visible = true
        local ri = icon:child("renderImage")
        if ri then
          ri.imageFits = true
          ri.image = entry.image
        end
        local frm = icon:child("frame")
        if frm then
          frm.color = entry.color
        end
      else
        icon.visible = false
      end
    end
  end
end

local function applyFaction(side)
  if not s then
    return false
  end
  local wanted = normalizeSide(side)
  local tabIdx = 1
  for i, f in ipairs(FACTION_SPECS) do
    if f.side == wanted then
      tabIdx = i
      break
    end
  end
  s.faction = FACTION_SPECS[tabIdx].side
  if s.factionGroup and s.factionRadios[tabIdx] and s.factionGroup:checked() ~= s.factionRadios[tabIdx] then
    s.factionGroup:check(s.factionRadios[tabIdx])
  end
  if game.selectScenario and s.scenario then
    game.selectScenario(s.scenario.uiName, s.faction)
  end
  updateMapIcons()
  return true
end

function scenariosetup.selectFaction(side)
  return applyFaction(side)
end

function scenariosetup.back()
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  return shell.go((s and s.from) or "scenariomap", {
    scenario = s and s.scenario and s.scenario.uiName or nil,
  })
end

function scenariosetup.unlocks()
  if not s then
    return false
  end
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  return shell.go("scenariounlocks", {
    mode = "default",
    faction = s.faction,
    from = "scenariosetup",
    scenario = s.scenario and s.scenario.uiName or nil,
  })
end

function scenariosetup.play(simSeconds)
  if not s or not s.scenario then
    return false
  end
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  local sc = s.scenario
  if game.completeScenario then
    s.postResult = game.completeScenario(sc.uiName, tonumber(simSeconds) or 0, s.faction)
  end
  s.launched = true
  if shell.has("engagingload") then
    return shell.go("engagingload", {
      simulated = true,
      mapName = sc.mapName or "",
      returnTo = "scenariopostgame",
    })
  end
  return shell.go("scenariopostgame")
end

function scenariosetup.onShow(screen, args)
  args = args or {}
  local shell = require("shell.shell")
  shell.title(screen)

  local catalog = (game.scenarioCatalog and game.scenarioCatalog()) or { scenarios = {} }
  local progress = (game.scenarioState and game.scenarioState()) or { records = {} }
  local wantUi = args.scenario or progress.selectedUiName or "Scenario_01"

  local chosenSc = (catalog.scenarios and catalog.scenarios[1]) or nil
  for _, sc in ipairs(catalog.scenarios or {}) do
    if sc.uiName == wantUi then
      chosenSc = sc
      break
    end
  end
  local chosenRec = nil
  for _, r in ipairs(progress.records or {}) do
    if chosenSc and r.uiName == chosenSc.uiName then
      chosenRec = r
      break
    end
  end

  s = {
    screen = screen,
    from = args.from or "scenariomap",
    catalog = catalog,
    progress = progress,
    scenario = chosenSc,
    record = chosenRec,
    faction = normalizeSide(args.faction or progress.preferredFaction or "Soviet"),
    factionRadios = {},
    playerIcons = {},
    buttons = {},
    launched = false,
    postResult = nil,
  }

  -- Title bar shows selected challenge title
  local titleMC = screen:child("screenTitleMC")
  if titleMC and chosenSc then
    local tTF = titleMC:child("titleTF")
    local sTF = titleMC:child("shadowTF")
    local titleStr = chosenSc.title or chosenSc.uiName
    if tTF and tTF.kind == "text" then
      tTF.text = titleStr .. "&Outline"
    end
    if sTF and sTF.kind == "text" then
      sTF.text = titleStr
    end
  end

  -- Map preview & commander icons
  s.mapRender = screen:child("mapRender")
  if s.mapRender then
    s.mapRender.imageFits = true
    s.mapRender.image = (chosenSc and chosenSc.mapPreview ~= "" and chosenSc.mapPreview) or nil
  end
  for i = 0, 5 do
    s.playerIcons[i + 1] = screen:child("playerIcon" .. tostring(i))
  end

  -- Stats & unlock unit preview
  local tfRec = screen:child("recordTimeDataTF")
  if tfRec and tfRec.kind == "text" then
    tfRec.text = (chosenRec and chosenRec.completed and chosenRec.bestTimeFormatted ~= "" and chosenRec.bestTimeFormatted)
                 or fetchText("APT:SCENARIO_NONE")
  end
  local tfPar = screen:child("parTimeDataTF")
  if tfPar and tfPar.kind == "text" then
    tfPar.text = (chosenSc and chosenSc.parTimeFormatted) or "00:00"
  end
  local tfUnit = screen:child("unlockedUnitNameTF")
  if tfUnit and tfUnit.kind == "text" then
    tfUnit.text = (chosenSc and chosenSc.unitUnlockTitle) or ""
  end
  s.unitPreview = screen:child("unitPreview")
  if s.unitPreview then
    s.unitPreview.imageFits = true
    s.unitPreview.image = (chosenSc and chosenSc.unitUnlockImage ~= "" and chosenSc.unitUnlockImage) or nil
    local done = (chosenRec and chosenRec.completed) == true
    s.unitPreview.color = done and 0xFFFFFF or 0x777777
    s.unitPreview.alpha = done and 1.0 or 0.8
  end

  -- Faction radio group
  s.factionGroup = radio.group(function(_, picked)
    for i, r in ipairs(s.factionRadios) do
      if r == picked then
        applyFaction(FACTION_SPECS[i].side)
        break
      end
    end
  end)
  for i, f in ipairs(FACTION_SPECS) do
    local holder = screen:child(f.holder)
    if holder then
      s.factionRadios[i] = s.factionGroup:add(holder)
    end
  end

  -- Briefing description listbox
  local descClip = screen:child("descriptionTextListBox")
  local barClip = screen:child("scrollBar")
  if descClip then
    local lp = descClip:params() or {}
    local rw = tonumber(lp.m_renderWidth) or DESC_DEFAULT_W
    local rh = tonumber(lp.m_renderHeight) or DESC_DEFAULT_H
    local entries = tonumber(lp.m_numEntries) or DESC_ENTRIES
    local entryH = math.max(18, math.floor(rh / math.max(1, entries)))
    local bar = scrollbar.new(barClip)
    local colW = rw - 78
    s.descList = listbox.new(descClip, {
      columns = { { width = colW, left = 4, right = 60, fontSize = DESC_FONT } },
      width = rw,
      height = rh,
      entryHeight = entryH,
      entries = entries,
      padding = 0,
      margin = tonumber(lp.m_backgroundMargin) or 2,
      background = lp.m_BgVisible ~= "false",
      alwaysShowScrollbar = true,
      highlights = false,
      selectable = false,
      scrollbar = bar,
    })
    if s.descList then
      if bar then
        bar.clip.x = descClip.x + s.descList.width - bar:width()
        bar.clip.y = descClip.y
        bar:setSize(s.descList.height)
      end
      local descText = (chosenSc and chosenSc.description) or ""
      s.descList:setColumn(1, wrapLines(descText, colW, DESC_FONT))
      s.descList:refresh()
    end
  end

  s.buttons.back = button.make(screen:child("btnBack"), "$BACK", scenariosetup.back)
  s.buttons.unlocks = button.make(screen:child("btnUnlocks"), "$UNLOCKS", scenariosetup.unlocks)
  s.buttons.play = button.make(screen:child("btnPlay"), "$PLAY", function()
    scenariosetup.play(0)
  end)

  applyFaction(s.faction)
  game.music("ChallengeMapTrack")
end

function scenariosetup.onKey(screen, key, down, repeated)
  if key == "ESC" then
    if down and not repeated then
      ui.sound("Gui_GlobalShell_BackButton")
      scenariosetup.back()
    end
    return true
  elseif key == "ENTER" or key == "NUMPADENTER" then
    if down and not repeated then
      scenariosetup.play(0)
    end
    return true
  end
  return false
end

function scenariosetup.onHide(screen)
  s = nil
end

function scenariosetup.state()
  return s and {
    scenario = s.scenario and s.scenario.uiName or nil,
    title = s.scenario and s.scenario.title or nil,
    faction = s.faction,
    parTime = s.scenario and s.scenario.parTimeFormatted or nil,
    bestTime = s.record and s.record.bestTimeFormatted or nil,
    unitTitle = s.scenario and s.scenario.unitUnlockTitle or nil,
    enemyCount = (s.scenario and s.scenario.enemies and #s.scenario.enemies) or 0,
    launched = s.launched,
  }
end

function scenariosetup.ui()
  return s and {
    screen = s.screen,
    mapRender = s.mapRender,
    playerIcons = s.playerIcons,
    unitPreview = s.unitPreview,
    factionRadios = s.factionRadios,
    descList = s.descList,
    back = s.buttons.back,
    unlocks = s.buttons.unlocks,
    play = s.buttons.play,
  }
end

return scenariosetup
