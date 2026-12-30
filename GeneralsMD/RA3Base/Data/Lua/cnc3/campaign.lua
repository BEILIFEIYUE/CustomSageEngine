-- cnc3/campaign.lua -- Unified C&C3: Tiberium Wars ("cc3") & Kane's Wrath ("kw") Campaign & Mission Summary controller.
--
-- Cleanly dispatches across 3 APT screens/modes:
--   Mode A ("selectmission")  : Kane's Wrath 3-Act / 13-Mission Nod Campaign Selector (Act headers + 13 missions,
--                               Browse All toggle, 9 World Region holograms, briefing panel, Easy/Medium/Hard radios
--                               + native spinner, Play/Launch, MissionSummary/Debrief, Back)
--   Mode B ("missionselect")  : C&C3: Tiberium Wars Theater of War Selector (GDI 6 TOWs / 17 missions, Nod 6 TOWs / 17
--                               missions, Alien 1 TOW / 4 missions, Tutorial; 4-layer TowContentLoader_Maps, interactive
--                               TowButton map hotspots, PipMiniMap + GoTo Act switcher, mission selector list & PipMovie
--                               briefing panel, Easy/Medium/Hard difficulty, Play/Launch, Debrief, Back)
--   Mode C ("missionsummary") : Post-Mission Debrief & Summary in both CC3 and KW (4 tabs: Summary, Objectives, Intel,
--                               Stats; Victory/Defeat banner, native faction Medal/Ribbon exports, postgame stats,
--                               Continue/Next, Replay, Save, Back)

local ui = require("ui")
local widgets = require("cnc3.widgets")
local dialogs = require("cnc3.dialogs")

local campaign = {}

local s = nil

local DIFFICULTIES = {
  { id = "easy",   idx = 1, key = "$GUI:EasyCaps",   altKey = "$Easy",   fallback = "EASY",   medalIdx = 1 },
  { id = "medium", idx = 2, key = "$GUI:MediumCaps", altKey = "$Medium", fallback = "MEDIUM", medalIdx = 2 },
  { id = "hard",   idx = 3, key = "$GUI:HardCaps",   altKey = "$Hard",   fallback = "HARD",   medalIdx = 3 },
}

-- Verified KW 13-mission -> selectmission.manifest region hologram export names (sub3_kw_frontend_spec.md 3.2(3))
local KW_MISSION_REGIONS = {
  CM_1_1 = "SouthAmerica", [1]  = "SouthAmerica",
  CM_1_2 = "Australia",    [2]  = "Australia",
  CM_1_3 = "Australia",    [3]  = "Australia",
  CM_1_4 = "Australia",    [4]  = "Australia",
  CM_2_1 = "Africa",       [5]  = "Africa",
  CM_2_2 = "NorthAmerica", [6]  = "NorthAmerica",
  CM_2_3 = "SouthAmerica", [7]  = "SouthAmerica",
  CM_2_4 = "MiddleEast",   [8]  = "MiddleEast",
  CM_2_5 = "Europe",       [9]  = "Europe",
  CM_2_6 = "Africa",       [10] = "Africa",
  CM_2_7 = "Asia",         [11] = "Asia",
  CM_3_1 = "Russia",       [12] = "Russia",
  CM_3_2 = "NorthAmerica", [13] = "NorthAmerica",
}

local DEBUG_STRINGS = {
  ["AptZombieClass"] = true,
  ["Campaign Stub"] = true,
  ["Pip Frames"] = true,
  ["Mission Buttons"] = true,
  ["Mission Select Buttons"] = true,
  ["Tow Content"] = true,
}

local PROTECTED_CONTAINER_NAMES = {
  ["replace"] = true,
  ["buttons"] = true,
  ["startmap"] = true,
  ["endmap"] = true,
  ["radarmap"] = true,
  ["missions"] = true,
  ["pipwindows"] = true,
  ["pipminimap"] = true,
  ["pipmovie"] = true,
  ["radarsweep"] = true,
  ["goto"] = true,
  ["gotoframe"] = true,
}

local function hideDebugClips(clip, depth)
  if not clip or not clip.alive or (depth or 0) > 6 then
    return
  end
  if clip.kind == "text" then
    local t = tostring(clip.text or ""):gsub("[\r\n]+$", "")
    if DEBUG_STRINGS[t] then
      clip.visible = false
    end
    return
  end
  if clip.kind == "movieclip" then
    for _, c in ipairs(clip:children()) do
      local cname = string.lower(c.name or "")
      if c.kind == "text" then
        local t = tostring(c.text or ""):gsub("[\r\n]+$", "")
        if DEBUG_STRINGS[t] then
          c.visible = false
        end
      elseif c.kind == "movieclip" and not PROTECTED_CONTAINER_NAMES[cname] and #c:children() == 1 then
        local tf = c:children()[1]
        if tf and tf.kind == "text" then
          local t = tostring(tf.text or ""):gsub("[\r\n]+$", "")
          if DEBUG_STRINGS[t] then
            c.visible = false
          end
        end
      end
      hideDebugClips(c, (depth or 0) + 1)
    end
  end
end

local function findDescendant(clip, wantName, maxDepth)
  if not clip or not clip.alive or clip.kind ~= "movieclip" then
    return nil
  end
  local direct = clip:child(wantName)
  if direct then
    return direct
  end
  local limit = maxDepth or 5
  if limit <= 1 then
    return nil
  end
  local wantLower = string.lower(wantName)
  for _, c in ipairs(clip:children()) do
    if string.lower(c.name or "") == wantLower then
      return c
    end
    if c.kind == "movieclip" then
      local found = findDescendant(c, wantName, limit - 1)
      if found then
        return found
      end
    end
  end
  return nil
end

local function utf8Tokens(line)
  local tokens = {}
  local i, n = 1, #line
  local asciiBuf = {}
  local function flushAscii()
    if #asciiBuf > 0 then
      tokens[#tokens + 1] = { text = table.concat(asciiBuf), cols = #asciiBuf, cjk = false }
      asciiBuf = {}
    end
  end
  while i <= n do
    local b = line:byte(i)
    if b == 32 or b == 9 then
      flushAscii()
      tokens[#tokens + 1] = { text = " ", cols = 1, space = true }
      i = i + 1
    elseif b < 0x80 then
      asciiBuf[#asciiBuf + 1] = line:sub(i, i)
      i = i + 1
    else
      flushAscii()
      local step = (b >= 0xF0 and 4) or (b >= 0xE0 and 3) or (b >= 0xC0 and 2) or 1
      local ch = line:sub(i, math.min(n, i + step - 1))
      tokens[#tokens + 1] = { text = ch, cols = (step >= 3 and 1.85 or 1.1), cjk = (step >= 3) }
      i = i + step
    end
  end
  flushAscii()
  return tokens
end

local function wrapTextLines(rawText, maxCols)
  local out = {}
  local sText = tostring(rawText or ""):gsub("\r\n", "\n"):gsub("\r", "\n")
  if sText == "" then
    return out
  end
  local limit = math.max(16, maxCols or 46)
  for para in (sText .. "\n"):gmatch("(.-)\n") do
    local trimmed = para:gsub("%s+$", "")
    if trimmed == "" then
      if #out > 0 and out[#out] ~= "" then
        out[#out + 1] = ""
      end
    else
      local tokens = utf8Tokens(trimmed)
      local cur, curCols = "", 0
      for _, tk in ipairs(tokens) do
        if tk.space then
          if cur ~= "" and curCols + 1 <= limit then
            cur = cur .. " "
            curCols = curCols + 1
          end
        elseif curCols + tk.cols <= limit then
          cur = cur .. tk.text
          curCols = curCols + tk.cols
        else
          if cur ~= "" then
            out[#out + 1] = (cur:gsub("%s+$", ""))
          end
          cur = tk.text
          curCols = tk.cols
        end
      end
      if cur ~= "" then
        out[#out + 1] = (cur:gsub("%s+$", ""))
      end
    end
  end
  return out
end

local function normalizeDifficulty(raw)
  if type(raw) == "number" then
    if raw <= 0 then
      return "easy"
    elseif raw == 1 then
      return "medium"
    else
      return "hard"
    end
  end
  local low = string.lower(tostring(raw or "medium"))
  if low == "0" or low:find("easy", 1, true) then
    return "easy"
  elseif low == "2" or low:find("hard", 1, true) or low:find("brutal", 1, true) then
    return "hard"
  end
  return "medium"
end

local function difficultySpec(diffId)
  local norm = normalizeDifficulty(diffId)
  for _, d in ipairs(DIFFICULTIES) do
    if d.id == norm then
      return d
    end
  end
  return DIFFICULTIES[2]
end

local function difficultyLabel(diffId)
  local d = difficultySpec(diffId)
  return widgets.str(d.key, widgets.str(d.altKey, d.fallback))
end

local function normalizeFactionKey(raw)
  local low = string.lower(tostring(raw or ""))
  if low == "nod" then
    return "NOD"
  elseif low == "alien" or low == "scrin" or low == "aliens" then
    return "Alien"
  elseif low == "tutorial" then
    return "Tutorial"
  elseif low == "gdi" then
    return "GDI"
  end
  return widgets.isKW() and "NOD" or "GDI"
end

local function findCampaignByFaction(allCampaigns, wantFaction)
  local wantLow = string.lower(normalizeFactionKey(wantFaction))
  for _, cf in ipairs(allCampaigns or {}) do
    if string.lower(cf.faction or "") == wantLow then
      return cf
    end
  end
  return (allCampaigns or {})[1]
end

local function unlockedMissionCount(cstate, factionKey, totalMissions, forceUnlockAll)
  local total = math.max(1, tonumber(totalMissions) or 1)
  if forceUnlockAll then
    return total
  end
  local fk = normalizeFactionKey(factionKey)
  local unlocked = 1
  if fk == "NOD" then
    unlocked = math.max(1, tonumber(cstate.nodUnlocked) or tonumber(cstate.nodMission) or 1)
  elseif fk == "Alien" then
    unlocked = math.max(1, tonumber(cstate.alienUnlocked) or tonumber(cstate.alienMission) or 1)
  else
    unlocked = math.max(1, tonumber(cstate.gdiUnlocked) or tonumber(cstate.gdiMission) or 1)
  end
  return math.max(1, math.min(total, unlocked))
end

local function missionTitleOf(m)
  if not m then
    return "Mission"
  end
  local t = widgets.str(m.displayNameKey, m.displayName ~= "" and m.displayName or nil)
  if not t or t == "" then
    t = widgets.str(m.titleKey, m.title ~= "" and m.title or m.shortDisplayName)
  end
  return (t and t ~= "") and t or tostring(m.id or ("Mission " .. tostring(m.index or 1)))
end

local function missionBriefingOf(m)
  if not m then
    return ""
  end
  local b = widgets.str(m.briefingTextKey, m.briefingText ~= "" and m.briefingText or nil)
  if not b or b == "" then
    b = widgets.str(m.loadScreenTextKey, m.loadScreenText ~= "" and m.loadScreenText or nil)
  end
  if not b or b == "" then
    b = widgets.str(m.briefingSummaryKey, m.briefingSummary)
  end
  return b or ""
end

local function launchCampaignMission(factionKey, missionObj, diffId)
  if not missionObj then
    return false
  end
  local fk = tostring(factionKey or (widgets.isKW() and "NOD" or "GDI"))
  local mIdx = tonumber(missionObj.index) or 1
  local diff = normalizeDifficulty(diffId)
  if game.setCampaignState then
    game.setCampaignState({
      faction = fk,
      mission = mIdx,
      difficulty = diff,
      hasContinue = true,
      markLaunched = true,
    })
  end
  if game.startCampaignMission then
    local ok, why = game.startCampaignMission(fk, mIdx, diff)
    if not ok then
      dialogs.notify("Cannot start mission: " .. tostring(why or missionObj.mapName or missionObj.id))
      return false
    end
    return true
  end
  return false
end

-- Build a clean 3-button Easy / Medium / Hard difficulty radio pill group
local function createDifficultyRadioBar(parent, x, y, curDiff, onSelectDiff, opts)
  opts = opts or {}
  local th = widgets.theme()
  local pillW = opts.pillWidth or 74
  local pillH = opts.pillHeight or 24
  local gap = opts.gap or 5
  local root = widgets.container(parent, opts.name or "diffRadioBar", x, y, opts.depth or 19600)
  if not root then
    return nil
  end

  local pills = {}
  local state = { current = normalizeDifficulty(curDiff) }

  local function refresh()
    for _, p in ipairs(pills) do
      if p.clip and p.clip.alive then
        p.clip:clearLines()
        local active = (p.id == state.current)
        p.bg.image = string.format("color:%06x", active and th.bgSelected or th.bgAlt)
        p.bg.imageFits = true
        p.lbl.setColor(active and th.gold or th.text)
        widgets.drawBorder(p.clip, 0, 0, pillW, pillH, active and th.accentBright or th.borderDim, active and 1.4 or 1.0)
      end
    end
  end

  for i, d in ipairs(DIFFICULTIES) do
    local px = (i - 1) * (pillW + gap)
    local pc = widgets.container(root, "diff_" .. d.id, px, 0, 10 + i)
    local bg = widgets.rect(pc, 0, 0, pillW, pillH, th.bgAlt, 0.95, 1)
    local lblText = difficultyLabel(d.id)
    local lbl = widgets.label(pc, lblText, 8, math.max(2, math.floor((pillH - 15) * 0.5)), {
      size = 12,
      color = th.text,
      shadow = true,
      maxChars = 10,
      depth = 2,
    })
    local hit = widgets.rect(pc, 0, 0, pillW, pillH, 0x000000, 0.001, 5)
    pills[i] = { id = d.id, clip = pc, bg = bg, lbl = lbl }
    hit:on("click", function()
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      state.current = d.id
      refresh()
      if onSelectDiff then
        onSelectDiff(d.id)
      end
    end)
  end

  refresh()

  return {
    clip = root,
    setDifficulty = function(dId)
      state.current = normalizeDifficulty(dId)
      refresh()
    end,
    getDifficulty = function()
      return state.current
    end,
  }
end

local cc3BriefingMoviesOf
local cc3IntroMoviesOf
local cc3StartFullScreenMovie
local cc3FinishFullScreenMovie
local cc3ComputeProgression
local mountFullScreenMovieOverlay
local kwNativeSelectMission
local kwNativeSetDifficulty
local kwPlaySelectedMission
local kwSyncAwardsOnMap
local kwSyncTextOnPanel
local kwUpdateTelemetry
local kwSummarySetStep
local setupKwMissionSummary

-- ===================================================================================================
-- MODE A: Kane's Wrath "selectmission" (Retail 100% Native APT + GGC_CC3_KW_CAMPAIGN_UI_OLD=1 Legacy)
-- ===================================================================================================

local function kwLegacyAttachRegionHologram(mapClip, regionName, isCompleted, diffId)
  if not mapClip or not mapClip.alive then
    return
  end
  if not mapClip:gotoAndStop(63) then
    mapClip:gotoAndStop("SelectMission")
  end
  if s.kwCurRegionGraphic and s.kwCurRegionGraphic.alive then
    s.kwCurRegionGraphic:remove()
  end
  if s.kwBlurRegionGraphic and s.kwBlurRegionGraphic.alive then
    s.kwBlurRegionGraphic:remove()
  end
  if s.kwMedalGraphic and s.kwMedalGraphic.alive then
    s.kwMedalGraphic:remove()
  end
  s.kwCurRegionGraphic = nil
  s.kwBlurRegionGraphic = nil
  s.kwMedalGraphic = nil

  local curMap = mapClip:child("CurrentMap")
  local blurMap = mapClip:child("BlurMap")
  local lastMap = mapClip:child("LastMap")
  if lastMap then
    lastMap.visible = false
  end
  if curMap and regionName and regionName ~= "" then
    s.kwCurRegionGraphic = curMap:attach(regionName, "graphic", 10)
  end
  if blurMap and regionName and regionName ~= "" then
    s.kwBlurRegionGraphic = blurMap:attach(regionName, "graphicBlur", 10)
  end

  -- Attach Nod completion medal if mission is completed
  if isCompleted then
    local medalHost = nil
    for _, c in ipairs(mapClip:children()) do
      if c.depth == 110 and c.kind == "movieclip" then
        medalHost = c
        break
      end
    end
    if medalHost then
      local mIdx = difficultySpec(diffId).medalIdx
      s.kwMedalGraphic = medalHost:attach("MedalNod" .. tostring(mIdx), "medalGraphic", 5)
    end
  end
end

local function kwLegacySelectMission(m)
  if not s or not m then
    return
  end
  s.selectedMission = m
  local mIdx = tonumber(m.index) or 1
  local region = KW_MISSION_REGIONS[m.id] or KW_MISSION_REGIONS[mIdx] or "SouthAmerica"
  local medalDiff = s.completedMedals and s.completedMedals[tostring(m.id or "")] or nil
  local isDone = (medalDiff ~= nil and medalDiff ~= "") or (mIdx < s.unlockedCount)

  kwLegacyAttachRegionHologram(s.kwMapClip, region, isDone, medalDiff or s.difficulty)

  local actTitle = s.towTitleByIdx[tonumber(m.towIndex) or -1] or ("Act " .. tostring((tonumber(m.towIndex) or 0) + 1))
  local mTitle = missionTitleOf(m)
  local brief = missionBriefingOf(m)

  if s.kwMissionTitleLbl then
    s.kwMissionTitleLbl.setText(string.format("%02d. %s", mIdx, mTitle))
  end
  if s.kwActSubLbl then
    s.kwActSubLbl.setText(string.format("%s   |   Region: %s", actTitle, region:gsub("(%l)(%u)", "%1 %2")))
  end

  -- Populate both native Contents.Text edittext and crisp scrollable briefing reader
  if s.kwNativeBriefTf and s.kwNativeBriefTf.alive then
    s.kwNativeBriefTf.text = ""
  end
  if s.kwBriefList then
    local th = widgets.theme()
    local rows = {}
    for _, ln in ipairs(wrapTextLines(brief ~= "" and brief or mTitle, 38)) do
      rows[#rows + 1] = { label = ln, color = th.text, disabled = true }
    end
    if m.objectives and #m.objectives > 0 then
      rows[#rows + 1] = { label = "", isHeader = true }
      rows[#rows + 1] = { label = "OBJECTIVES:", color = th.gold, isHeader = true }
      for _, obj in ipairs(m.objectives) do
        for _, ln in ipairs(wrapTextLines("* " .. widgets.str(obj, obj), 38)) do
          rows[#rows + 1] = { label = ln, color = th.textBright, disabled = true }
        end
      end
    end
    s.kwBriefList.scrollOffset = 0
    s.kwBriefList:setItems(rows, nil)
  end

  local canLaunch = (mIdx <= s.unlockedCount) or s.browseAll
  if s.btnPlay then
    s.btnPlay.setEnabled(canLaunch)
  end
  if game.setCampaignState and mIdx <= s.unlockedCount then
    game.setCampaignState({ faction = "NOD", mission = mIdx, difficulty = s.difficulty })
  end
end

local function kwLegacyRebuildMissionList()
  if not s or not s.kwMissionList or not s.cf then
    return
  end
  local th = widgets.theme()
  local missions = s.cf.missions or {}
  local tows = s.cf.tows or {}
  local rows = {}
  local selectRowIdx = nil
  local firstValidIdx = nil
  local targetMissionIdx = (s.selectedMission and tonumber(s.selectedMission.index)) or s.initialMissionIdx

  local addedByIndex = {}

  local function appendMissionRow(m)
    local mIdx = tonumber(m.index) or 1
    addedByIndex[mIdx] = true
    local unlocked = (mIdx <= s.unlockedCount)
    local selectable = unlocked or s.browseAll
    local medalDiff = s.completedMedals and s.completedMedals[tostring(m.id or "")] or nil
    local doneTag = (medalDiff and medalDiff ~= "") and string.format("[DONE:%s]", string.upper(medalDiff)) or "[DONE]"
    local isDone = (medalDiff ~= nil and medalDiff ~= "") or (mIdx < s.unlockedCount)
    local statusTag = isDone and doneTag
      or ((mIdx == s.unlockedCount) and "[NEXT]"
      or (s.browseAll and "[PREVIEW]" or "[LOCKED]"))
    rows[#rows + 1] = {
      label = string.format("%02d. %s  %s", mIdx, missionTitleOf(m), statusTag),
      color = not selectable and th.textDim or ((mIdx == s.unlockedCount) and th.gold or th.textBright),
      swatch = unlocked and 0xE01B22 or (s.browseAll and th.gold or th.borderDim),
      disabled = not selectable,
      mission = m,
    }
    if selectable and not firstValidIdx then
      firstValidIdx = #rows
    end
    if selectable and mIdx == targetMissionIdx then
      selectRowIdx = #rows
    end
  end

  if #tows > 0 then
    for tPos, tw in ipairs(tows) do
      local actLabel = widgets.str(tw.displayNameKey, tw.displayName ~= "" and tw.displayName or ("Act " .. tostring(tPos)))
      rows[#rows + 1] = {
        isHeader = true,
        label = string.format("=== %s ===", actLabel),
        color = th.gold,
      }
      if tw.missionIndices and #tw.missionIndices > 0 then
        for _, rawMi in ipairs(tw.missionIndices) do
          -- missionIndices from C++ may be 0-based or 1-based; match cleanly
          local want1 = (tonumber(rawMi) or 0)
          local found = nil
          for _, m in ipairs(missions) do
            if tonumber(m.index) == want1 + 1 and tonumber(m.towIndex) == tonumber(tw.index) then
              found = m
              break
            end
          end
          if not found then
            for _, m in ipairs(missions) do
              if tonumber(m.index) == want1 and not addedByIndex[tonumber(m.index)] then
                found = m
                break
              end
            end
          end
          if found and not addedByIndex[tonumber(found.index)] then
            appendMissionRow(found)
          end
        end
      else
        for _, m in ipairs(missions) do
          if tonumber(m.towIndex) == tonumber(tw.index) and not addedByIndex[tonumber(m.index)] then
            appendMissionRow(m)
          end
        end
      end
    end
  end

  for _, m in ipairs(missions) do
    if not addedByIndex[tonumber(m.index) or 1] then
      appendMissionRow(m)
    end
  end

  local chosen = selectRowIdx or firstValidIdx
  s.kwMissionList:setItems(rows, chosen)
  if chosen and rows[chosen] and rows[chosen].mission then
    kwLegacySelectMission(rows[chosen].mission)
  end
end

local function setupKwSelectMissionLegacy(screen)
  if (screen.frames or 1) >= 6 then
    screen:gotoAndStop(6) -- "_open" where CustomMap alpha = 1
  end
  local stub = screen:child("Campaign")
  if stub then
    stub.visible = false
  end
  hideDebugClips(screen, 0)

  local shell = require("cnc3.shell")
  shell.title(screen, "$SelectMissionTitle")

  local cm = screen:child("CustomMap") or screen
  if cm ~= screen and (cm.frames or 1) >= 29 then
    cm:gotoAndStop(29)
  end
  cm.alpha = 1

  local titleClip = cm:child("CustomeMapTitle")
  if titleClip then
    if (titleClip.frames or 1) >= 6 then
      titleClip:gotoAndStop(6)
    end
    titleClip.alpha = 1
    widgets.setText(titleClip, widgets.str("$SelectMissionTitle", "SELECT MISSION"), { shadow = true })
  end

  local allCampaigns = (game.campaigns and game.campaigns()) or {}
  local cstate = (game.campaignState and game.campaignState()) or {}
  local cf = findCampaignByFaction(allCampaigns, "NOD")
  local missions = (cf and cf.missions) or {}
  local totalMissions = math.max(1, #missions)
  local unlocked = unlockedMissionCount(cstate, "NOD", totalMissions, s.args.unlockAll)

  s.faction = "NOD"
  s.cf = cf
  s.cstate = cstate
  s.completedMedals = (cstate and cstate.completedMedals) or {}
  s.unlockedCount = unlocked
  s.browseAll = (s.args.unlockAll == true)
  s.difficulty = normalizeDifficulty(s.args.difficulty or cstate.difficulty or "medium")
  s.initialMissionIdx = math.max(1, math.min(totalMissions, tonumber(s.args.mission or cstate.nodMission or unlocked) or unlocked))
  s.towTitleByIdx = {}
  for tPos, tw in ipairs((cf and cf.tows) or {}) do
    local tIdx = tonumber(tw.index) or (tPos - 1)
    s.towTitleByIdx[tIdx] = widgets.str(tw.displayNameKey, tw.displayName ~= "" and tw.displayName or ("Act " .. tostring(tPos)))
  end

  -- Commander banner + Progress readout
  local cmdBanner = cm:child("Difficulty")
  if cmdBanner then
    if (cmdBanner.frames or 1) >= 45 then
      cmdBanner:gotoAndStop(45)
    end
    local prof = (game.currentProfile and game.currentProfile()) or "Commander"
    local welcome = widgets.formatCommander(prof, { "APT:WelcomeCommanderName", "APT:CommanderProfileName" }, "Commander")
    widgets.setText(cmdBanner, string.format("%s   |   Campaign Progress: %d / %d",
      welcome, unlocked, totalMissions), { shadow = true })
  end

  local contents = cm:child("Contents") or cm
  local th = widgets.theme()

  -- Hide raw 13-button stagger clip (depth 157) inside Contents and mount MissionListBox + Browse All toggle
  for _, c in ipairs(contents:children()) do
    if c.name == "" and c.depth == 157 then
      c.visible = false
      c.enabled = false
    end
  end

  local mapClip = contents:child("Map")
  local textClip = contents:child("Text")
  s.kwMapClip = mapClip
  if textClip then
    if (textClip.frames or 1) >= 62 then
      textClip:gotoAndStop(62)
    end
    s.kwNativeBriefTf = widgets.findText(textClip, 3)
    if s.kwNativeBriefTf then
      s.kwNativeBriefTf.text = ""
    end
    -- Mount crisp header + scrollable briefing reader over Contents.Text (265 x 155)
    local bHost = widgets.container(textClip, "kwBriefReader", 4, 2, 19400)
    if bHost then
      s.kwMissionTitleLbl = widgets.label(bHost, "", 4, 0, {
        size = 14,
        color = th.gold,
        shadow = true,
        maxChars = 34,
        depth = 2,
      })
      s.kwActSubLbl = widgets.label(bHost, "", 4, 18, {
        size = 11,
        color = th.accentBright,
        shadow = true,
        maxChars = 42,
        depth = 3,
      })
      s.kwBriefList = widgets.listbox(nil, {
        rect = { parent = bHost, x = 0, y = 35, w = 258, h = 114, screenName = screen.screen },
        name = "kwBriefingList",
        rowHeight = 18,
        fontSize = 12,
        showBg = true,
        bgAlpha = 0.86,
        showBorder = false,
      })
    end
  end

  -- Browse All toggle + Progress label above MissionListBox (left panel inside Contents: x=134..496, y=150..555)
  widgets.label(contents, string.format("NOD CAMPAIGN (%d/%d UNLOCKED)", unlocked, totalMissions), 138, 148, {
    size = 13,
    color = th.gold,
    shadow = true,
    depth = 19410,
  })
  s.kwBrowseAllChk = widgets.checkbox(nil, s.browseAll, function(checked)
    s.browseAll = checked
    kwLegacyRebuildMissionList()
  end, {
    rect = { parent = contents, x = 382, y = 146, w = 116, h = 22, screenName = screen.screen },
    name = "kwBrowseAll",
    label = "Browse All",
    fontSize = 12,
    depth = 19415,
  })

  local existingHolder = contents:child("MissionListBox")
  s.kwMissionList = widgets.listbox(existingHolder, {
    rect = (not existingHolder) and {
      parent = contents,
      x = 136,
      y = 172,
      w = 358,
      h = 378,
      screenName = screen.screen,
    } or nil,
    name = "MissionListBox",
    rowHeight = 23,
    fontSize = 13,
    onSelect = function(_, row)
      if row and row.mission then
        kwLegacySelectMission(row.mission)
      end
    end,
    onDoubleClick = function(_, row)
      if row and row.mission then
        kwLegacySelectMission(row.mission)
        launchCampaignMission("NOD", row.mission, s.difficulty)
      end
    end,
  })

  -- Wire bottom NavBarAnim (_selectedMission settles at frame 28) + Easy/Medium/Hard radio buttons + Debrief button
  local navAnim = cm:child("NavBarAnim")
  local navBar = nil
  if navAnim then
    if (navAnim.frames or 1) >= 6 then
      navAnim:gotoAndStop(6)
    end
    navAnim.alpha = 1
    navBar = navAnim:child("Difficulty") or navAnim:child("NavBar")
    if navBar and (navBar.frames or 1) >= 28 then
      navBar:gotoAndStop(28)
    end
  end

  local function syncKwDifficulty(newDiff)
    s.difficulty = normalizeDifficulty(newDiff)
    if s.kwDiffSpinTf and s.kwDiffSpinTf.alive then
      s.kwDiffSpinTf.text = difficultyLabel(s.difficulty) .. "&DropShadow"
    end
    if s.kwDiffRadios then
      s.kwDiffRadios.setDifficulty(s.difficulty)
    end
    if s.selectedMission then
      local medalDiff = s.completedMedals and s.completedMedals[tostring(s.selectedMission.id or "")] or nil
      local isDone = (medalDiff ~= nil and medalDiff ~= "") or ((tonumber(s.selectedMission.index) or 1) < s.unlockedCount)
      local reg = KW_MISSION_REGIONS[s.selectedMission.id] or KW_MISSION_REGIONS[tonumber(s.selectedMission.index) or 1] or "SouthAmerica"
      kwLegacyAttachRegionHologram(s.kwMapClip, reg, isDone, medalDiff or s.difficulty)
    end
  end

  if navBar then
    local backClip = navBar:child("Cancel") or navBar:child("MainMenu")
    if backClip then
      s.btnBack = widgets.button(backClip, "$Back", function()
        shell.go("main")
      end, { visible = true, enabled = true })
    end

    local playClip = navBar:child("PlayGame") or navBar:child("Continue_Campaign")
    if playClip then
      s.btnPlay = widgets.button(playClip, "$Play", function()
        if s and s.selectedMission then
          launchCampaignMission("NOD", s.selectedMission, s.difficulty)
        end
      end, { visible = true, enabled = true })
    end

    local arrowL = findDescendant(navBar, "DifficultyArrow_L", 3)
    local arrowR = findDescendant(navBar, "DifficultyArrow_R", 3)
    local spinContainer = arrowL and arrowL.parent or nil
    s.kwDiffSpinTf = spinContainer and widgets.findText(spinContainer:child("Text"), 2) or nil
    if arrowL then
      widgets.button(arrowL, "", function()
        local idx = difficultySpec(s.difficulty).idx
        local prev = DIFFICULTIES[((idx - 2) % 3) + 1].id
        syncKwDifficulty(prev)
      end, { isKick = true })
    end
    if arrowR then
      widgets.button(arrowR, "", function()
        local idx = difficultySpec(s.difficulty).idx
        local nxt = DIFFICULTIES[(idx % 3) + 1].id
        syncKwDifficulty(nxt)
      end, { isKick = true })
    end
  end

  -- Easy / Medium / Hard direct radio buttons + MissionSummary / Debrief button on stage
  s.kwDiffRadios = createDifficultyRadioBar(screen, 396, 650, s.difficulty, function(dId)
    syncKwDifficulty(dId)
  end, { name = "kwDiffRadios", pillWidth = 76, pillHeight = 23, depth = 19700 })

  local debriefBox = widgets.container(screen, "kwDebriefBtn", 224, 686, 19710)
  if debriefBox then
    local dbBg = widgets.rect(debriefBox, 0, 0, 148, 34, th.bgAlt, 0.95, 1)
    local dbLbl = widgets.label(debriefBox, widgets.str("$MissionDebrief", "DEBRIEF / INTEL"), 14, 9, {
      size = 13,
      color = th.gold,
      shadow = true,
      depth = 2,
    })
    widgets.drawBorder(debriefBox, 0, 0, 148, 34, th.border, 1.3)
    local dbHit = widgets.rect(debriefBox, 0, 0, 148, 34, 0x000000, 0.001, 5)
    dbHit:on("enter", function()
      dbBg.image = string.format("color:%06x", th.bgHover)
      dbBg.imageFits = true
      dbLbl.setColor(th.textBright)
    end)
    dbHit:on("leave", function()
      dbBg.image = string.format("color:%06x", th.bgAlt)
      dbBg.imageFits = true
      dbLbl.setColor(th.gold)
    end)
    dbHit:on("click", function()
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      local mIdx = (s.selectedMission and tonumber(s.selectedMission.index)) or 1
      shell.go("missionsummary", {
        faction = "NOD",
        mission = mIdx,
        difficulty = s.difficulty,
      })
    end)
  end

  syncKwDifficulty(s.difficulty)
  kwLegacyRebuildMissionList()
end

-- Retail selectmission.apt char 137 (0x570b0..0x5730a) scrolling red telemetry columns on CustomMap frame 29
local KW_TELEMETRY_CHARS = "123456789123456789123456789ABabcdefghijklsnopqrstuvwxyz. &..."
local KW_TELEMETRY_SPECS = {
  [7]  = { count = 6,  maxLen = 20, speed = 1.0 },
  [9]  = { count = 13, maxLen = 4,  speed = 0.5 },
  [11] = { count = 20, maxLen = 13, speed = 0.5 },
  [13] = { count = 6,  maxLen = 20, speed = 0.5 },
}

local function kwRandomTelemetryText(maxLen)
  local span = math.max(1, (tonumber(maxLen) or 6) - 3)
  local len = math.random(0, span - 1) + 3
  local nChars = #KW_TELEMETRY_CHARS
  local buf = {}
  for i = 1, len do
    local k = math.random(1, math.max(1, nChars - 1))
    buf[i] = KW_TELEMETRY_CHARS:sub(k, k)
  end
  return table.concat(buf)
end

local function kwSetupTelemetryColumns(cm)
  if not cm or not cm.alive or not s then
    return
  end
  s.kwTelemetryCols = {}
  s.kwTelemetryLastMs = ui.time()
  s.kwTelemetryAccumMs = 0
  for _, c in ipairs(cm:children()) do
    local spec = (c.kind == "movieclip" and (c.name or "") == "") and KW_TELEMETRY_SPECS[c.depth] or nil
    if spec then
      local ref = c:child("Ref")
      local rx, ry = 0, 0
      if ref then
        rx = ref.x or 0
        ry = ref.y or 0
        ref.visible = false
      end
      local col = {
        clip = c,
        rx = rx,
        ry = ry,
        count = spec.count,
        maxLen = spec.maxLen,
        speed = spec.speed,
        timer = 15,
        resetIdx = nil,
        rows = {},
      }
      for i = 1, spec.count do
        local prev = c:child("TextField" .. tostring(i - 1))
        if prev and prev.alive then
          prev:remove()
        end
        local item = c:attach("TextAnimeField", "TextField" .. tostring(i - 1), 10 + i)
        if item then
          local y0 = ry + 10 * (i - 1)
          item.x = rx
          item.y = y0
          local tf = widgets.findText(item, 2)
          if tf then
            tf.text = (math.random(1, 10) == 1) and kwRandomTelemetryText(spec.maxLen) or ""
          end
          col.rows[#col.rows + 1] = { idx = i, clip = item, tf = tf, y = y0 }
        end
      end
      s.kwTelemetryCols[#s.kwTelemetryCols + 1] = col
    end
  end
end

kwUpdateTelemetry = function()
  if not s or not s.kwTelemetryCols then
    return
  end
  local nowMs = ui.time()
  local prevMs = s.kwTelemetryLastMs
  s.kwTelemetryLastMs = nowMs
  if prevMs == nil then
    return
  end
  local dt = math.max(0, math.min(132, nowMs - prevMs))
  s.kwTelemetryAccumMs = (s.kwTelemetryAccumMs or 0) + dt
  if s.kwTelemetryAccumMs < 33 then
    return
  end
  local steps = math.min(4, math.floor(s.kwTelemetryAccumMs / 33))
  s.kwTelemetryAccumMs = s.kwTelemetryAccumMs - steps * 33
  for _ = 1, steps do
    for _, col in ipairs(s.kwTelemetryCols) do
      col.timer = (col.timer or 0) + 1
      for _, r in ipairs(col.rows) do
        if r.clip and r.clip.alive then
          r.y = r.y - col.speed
          if r.y < -10 then
            r.y = col.ry + 10 * col.count
            col.resetIdx = r.idx
            col.timer = 0
          end
          r.clip.y = r.y
        end
      end
      if col.timer >= 5 and col.resetIdx then
        local r = col.rows[col.resetIdx]
        if r and r.tf and r.tf.alive then
          r.tf.text = (math.random(1, 10) == 1) and kwRandomTelemetryText(col.maxLen) or ""
        end
      end
    end
  end
end

local KW_LISTITEM_STATES = {
  "DisabledUpState",
  "SelectedUpState",
  "DownState",
  "UpState",
  "OverState",
}

local function kwWireNativeListItem(itemClip, m, playable, stStr, isSelectedFn, onClickFn)
  if not itemClip or not itemClip.alive then
    return nil
  end
  itemClip.visible = true
  itemClip.alpha = 1.0

  local hit = itemClip:child("Bttn") or itemClip
  local textWrap = itemClip:child("Text")
  local tf = textWrap and widgets.findText(textWrap, 2) or widgets.findText(itemClip, 2)

  if not playable or not m then
    -- Retail char 70 (0x56974): SetMode("Disabled"), ListText="", Bttn hidden & non-interactive
    for _, nm in ipairs(KW_LISTITEM_STATES) do
      local sc = itemClip:child(nm)
      if sc then
        sc.visible = (nm == "DisabledUpState")
      end
    end
    if tf then
      tf.text = ""
    end
    if textWrap then
      textWrap.visible = false
    end
    if hit and hit ~= itemClip then
      hit.visible = false
      hit.enabled = false
    end
    itemClip.enabled = false
    return {
      clip = itemClip,
      mission = m,
      state = stStr or "Hidden",
      playable = false,
      title = "",
      refresh = function() end,
    }
  end

  itemClip.enabled = true
  if hit then
    hit.visible = true
    hit.enabled = true
  end
  local title = missionTitleOf(m)
  if textWrap then
    textWrap.visible = true
    if textWrap.kind == "movieclip" and (textWrap.frames or 1) > 1 then
      textWrap:gotoAndStop(1)
    end
  end
  if tf then
    tf.text = title
  end

  local st = { over = false, down = false, lastVis = nil }

  local function render(instant)
    if not itemClip.alive then
      return
    end
    local sel = isSelectedFn and isSelectedFn() or false
    local visName = "UpState"
    if sel and not st.down then
      visName = "SelectedUpState"
    elseif st.down then
      visName = "DownState"
    elseif st.over then
      visName = "OverState"
    end

    for _, nm in ipairs(KW_LISTITEM_STATES) do
      local sc = itemClip:child(nm)
      if sc then
        sc.visible = (nm == visName)
      end
    end

    local vc = itemClip:child(visName) or itemClip:child("UpState")
    if vc then
      vc.visible = true
      if vc.kind == "movieclip" and (vc.frames or 1) > 1 then
        if instant then
          vc:gotoAndStop(vc.frames)
        elseif st.lastVis ~= visName then
          vc:gotoAndPlay(1)
        end
      end
    end
    st.lastVis = visName
    if textWrap then
      textWrap.visible = true
    end
    if tf then
      tf.text = title
    end
  end

  hit:on("enter", function()
    st.over = true
    widgets.playSound("Gui_ShellMapMouseOver", "Gui_ShellButtonHover")
    render(false)
  end)
  hit:on("leave", function()
    st.over = false
    st.down = false
    widgets.playSound("Gui_ShellMapMouseOut", nil)
    render(false)
  end)
  hit:on("press", function()
    st.down = true
    render(false)
  end)
  hit:on("releaseOutside", function()
    st.down = false
    st.over = false
    render(false)
  end)
  hit:on("click", function()
    st.down = false
    widgets.playSound("Gui_ShellMapSelect", "Gui_ShellButtonClick")
    if onClickFn then
      onClickFn(m)
    end
  end)

  render(true)
  return {
    clip = itemClip,
    mission = m,
    state = stStr or "Avail",
    playable = true,
    title = title,
    refresh = render,
  }
end

local function kwClearMapGraphics(mapClip)
  if not mapClip or not mapClip.alive then
    return
  end
  for _, holderName in ipairs({ "LastMap", "CurrentMap", "BlurMap" }) do
    local h = mapClip:child(holderName)
    if h and h.alive then
      for _, childName in ipairs({ "graphic", "graphicBlur" }) do
        local g = h:child(childName)
        if g and g.alive then
          g:remove()
        end
      end
    end
  end
end

kwSyncAwardsOnMap = function()
  if not s or not s.kwNativeUi then
    return true
  end
  local mapClip = s.kwMapClip
  if not mapClip or not mapClip.alive then
    s.kwAwardsSynced = true
    return true
  end
  if not s.selectedMission then
    s.kwAwardsSynced = true
    return true
  end

  local medalHost = nil
  for _, c in ipairs(mapClip:children()) do
    if c.depth == 110 and c.kind == "movieclip" then
      medalHost = c
      break
    end
  end
  if not medalHost then
    return false
  end

  local ph = medalHost:child("PlaceHolder")
  if ph then
    ph.visible = false
  end
  for _, dynName in ipairs({ "Medal", "Ribbon1", "Ribbon2", "medalGraphic" }) do
    local old = medalHost:child(dynName)
    if old and old.alive then
      old:remove()
    end
  end

  -- Retail char 337 (0x573b2) + KW 1.2 (0x004684E7): attach earned MedalNod1..3 and RibbonNod1..2 ONLY when vMedal > 0
  local mid = tostring(s.selectedMission.id or "")
  local vMedal = tonumber(s.prog and s.prog.medalById and s.prog.medalById[mid]) or 0
  local hasRib1 = (vMedal > 0) and (s.ribbon1ById and s.ribbon1ById[mid] == true) or false
  local hasRib2 = (vMedal > 0) and (s.ribbon2ById and s.ribbon2ById[mid] == true) or false
  s.kwSelectedMedal = vMedal
  s.kwSelectedRibbon1 = hasRib1
  s.kwSelectedRibbon2 = hasRib2

  if vMedal > 0 then
    medalHost:attach("MedalNod" .. tostring(math.min(3, vMedal)), "Medal", 1)
    if hasRib1 then
      medalHost:attach("RibbonNod1", "Ribbon1", 2)
    end
    if hasRib2 then
      medalHost:attach("RibbonNod2", "Ribbon2", 3)
    end
  end

  s.kwAwardsSynced = true
  return true
end

kwSyncTextOnPanel = function()
  if not s or not s.kwNativeUi then
    return true
  end
  local textClip = s.kwTextClip
  if not textClip or not textClip.alive then
    s.kwBriefSynced = true
    return true
  end
  if not s.selectedMission then
    local tf = widgets.findText(textClip, 2)
    if tf then
      tf.text = ""
    end
    s.kwBriefSynced = true
    return true
  end

  -- char 346 (MissionText at depth 11) is placed at 1-based frame 37..62 during SelectMission
  local tf = widgets.findText(textClip, 2)
  if not tf then
    return false
  end
  tf.text = s.kwCurBriefText or ""
  s.kwBriefSynced = true
  return true
end

kwPlaySelectedMission = function(missionOverride)
  if not s then
    return
  end
  local m = missionOverride or s.selectedMission
  if not m then
    return
  end
  local fac = s.faction or "NOD"
  local diff = s.difficulty
  local preMissionMovies = {}
  local seen = {}
  for _, fn in ipairs(cc3IntroMoviesOf(m)) do
    local key = string.lower(fn)
    if not seen[key] then
      seen[key] = true
      preMissionMovies[#preMissionMovies + 1] = fn
    end
  end
  if m.briefingMovieFullScreen then
    for _, fn in ipairs(cc3BriefingMoviesOf(m)) do
      local key = string.lower(fn)
      if not seen[key] then
        seen[key] = true
        preMissionMovies[#preMissionMovies + 1] = fn
      end
    end
  end
  if #preMissionMovies > 0 then
    cc3StartFullScreenMovie(preMissionMovies, "intro", function()
      launchCampaignMission(fac, m, diff)
    end)
    return
  end
  launchCampaignMission(fac, m, diff)
end

local function kwSyncDifficultySpinner()
  if not s then
    return
  end
  if s.kwDiffSpinTf and s.kwDiffSpinTf.alive then
    s.kwDiffSpinTf.text = difficultyLabel(s.difficulty) .. "&DropShadow"
  end
end

kwNativeSetDifficulty = function(newDiff)
  if not s then
    return
  end
  s.difficulty = normalizeDifficulty(newDiff)
  kwSyncDifficultySpinner()
  if game.setCampaignState then
    game.setCampaignState({ faction = "NOD", difficulty = s.difficulty })
  end
end

local function kwSyncBottomNavBar()
  if not s or not s.kwNavBar or not s.kwNavBar.alive then
    return
  end
  local shell = require("cnc3.shell")
  local navBar = s.kwNavBar
  navBar.visible = true
  navBar.alpha = 1.0

  if s.selectedMission ~= nil then
    -- Retail char 122 _selectedMission (settled frame 28): Cancel | < vDifficultyLevel > | PlayGame
    if (navBar.frames or 1) >= 28 then
      navBar:gotoAndStop(28)
    else
      navBar:gotoAndStop("_selectedMission")
    end

    local cancelClip = navBar:child("Cancel")
    if cancelClip then
      s.btnBack = widgets.button(cancelClip, widgets.str("$APT:Cancel", "CANCEL"), function()
        kwNativeSelectMission(nil, false)
      end, { visible = true, enabled = true })
    end

    local playClip = navBar:child("PlayGame")
    if playClip then
      s.btnPlay = widgets.button(playClip, widgets.str("$APT:PlayGame", "PLAY GAME"), function()
        kwPlaySelectedMission()
      end, { visible = true, enabled = true })
    end

    local arrowL = findDescendant(navBar, "DifficultyArrow_L", 3)
    local arrowR = findDescendant(navBar, "DifficultyArrow_R", 3)
    local spinContainer = arrowL and arrowL.parent or nil
    if spinContainer and spinContainer.kind == "movieclip" then
      spinContainer:gotoAndStop(1)
    end
    s.kwDiffSpinTf = spinContainer and widgets.findText(spinContainer:child("Text"), 2) or nil
    kwSyncDifficultySpinner()

    if arrowL then
      widgets.button(arrowL, "", function()
        local idx = difficultySpec(s.difficulty).idx
        local prev = DIFFICULTIES[((idx - 2) % 3) + 1].id
        kwNativeSetDifficulty(prev)
      end, { isKick = true })
    end
    if arrowR then
      widgets.button(arrowR, "", function()
        local idx = difficultySpec(s.difficulty).idx
        local nxt = DIFFICULTIES[(idx % 3) + 1].id
        kwNativeSetDifficulty(nxt)
      end, { isKick = true })
    end
  else
    -- Retail char 122 _noMission (settled frame 13): MainMenu | LoadCampaign | Continue_Campaign
    if (navBar.frames or 1) >= 13 then
      navBar:gotoAndStop(13)
    else
      navBar:gotoAndStop("_noMission")
    end
    s.kwDiffSpinTf = nil

    local mmClip = navBar:child("MainMenu")
    if mmClip then
      s.btnBack = widgets.button(mmClip, widgets.str("$APT:MainMenu", "MAIN MENU"), function()
        shell.go("main")
      end, { visible = true, enabled = true })
    end

    local loadClip = navBar:child("LoadCampaign")
    if loadClip then
      s.btnLoad = widgets.button(loadClip, widgets.str("$APT:LoadCampaign", "LOAD CAMPAIGN"), function()
        shell.go("saveload", { mode = "load", tab = "campaign", from = "campaign" })
      end, { visible = true, enabled = true })
    end

    local contClip = navBar:child("Continue_Campaign")
    if contClip then
      -- Retail char 122 (0x56d74 & 0x56ebc): ReplayMissionBttn if DidLoseGame, disabled if IsCampaignDone
      local contLabel = (s.args.lostGame == true)
        and widgets.str("$APT:ReplayMissionBttn", "REPLAY MISSION")
        or widgets.str("$APT:Continue_Campaign", "CONTINUE CAMPAIGN")
      local canCont = (not s.isComplete) and (s.nextMission ~= nil)
      s.btnPlay = widgets.button(contClip, contLabel, function()
        if s and s.nextMission then
          kwNativeSelectMission(s.nextMission, true)
          kwPlaySelectedMission(s.nextMission)
        end
      end, { visible = true, enabled = canCont })
    end
  end
end

kwNativeSelectMission = function(m, instant)
  if not s or not s.kwNativeUi then
    return
  end
  -- Retail char 355 SelectMission (0x575a8): clicking the already-selected mission toggles back to unselected (-1)
  if not instant and m ~= nil and s.selectedMission ~= nil
     and tonumber(s.selectedMission.index) == tonumber(m.index) then
    m = nil
  end

  s.selectedMission = m
  for _, item in ipairs(s.kwListItems or {}) do
    item.refresh(instant == true)
  end
  kwSyncBottomNavBar()

  local mapClip = s.kwMapClip
  local textClip = s.kwTextClip

  if m == nil then
    -- Unselected state: spinning 3D Nod Globe (char 319) + 5-bar equalizer (char 327) on Map InitAnime + empty Text InitAnime
    s.kwSelectedRegion = nil
    s.kwSelectedMedal = 0
    s.kwSelectedRibbon1 = false
    s.kwSelectedRibbon2 = false
    s.kwLastMapName = "GlobeMovieFrame1"
    s.kwCurBriefText = ""
    s.kwAwardsSynced = true
    s.kwBriefSynced = true

    if mapClip and mapClip.alive then
      kwClearMapGraphics(mapClip)
      if instant then
        mapClip:gotoAndStop(29)
      else
        mapClip:gotoAndPlay("InitAnime")
      end
    end
    if textClip and textClip.alive then
      local tf = widgets.findText(textClip, 2)
      if tf then
        tf.text = ""
      end
      if instant then
        textClip:gotoAndStop(28)
      else
        textClip:gotoAndPlay("InitAnime")
      end
    end
    return
  end

  local mIdx = tonumber(m.index) or 1
  local region = KW_MISSION_REGIONS[m.id] or KW_MISSION_REGIONS[mIdx] or "SouthAmerica"
  -- Retail char 355 (0x57611) + KW 1.2 LoadVarCampaign (0x004555BE): swap Asia -> Africa when language is chinese_s
  if region == "Asia" and s.inChinaTerritory then
    region = "Africa"
  end
  s.kwSelectedRegion = region
  s.kwCurBriefText = missionBriefingOf(m)

  if mapClip and mapClip.alive then
    kwClearMapGraphics(mapClip)
    local prevMapName = s.kwLastMapName or "GlobeMovieFrame1"
    if instant then
      mapClip:gotoAndStop(63)
    else
      if (mapClip.frame or 1) < 29 then
        mapClip:gotoAndStop(29)
      end
      mapClip:gotoAndPlay("SelectMission")
    end
    local lastMap = mapClip:child("LastMap")
    local curMap = mapClip:child("CurrentMap")
    local blurMap = mapClip:child("BlurMap")
    if lastMap then
      lastMap.visible = true
      if prevMapName ~= "" then
        lastMap:attach(prevMapName, "graphic", 1)
      end
    end
    if curMap then
      curMap.visible = true
      curMap:attach(region, "graphic", 1)
    end
    if blurMap then
      blurMap.visible = true
      blurMap:attach(region, "graphic", 1)
    end
    s.kwLastMapName = region
    s.kwAwardsSynced = false
    kwSyncAwardsOnMap()
  end

  if textClip and textClip.alive then
    if instant then
      textClip:gotoAndStop(62)
    else
      textClip:gotoAndPlay("SelectMission")
    end
    s.kwBriefSynced = false
    kwSyncTextOnPanel()
  end
end

local function setupKwSelectMission(screen)
  local cstate = (game.campaignState and game.campaignState()) or {}
  if not cstate.uiActive then
    return setupKwSelectMissionLegacy(screen)
  end

  s.kwNativeUi = true
  if (screen.frames or 1) >= 6 then
    screen:gotoAndStop(6) -- "_open" where CustomMap alpha = 1
  end
  local stub = screen:child("Campaign")
  if stub then
    stub.visible = false
  end
  hideDebugClips(screen, 0)

  local shell = require("cnc3.shell")
  local cm = screen:child("CustomMap") or screen
  if cm ~= screen and (cm.frames or 1) >= 29 then
    cm:gotoAndStop(29)
  end
  cm.alpha = 1

  -- Native CustomeMapTitle (char 134 -> char 132 Header, height=36, align=right)
  local titleClip = cm:child("CustomeMapTitle")
  if titleClip then
    if (titleClip.frames or 1) >= 6 then
      titleClip:gotoAndStop(6)
    end
    titleClip.alpha = 1
    widgets.setText(titleClip, widgets.str("$APT:SelectMissionTitle", "SELECT CAMPAIGN MISSION"), { shadow = true })
  end

  -- Hide 50x50 Ref placeholders on the 4 CustomMap char 137 telemetry columns (depths 7, 9, 11, 13) and drive TextAnimeField scroll
  kwSetupTelemetryColumns(cm)

  local allCampaigns = (game.campaigns and game.campaigns()) or {}
  local cf = findCampaignByFaction(allCampaigns, "NOD")
  local missions = (cf and cf.missions) or {}
  local tows = (cf and cf.tows) or {}
  local totalMissions = math.max(1, #missions)

  s.faction = "NOD"
  s.cf = cf
  s.cstate = cstate
  s.browseAll = (s.args.unlockAll == true)
  s.difficulty = normalizeDifficulty(s.args.difficulty or cstate.difficulty or "medium")
  s.unlockedCount = unlockedMissionCount(cstate, "NOD", totalMissions, s.browseAll)
  s.inChinaTerritory = (cstate.inChinaTerritory == true)
  if s.args.inChinaTerritory ~= nil then
    s.inChinaTerritory = (s.args.inChinaTerritory == true)
  end
  s.ribbon1ById = type(cstate.completedRibbon1) == "table" and cstate.completedRibbon1 or {}
  s.ribbon2ById = type(cstate.completedRibbon2) == "table" and cstate.completedRibbon2 or {}
  s.prog = cc3ComputeProgression(cf, cstate, s.browseAll, difficultySpec(s.difficulty).medalIdx)
  s.numAvailTows = s.prog.numAvailTows
  s.kwLastMapName = "GlobeMovieFrame1"

  -- SelectionScreenMusic from KW TheaterOfWarTemplate (0x0046C09B -> Music_BaseBuilding_Unknown)
  s.currentSelectionMusic = (tows[1] and tows[1].selectionMusic ~= "" and tows[1].selectionMusic) or nil
  if s.currentSelectionMusic and game.music then
    if not game.music(s.currentSelectionMusic) then
      shell.ensureMusic()
    end
  else
    shell.ensureMusic()
  end

  -- Determine next playable mission & IsCampaignDone (0x00455499 / char 122 0x56ebc)
  local doneCount = 0
  local firstAvailNotDone = nil
  for _, m in ipairs(missions) do
    local stStr = s.prog.stateById[tostring(m.id or m.index)] or "Hidden"
    if stStr == "Done" then
      doneCount = doneCount + 1
    elseif stStr == "Avail" and not firstAvailNotDone then
      firstAvailNotDone = m
    end
  end
  s.isComplete = (#missions > 0) and (doneCount >= #missions) and (firstAvailNotDone == nil)
  local savedIdx = tonumber(cstate.nodMission or cstate.mission) or 0
  local savedM = (savedIdx >= 1 and savedIdx <= #missions) and missions[savedIdx] or nil
  if savedM and not s.isComplete then
    local savedSt = s.prog.stateById[tostring(savedM.id or savedIdx)]
    if savedSt == "Avail" then
      s.nextMission = savedM
    end
  end
  if not s.nextMission and not s.isComplete then
    s.nextMission = firstAvailNotDone or missions[1]
  end

  -- Native Commander Welcome Banner (CustomMap.Difficulty char 131 settled at 1-based frame 24 "_commanderDone")
  local cmdBanner = cm:child("Difficulty")
  if cmdBanner then
    if (cmdBanner.frames or 1) >= 24 then
      cmdBanner:gotoAndStop(24)
    end
    local prof = (game.currentProfile and game.currentProfile()) or "Commander"
    local welcome = widgets.formatCommander(prof, { "APT:WelcomeCommanderName", "APT:CommanderProfileName" }, "Commander")
    widgets.setText(cmdBanner, welcome, { shadow = true })
  end

  local contents = cm:child("Contents") or cm
  s.kwMapClip = contents:child("Map")
  s.kwTextClip = contents:child("Text")

  -- Settle native 13-button ListItem stagger clip (char 355 at depth 157) at frame 11 (0-based 10)
  local listClip = nil
  for _, c in ipairs(contents:children()) do
    if c.kind == "movieclip" and (c.name or "") == "" and c.depth == 157 then
      listClip = c
      break
    end
  end
  s.kwListClip = listClip
  s.kwListItems = {}
  if listClip then
    listClip.visible = true
    listClip.enabled = true
    listClip.alpha = 1.0
    if (listClip.frames or 1) >= 11 then
      listClip:gotoAndStop(11)
    end
    for i = 1, 13 do
      local itemClip = listClip:child(tostring(i))
      local m = missions[i]
      local mid = m and tostring(m.id or i) or tostring(i)
      local stStr = (m and s.prog.stateById[mid]) or "Hidden"
      local playable = (m ~= nil) and (stStr == "Done" or stStr == "Avail" or s.browseAll)
      local entry = kwWireNativeListItem(
        itemClip,
        m,
        playable,
        stStr,
        function()
          return s and s.selectedMission ~= nil and m ~= nil and tonumber(s.selectedMission.index) == tonumber(m.index)
        end,
        function(clickedM)
          kwNativeSelectMission(clickedM, false)
        end
      )
      if entry then
        s.kwListItems[i] = entry
      end
    end
  end

  -- Settle bottom NavBarAnim (char 123 frame 6 -> exposes Difficulty char 122)
  local navAnim = cm:child("NavBarAnim")
  if navAnim then
    if (navAnim.frames or 1) >= 6 then
      navAnim:gotoAndStop(6)
    end
    navAnim.alpha = 1.0
    s.kwNavBar = navAnim:child("Difficulty") or navAnim:child("NavBar")
  end

  -- Mount shared 16:9 letterboxed movie surface + subtitles for pre-mission IntroMovie playback
  mountFullScreenMovieOverlay(screen)

  local startMode = tostring(s.args.startMode or "")
  if startMode == "start_campaign" then
    local firstM = missions[1]
    kwNativeSelectMission(firstM, true)
    if firstM then
      kwPlaySelectedMission(firstM)
    end
  elseif startMode == "continue_campaign" then
    local contM = s.nextMission or missions[1]
    kwNativeSelectMission(contM, true)
    if contM then
      kwPlaySelectedMission(contM)
    end
  elseif startMode == "play_selected" and tonumber(s.args.selectMission) then
    local targetM = missions[tonumber(s.args.selectMission)]
    kwNativeSelectMission(targetM, true)
    if targetM then
      kwPlaySelectedMission(targetM)
    end
  elseif tonumber(s.args.selectMission) then
    local targetM = missions[tonumber(s.args.selectMission)]
    kwNativeSelectMission(targetM, s.args.instant ~= false)
  else
    -- Retail initial SelectMission state: unselected (-1) -> spinning 3D Nod Globe + equalizer + _noMission bottom bar
    kwNativeSelectMission(nil, not (s.args.animateOpen == true))
  end
end

-- ===================================================================================================
-- MODE B: C&C3: Tiberium Wars "missionselect" (TOW Theater Maps + Hotspots + MiniMap + Briefing)
-- ===================================================================================================

local TOW_BTN_STATES = {
  "UnavailUpState",
  "DoneDownState", "DoneSelectedOverState", "DoneSelectedUpState", "DoneSelectedDownState", "DoneOverState", "DoneUpState",
  "AvailSelectedOutState", "AvailSelectedDownState", "AvailSelectedOverState", "AvailSelectedUpState",
  "AvailDownState", "AvailRollOutTrans", "AvailOverState", "AvailUpState",
}

local function cc3MixedFaction(facKey)
  if facKey == "NOD" then
    return "Nod"
  elseif facKey == "Alien" then
    return "Alien"
  end
  return "Gdi"
end

local function setTowLogoFaction(clip, logoLabel, depth)
  if not clip or not clip.alive or (depth or 0) > 5 then
    return
  end
  if clip.kind == "movieclip" then
    local frames = clip.frames or 1
    if frames == 28 or frames == 30 then
      clip:gotoAndStop(logoLabel)
    end
    for _, c in ipairs(clip:children()) do
      setTowLogoFaction(c, logoLabel, (depth or 0) + 1)
    end
  end
end

local function settleTowStateClip(stateClip, showName, facKey, medalIdx)
  if not stateClip or not stateClip.alive then
    return
  end
  local logoLabel = "_" .. cc3MixedFaction(facKey)
  local frames = stateClip.frames or 1

  if showName == "DoneUpState" then
    -- Frame 2 is the settled completed medal frame (frames 3..33 are _newMedal shine animation)
    if frames >= 2 then
      stateClip:gotoAndStop(2)
    end
  elseif frames > 1 then
    -- e.g. AvailUpState (10 frames: places Handle at frame 2 and FactionLogo at frame 5..10)
    stateClip:gotoAndStop(frames)
  end

  -- Settle inner Handle / prong clips (_done at frame 15 on 54-frame AvailSelectedUpState prong clip, or last frame on 10/11/15-frame handles)
  for _, c in ipairs(stateClip:children()) do
    if c.kind == "movieclip" then
      local cf = c.frames or 1
      if not c:gotoAndStop("_done") then
        if c.name == "Handle" and cf > 1 then
          c:gotoAndStop(cf)
        elseif cf == 10 or cf == 11 or cf == 15 or cf == 54 then
          c:gotoAndStop(cf)
        end
      end
    end
  end

  setTowLogoFaction(stateClip, logoLabel, 0)

  -- Attach earned faction medal onto Done*State's PlaceHolder parent
  if showName:sub(1, 4) == "Done" then
    local ph = findDescendant(stateClip, "PlaceHolder", 4)
    if ph then
      ph.visible = false
      local host = ph.parent or stateClip
      local vFac = cc3MixedFaction(facKey)
      local mNum = math.max(1, math.min(3, tonumber(medalIdx) or 2))
      local isDown = (showName:find("Down", 1, true) ~= nil)
      local exportName = string.format("TowButtons:Medal%s%d%s", vFac, mNum, isDown and "_down" or "")
      local prev = host:child("cc3MedalArt")
      if prev and prev.alive then
        prev:remove()
      end
      local art = host:attach(exportName, "cc3MedalArt", 15)
      if not art and isDown then
        art = host:attach(string.format("TowButtons:Medal%s%d", vFac, mNum), "cc3MedalArt", 15)
      end
      if art then
        art.x = ph.x
        art.y = ph.y
      end
    end
  end
end

local function wireTowHotspot(tbClip, m, facKey, isDone, isAvail, medalIdx, isSelectedFn, onSelect, onHover)
  if not tbClip or not tbClip.alive then
    return nil
  end
  if not isAvail and not isDone then
    -- Retail CC3 "Hidden" state (0x00452DE3): missions whose prerequisites are not yet met are completely hidden
    tbClip.visible = false
    tbClip.enabled = false
    return nil
  end

  tbClip.visible = true
  tbClip.enabled = true
  tbClip.alpha = 1.0

  local logoLabel = "_" .. cc3MixedFaction(facKey)
  setTowLogoFaction(tbClip, logoLabel, 0)

  local params = tbClip:params() or {}
  local textPos = tostring(params.TextPosition or "RightCenter")
  local textWrap = tbClip:child("Text")
  if textWrap then
    textWrap.visible = true
    local lc = textWrap:child("LeftCenter")
    local rc = textWrap:child("RightCenter")
    local tc = textWrap:child("TopCenter")
    local bc = textWrap:child("BottomCenter")
    if lc then lc.visible = false end
    if rc then rc.visible = false end
    if tc then tc.visible = false end
    if bc then bc.visible = false end

    local marker = textWrap:child(textPos) or rc or lc
    local tbox = textWrap:child("TextBox")
    local isLeft = (textPos:find("Left", 1, true) ~= nil)
    if marker and tbox then
      -- Retail TowButtons char 164 (0x227b8): TextBox._x = position._x; TextBox._y = position._y;
      -- Vertical centering inside [-2,-2..140,73.05] is handled natively by CC3 W3DAptDisplayString (0x007812C8).
      tbox.x = marker.x
      tbox.y = marker.y
    end
    local tf = widgets.findText(tbox or textWrap, 3)
    if tf then
      tf.text = missionTitleOf(m) .. "&DropShadow"
      if marker and tbox and isLeft and s then
        s.cc3HotspotLabels = s.cc3HotspotLabels or {}
        s.cc3HotspotLabels[#s.cc3HotspotLabels + 1] = {
          tf = tf,
          tbox = tbox,
          baseX = marker.x,
          aligned = false,
        }
      end
    end
  end

  local st = { over = false, down = false }

  local function render()
    if not tbClip.alive then
      return
    end
    for _, nm in ipairs(TOW_BTN_STATES) do
      local c = tbClip:child(nm)
      if c then
        c.visible = false
      end
    end
    local sel = isSelectedFn and isSelectedFn() or false
    local showName
    if isDone then
      if st.down then
        showName = sel and "DoneSelectedDownState" or "DoneDownState"
      elseif st.over then
        showName = sel and "DoneSelectedOverState" or "DoneOverState"
      else
        showName = sel and "DoneSelectedUpState" or "DoneUpState"
      end
    else
      if st.down then
        showName = sel and "AvailSelectedDownState" or "AvailDownState"
      elseif st.over then
        showName = sel and "AvailSelectedOverState" or "AvailOverState"
      else
        showName = sel and "AvailSelectedUpState" or "AvailUpState"
      end
    end
    local target = tbClip:child(showName) or tbClip:child("AvailUpState")
    if target then
      target.visible = true
      settleTowStateClip(target, showName, facKey, medalIdx)
    end
  end

  local hit = tbClip:child("Bttn") or tbClip
  hit:on("enter", function()
    st.over = true
    widgets.playSound("TOW_MouseOverMissions", "Gui_ShellButtonHover")
    render()
    if onHover then onHover(true) end
  end)
  hit:on("leave", function()
    st.over = false
    st.down = false
    render()
    if onHover then onHover(false) end
  end)
  hit:on("press", function()
    st.down = true
    render()
  end)
  hit:on("releaseOutside", function()
    st.down = false
    st.over = false
    render()
    if onHover then onHover(false) end
  end)
  hit:on("click", function()
    st.down = false
    widgets.playSound("TOW_SelectMission", "Gui_ShellButtonClick")
    if onSelect then onSelect(m) end
    render()
  end)

  render()
  return {
    clip = tbClip,
    refresh = render,
    mission = m,
    isDone = isDone,
    isAvail = true,
  }
end

cc3BriefingMoviesOf = function(m)
  local out = {}
  if not m then
    return out
  end
  if type(m.briefingMovieFiles) == "table" then
    for _, f in ipairs(m.briefingMovieFiles) do
      if type(f) == "string" and f ~= "" then
        out[#out + 1] = f
      end
    end
  end
  if #out == 0 and type(m.briefingMovie) == "string" and m.briefingMovie ~= "" then
    out[1] = m.briefingMovie
  end
  return out
end

cc3IntroMoviesOf = function(m)
  local out = {}
  if not m then
    return out
  end
  if type(m.introMovieFiles) == "table" then
    for _, f in ipairs(m.introMovieFiles) do
      if type(f) == "string" and f ~= "" then
        out[#out + 1] = f
      end
    end
  end
  if #out == 0 and type(m.introMovieName) == "string" and m.introMovieName ~= "" then
    out[1] = m.introMovieName
  end
  return out
end

local function cc3RestoreTowMusic()
  if not s then
    return
  end
  local tow = s.currentTow
  if tow and tow.selectionMusic and tow.selectionMusic ~= "" and game.music then
    game.music(tow.selectionMusic)
  elseif s.currentSelectionMusic and s.currentSelectionMusic ~= "" and game.music then
    if not game.music(s.currentSelectionMusic) then
      require("cnc3.shell").ensureMusic()
    end
  else
    require("cnc3.shell").ensureMusic()
  end
end

local function cc3StopPipMovie()
  if not s then
    return
  end
  if s.playingPipMovie then
    s.playingPipMovie = false
    s.pipMovieQueue = nil
    s.pipMovieQueueIdx = 0
    if s.pipSurfaceClip and s.pipSurfaceClip.alive then
      s.pipSurfaceClip.surface = nil
    end
    s.pipSurfaceClip = nil
    if game.stopMovie then
      game.stopMovie()
    end
    cc3RestoreTowMusic()
  end
end

local function cc3SetPipLogoFaction(pipMovie, facKey)
  if not pipMovie or not pipMovie.alive then
    return
  end
  local vFac = cc3MixedFaction(facKey)
  local settledFrame = (facKey == "NOD" and 20) or (facKey == "Alien" and 30) or 10
  for _, c in ipairs(pipMovie:children()) do
    if c.kind == "movieclip" and c.name == "" and (c.frames or 1) == 30 then
      if not c:gotoAndStop(settledFrame) then
        c:gotoAndStop(vFac)
      end
    end
  end
end

local function cc3ShowPipLogo()
  if not s then
    return
  end
  cc3StopPipMovie()
  local pipMovie = s.cc3PipMovie
  if pipMovie and pipMovie.alive then
    if not pipMovie:gotoAndStop(27) then
      pipMovie:gotoAndStop("_logo")
    end
    cc3SetPipLogoFaction(pipMovie, s.faction)
    local replayClip = pipMovie:child("ReplayMovie")
    if replayClip then
      replayClip.visible = false
    end
  end
end

local cc3PlayBriefingMovie

local function cc3ShowPipText(m, allowReplay)
  if not s or not m then
    cc3ShowPipLogo()
    return
  end
  cc3StopPipMovie()
  local pipMovie = s.cc3PipMovie
  if not pipMovie or not pipMovie.alive then
    return
  end
  if not pipMovie:gotoAndStop(47) then
    pipMovie:gotoAndStop("_text")
  end
  cc3SetPipLogoFaction(pipMovie, s.faction)

  local brief = missionBriefingOf(m)
  for _, c in ipairs(pipMovie:children()) do
    if c.kind == "text" then
      c.text = brief
    end
  end

  local replayClip = pipMovie:child("ReplayMovie")
  if replayClip then
    local mvFiles = cc3BriefingMoviesOf(m)
    local showReplay = (allowReplay == true) and (#mvFiles > 0)
    if showReplay then
      widgets.button(replayClip, widgets.str("$VIDEO:Play", "PLAY"), function()
        if s and s.selectedMission then
          cc3PlayBriefingMovie(s.selectedMission, true)
        end
      end, { visible = true, enabled = true })
    else
      replayClip.visible = false
      replayClip.enabled = false
    end
  end
end

local CC3_SUBTITLE_Y = 700
local CC3_SUBTITLE_FONT = 16

local function cc3EstimateSubtitleWidth(str, fontSize)
  local w = 0
  local i, len = 1, #(str or "")
  while i <= len do
    local b = str:byte(i)
    local step = (b >= 0xF0 and 4) or (b >= 0xE0 and 3) or (b >= 0xC0 and 2) or 1
    w = w + ((step >= 3) and (fontSize * 1.02) or (fontSize * 0.58))
    i = i + step
  end
  return math.max(24, w)
end

local function cc3HideMovieSubtitle()
  if not s then
    return
  end
  s.cc3CurSubtitle = nil
  if s.cc3SubBg and s.cc3SubBg.alive then
    s.cc3SubBg.visible = false
  end
  if s.cc3SubLbl then
    s.cc3SubLbl.setVisible(false)
  end
end

local function cc3UpdateMovieSubtitle(mv)
  if not s or not s.cc3SubLbl then
    return
  end
  if not (mv and mv.playing) or mv.showSubtitles == false or not s.cc3MovieSubtitles or #s.cc3MovieSubtitles == 0 then
    cc3HideMovieSubtitle()
    return
  end
  local sec = tonumber(mv.seconds) or 0
  local active = nil
  for _, sub in ipairs(s.cc3MovieSubtitles) do
    if sec >= sub.startTime and sec < sub.endTime then
      active = sub.text
    end
  end
  if active then
    active = tostring(active):gsub("^%*%s*", "")
  end
  if not active or active == "" then
    cc3HideMovieSubtitle()
    return
  end
  if s.cc3CurSubtitle ~= active then
    s.cc3CurSubtitle = active
    s.cc3SubLbl.setText(active)
  end
  local tw = cc3EstimateSubtitleWidth(active, CC3_SUBTITLE_FONT)
  local boxW = math.min(980, tw + 20)
  if s.cc3SubBg and s.cc3SubBg.alive then
    s.cc3SubBg.x = 512 - boxW * 0.5
    s.cc3SubBg.y = CC3_SUBTITLE_Y
    s.cc3SubBg.scaleX = boxW / 100.0
    s.cc3SubBg.scaleY = 26 / 100.0
    s.cc3SubBg.visible = true
  end
  if s.cc3SubLbl.clip and s.cc3SubLbl.clip.alive then
    s.cc3SubLbl.clip.x = math.max(24, 512 - tw * 0.5)
    s.cc3SubLbl.clip.y = CC3_SUBTITLE_Y + 3
  end
  s.cc3SubLbl.setVisible(true)
end

cc3StartFullScreenMovie = function(mvList, kind, onDone)
  local queue = type(mvList) == "table" and mvList or ((type(mvList) == "string" and mvList ~= "") and { mvList } or {})
  if not s or #queue == 0 or not s.cc3MovieSurface or not s.cc3MovieSurface.alive then
    if onDone then onDone() end
    return false
  end
  cc3StopPipMovie()
  local startIdx = nil
  for i, fn in ipairs(queue) do
    if game.playMovie and game.playMovie(fn) then
      startIdx = i
      break
    end
  end
  if not startIdx then
    if onDone then onDone() end
    return false
  end
  if game.music then
    game.music("")
  end
  if s.cc3MovieBackdrop and s.cc3MovieBackdrop.alive then
    s.cc3MovieBackdrop.visible = true
  end
  s.cc3MovieSurface.image = nil
  s.cc3MovieSurface.imageFits = false
  s.cc3MovieSurface.surface = "movie"
  s.cc3MovieSurface.visible = true
  if s.cc3MovieHit and s.cc3MovieHit.alive then
    s.cc3MovieHit.visible = true
    s.cc3MovieHit.enabled = true
  end
  cc3HideMovieSubtitle()
  s.cc3MovieSubtitles = (game.movieSubtitles and game.movieSubtitles(queue[startIdx])) or {}
  s.playingMovie = true
  s.movieQueue = queue
  s.movieQueueIdx = startIdx
  s.movieKind = kind or "briefing"
  s.onMovieFinished = onDone
  return true
end

cc3FinishFullScreenMovie = function()
  if not s or not s.playingMovie then
    return
  end
  s.playingMovie = false
  s.movieQueue = nil
  s.movieQueueIdx = 0
  s.cc3MovieSubtitles = nil
  local cb = s.onMovieFinished
  local kind = s.movieKind
  s.onMovieFinished = nil
  s.movieKind = nil
  if game.stopMovie then
    game.stopMovie()
  end
  cc3HideMovieSubtitle()
  if s.cc3MovieBackdrop and s.cc3MovieBackdrop.alive then
    s.cc3MovieBackdrop.visible = false
  end
  if s.cc3MovieSurface and s.cc3MovieSurface.alive then
    s.cc3MovieSurface.surface = nil
    s.cc3MovieSurface.visible = false
  end
  if s.cc3MovieHit and s.cc3MovieHit.alive then
    s.cc3MovieHit.visible = false
    s.cc3MovieHit.enabled = false
  end
  if kind ~= "intro" then
    cc3RestoreTowMusic()
  end
  if cb then
    cb()
  end
end

mountFullScreenMovieOverlay = function(screen)
  if not s or not screen or not screen.alive then
    return
  end
  s.cc3MovieBackdrop = widgets.rect(screen, 0, 0, 1024, 768, 0x000000, 1.0, 59995, "cc3BriefMovieBackdrop")
  if s.cc3MovieBackdrop then
    s.cc3MovieBackdrop.visible = false
  end
  s.cc3MovieSurface = widgets.rect(screen, 0, 96, 1024, 576, 0xFFFFFF, 1.0, 60000, "cc3BriefMovie")
  if s.cc3MovieSurface then
    s.cc3MovieSurface.image = nil
    s.cc3MovieSurface.visible = false
  end
  s.cc3MovieHit = widgets.rect(screen, 0, 0, 1024, 768, 0x000000, 0.001, 60010, "cc3BriefMovieHit")
  if s.cc3MovieHit then
    s.cc3MovieHit.visible = false
    s.cc3MovieHit.enabled = false
    s.cc3MovieHit:on("click", function()
      cc3FinishFullScreenMovie()
    end)
  end
  s.cc3SubBg = widgets.rect(screen, 200, CC3_SUBTITLE_Y, 100, 100, 0x000000, 0.72, 60020, "cc3BriefSubBg")
  if s.cc3SubBg then
    s.cc3SubBg.visible = false
  end
  s.cc3SubLbl = widgets.label(screen, "", 220, CC3_SUBTITLE_Y + 3, {
    size = CC3_SUBTITLE_FONT,
    color = 0xFFFFFF,
    outline = true,
    depth = 60021,
  })
  if s.cc3SubLbl then
    s.cc3SubLbl.setVisible(false)
  end
end

cc3PlayBriefingMovie = function(m, allowFullScreen)
  if not s or not m then
    return
  end
  local mvFiles = cc3BriefingMoviesOf(m)
  if #mvFiles == 0 then
    cc3ShowPipText(m, false)
    return
  end
  if m.briefingMovieFullScreen then
    if allowFullScreen == true then
      cc3StartFullScreenMovie(mvFiles, "briefing", function()
        if s and s.selectedMission and tonumber(s.selectedMission.index) == tonumber(m.index) then
          cc3ShowPipText(m, true)
        end
      end)
    else
      -- Full-screen pre-mission cutscenes (1280x720, BriefingMovieFullScreen=true) are NOT 192x192 adjutant PIP videos;
      -- show localized text briefing in PipMovie on hotspot selection and play full-screen on mission start (or Play click).
      cc3ShowPipText(m, true)
    end
    return
  end

  -- PIP small adjutant talking-head briefing movie (192x192, BriefingMovieFullScreen=false) inside PipMovie frame 28 (_movie)
  cc3StopPipMovie()
  local pipMovie = s.cc3PipMovie
  if not pipMovie or not pipMovie.alive then
    return
  end
  if not pipMovie:gotoAndStop(28) then
    pipMovie:gotoAndStop("_movie")
  end
  local innerPip = findDescendant(pipMovie, "PipMovie", 3)
  local startIdx = nil
  if innerPip and game.playMovie then
    for i, fn in ipairs(mvFiles) do
      if game.playMovie(fn) then
        startIdx = i
        break
      end
    end
  end
  if innerPip and startIdx then
    innerPip.surface = "movie"
    s.playingPipMovie = true
    s.pipMovieQueue = mvFiles
    s.pipMovieQueueIdx = startIdx
    s.pipSurfaceClip = innerPip
    s.pipMovieMission = m
  else
    cc3ShowPipText(m, true)
  end
end

local function cc3PlaySelectedMission()
  if not s or not s.selectedMission then
    return
  end
  local m = s.selectedMission
  local fac = s.faction
  local diff = s.difficulty
  cc3StopPipMovie()
  local preMissionMovies = {}
  local seen = {}
  for _, fn in ipairs(cc3IntroMoviesOf(m)) do
    local key = string.lower(fn)
    if not seen[key] then
      seen[key] = true
      preMissionMovies[#preMissionMovies + 1] = fn
    end
  end
  if m.briefingMovieFullScreen then
    for _, fn in ipairs(cc3BriefingMoviesOf(m)) do
      local key = string.lower(fn)
      if not seen[key] then
        seen[key] = true
        preMissionMovies[#preMissionMovies + 1] = fn
      end
    end
  end
  if #preMissionMovies > 0 then
    cc3StartFullScreenMovie(preMissionMovies, "intro", function()
      launchCampaignMission(fac, m, diff)
    end)
    return
  end
  launchCampaignMission(fac, m, diff)
end

local function cc3SyncDifficultyLabel()
  if not s then
    return
  end
  if s.cc3DiffSpinTf and s.cc3DiffSpinTf.alive then
    s.cc3DiffSpinTf.text = difficultyLabel(s.difficulty) .. "&DropShadow"
  end
end

local cc3SelectMission

local function cc3SyncBottomNavBar()
  if not s or not s.cc3NavClip or not s.cc3NavClip.alive then
    return
  end
  local shell = require("cnc3.shell")
  local navClip = s.cc3NavClip
  navClip.visible = true
  navClip.alpha = 1.0

  if s.selectedMission ~= nil then
    -- Settled _showPlay bar (frame 31): Cancel | < Difficulty > | PlayMission
    if (navClip.frames or 1) >= 31 then
      navClip:gotoAndStop(31)
    else
      navClip:gotoAndStop("_showPlay")
    end
    s.cc3TowTitleTf = navClip:child("TowTitle") or s.cc3TowTitleTf
    if s.cc3TowTitleTf and s.cc3TowTitleTf.alive and s.currentTowTitle then
      s.cc3TowTitleTf.text = s.currentTowTitle .. "&DropShadow"
    end

    local diffBar = navClip:child("Difficulty")
    if diffBar then
      diffBar.visible = true
      diffBar.alpha = 1.0
      local cancelClip = diffBar:child("Cancel")
      if cancelClip then
        s.btnBack = widgets.button(cancelClip, widgets.str("$APT:Cancel", "CANCEL"), function()
          cc3SelectMission(nil)
        end, { visible = true, enabled = true })
      end
      local playClip = diffBar:child("PlayMission")
      if playClip then
        local playLabel = widgets.str("$APT:PlayMission", widgets.str("$GUI:Play", "PLAY"))
        s.btnPlay = widgets.button(playClip, playLabel, function()
          cc3PlaySelectedMission()
        end, { visible = true, enabled = true })
      end
      local arrowL = findDescendant(diffBar, "DifficultyArrow_L", 3)
      local arrowR = findDescendant(diffBar, "DifficultyArrow_R", 3)
      local spinParent = arrowL and arrowL.parent or nil
      s.cc3DiffSpinTf = spinParent and widgets.findText(spinParent:child("Text"), 2) or nil
      cc3SyncDifficultyLabel()
      if arrowL then
        widgets.button(arrowL, "", function()
          local idx = difficultySpec(s.difficulty).idx
          s.difficulty = DIFFICULTIES[((idx - 2) % 3) + 1].id
          cc3SyncDifficultyLabel()
        end, { isKick = true })
      end
      if arrowR then
        widgets.button(arrowR, "", function()
          local idx = difficultySpec(s.difficulty).idx
          s.difficulty = DIFFICULTIES[(idx % 3) + 1].id
          cc3SyncDifficultyLabel()
        end, { isKick = true })
      end
    end
  else
    -- Settled Main Bar (frame 14): MainMenu | IntelDatabase | Stats | SaveGame | LoadGame
    if (navClip.frames or 1) >= 14 then
      navClip:gotoAndStop(14)
    end
    s.cc3TowTitleTf = navClip:child("TowTitle") or s.cc3TowTitleTf
    if s.cc3TowTitleTf and s.cc3TowTitleTf.alive and s.currentTowTitle then
      s.cc3TowTitleTf.text = s.currentTowTitle .. "&DropShadow"
    end

    local mainBar = nil
    for _, c in ipairs(navClip:children()) do
      if c.kind == "movieclip" and c:child("MainMenu") then
        mainBar = c
        break
      end
    end
    if mainBar then
      mainBar.visible = true
      mainBar.alpha = 1.0
      local fromArgs = function()
        return { faction = s.faction, towPos = s.towPos }
      end

      local mmBtn = mainBar:child("MainMenu")
      if mmBtn then
        widgets.button(mmBtn, widgets.str("$APT:MainMenu", "MAIN MENU"), function()
          shell.go("main")
        end, { visible = true, enabled = true })
      end

      local idbBtn = mainBar:child("IntelDatabase")
      if idbBtn then
        widgets.button(idbBtn, widgets.str("$APT:IntelDatabase", "INTEL DATABASE"), function()
          shell.go("inteldatabase", { faction = s.faction, from = "campaign", fromArgs = fromArgs() })
        end, { visible = true, enabled = true })
      end

      local statsBtn = mainBar:child("Stats")
      if statsBtn then
        widgets.button(statsBtn, widgets.str("$APT:Stats", "STATS"), function()
          shell.go("profilestats", { tab = "campaign", from = "campaign", fromArgs = fromArgs() })
        end, { visible = true, enabled = true })
      end

      local saveBtn = mainBar:child("SaveGame")
      if saveBtn then
        widgets.button(saveBtn, widgets.str("$APT:SaveGame", "SAVE"), function()
          local saveM = nil
          for _, hs in ipairs(s.cc3Hotspots or {}) do
            if hs.isAvail and not hs.isDone then
              saveM = hs.mission
              break
            end
          end
          if not saveM and s.cc3Hotspots and s.cc3Hotspots[1] then
            saveM = s.cc3Hotspots[1].mission
          end
          local mIdx = (saveM and tonumber(saveM.index)) or 1
          shell.go("saveload", {
            mode = "save",
            tab = "campaign",
            saveType = "campaign",
            faction = s.faction,
            mission = mIdx,
            difficulty = s.difficulty,
            defaultName = saveM and string.format("%s - %s", s.faction, missionTitleOf(saveM)) or "",
            from = "campaign",
          })
        end, { visible = true, enabled = true })
      end

      local loadBtn = mainBar:child("LoadGame")
      if loadBtn then
        widgets.button(loadBtn, widgets.str("$APT:LoadGame", "LOAD"), function()
          shell.go("saveload", { mode = "load", tab = "campaign", from = "campaign" })
        end, { visible = true, enabled = true })
      end
    end
  end
end

cc3SelectMission = function(m)
  if not s then
    return
  end
  -- Clicking the already-selected hotspot unselects it (Campaign.tac OnTowBttn)
  if m and s.selectedMission and tonumber(s.selectedMission.index) == tonumber(m.index) then
    m = nil
  end
  s.selectedMission = m
  for _, hs in ipairs(s.cc3Hotspots or {}) do
    hs.refresh()
  end
  cc3SyncBottomNavBar()
  if m then
    cc3PlayBriefingMovie(m, false)
  else
    cc3ShowPipLogo()
  end
end

-- Evaluate mission completion & prerequisite graph for a faction across all TOWs
cc3ComputeProgression = function(cf, cstate, browseAll, defaultMedalIdx)
  local missions = (cf and cf.missions) or {}
  local tows = (cf and cf.tows) or {}
  local medals = type(cstate and cstate.completedMedals) == "table" and cstate.completedMedals or nil
  local unlockedLinear = unlockedMissionCount(cstate or {}, cf and cf.faction or "GDI", #missions, browseAll)

  local doneById = {}
  local medalById = {}
  local hasAnyMedal = false
  if medals then
    for mid, mv in pairs(medals) do
      local mNum = tonumber(mv) or 0
      if mNum >= 1 then
        doneById[tostring(mid)] = true
        medalById[tostring(mid)] = math.min(3, mNum)
        hasAnyMedal = true
      end
    end
  end
  if not hasAnyMedal and not browseAll then
    -- Fallback to linear unlocked count if profile has legacy linear progress without per-mission medals
    for _, m in ipairs(missions) do
      local mi = tonumber(m.index) or 1
      if mi < unlockedLinear and m.id and m.id ~= "" then
        doneById[m.id] = true
        medalById[m.id] = defaultMedalIdx or 2
      end
    end
  end

  local numAvailTows = 1
  local stateById = {}
  for tPos, tw in ipairs(tows) do
    local wantTowIdx = tonumber(tw.index) or tPos
    local towMissions = {}
    for _, m in ipairs(missions) do
      if tonumber(m.towIndex) == wantTowIdx then
        towMissions[#towMissions + 1] = m
      end
    end
    local towReachable = (tPos <= numAvailTows) or browseAll
    if not towReachable then
      for _, m in ipairs(towMissions) do
        if doneById[m.id] or ((tonumber(m.index) or 1) <= unlockedLinear) then
          towReachable = true
          numAvailTows = math.max(numAvailTows, tPos)
          break
        end
      end
    end

    local allRequiredDone = (#towMissions > 0)
    for spot0, m in ipairs(towMissions) do
      local mid = tostring(m.id or spot0)
      if doneById[mid] then
        stateById[mid] = "Done"
      else
        if m.requiredToCompleteTow ~= false then
          allRequiredDone = false
        end
        if browseAll then
          stateById[mid] = "Avail"
        elseif not towReachable then
          stateById[mid] = "Hidden"
        else
          local prereqOk = true
          for _, pre in ipairs(m.prerequisites or {}) do
            local p0 = tonumber(pre) or -1
            if p0 >= 0 then
              local preM = nil
              for _, cand in ipairs(towMissions) do
                if tonumber(cand.towMissionIndex) == p0 + 1 then
                  preM = cand
                  break
                end
              end
              if not preM then
                preM = towMissions[p0 + 1]
              end
              if preM and not doneById[tostring(preM.id or "")] then
                prereqOk = false
                break
              end
            end
          end
          stateById[mid] = prereqOk and "Avail" or "Hidden"
        end
      end
    end

    if towReachable and allRequiredDone and tPos < #tows then
      numAvailTows = math.max(numAvailTows, tPos + 1)
    end
  end

  if browseAll and #tows > 0 then
    numAvailTows = #tows
  end

  return {
    numAvailTows = math.max(1, math.min(math.max(1, #tows), numAvailTows)),
    stateById = stateById,
    medalById = medalById,
  }
end

local cc3LoadTow

local function cc3PreviewMiniMap(towPos)
  if not s or not s.cc3MiniMap or not s.cc3MiniMap.alive then
    return
  end
  local targetFrame = math.max(1, math.min(s.cc3MiniMap.frames or 1, tonumber(towPos) or s.towPos or 1))
  s.cc3MiniMap:gotoAndStop(targetFrame)
end

local function cc3LocalizeGoToTexts(goToClip)
  if not goToClip or not goToClip.alive then
    return
  end
  local label = widgets.str("$APT:GoTo", "GO TO")
  local bc = goToClip:child("ButtonContent")
  if bc then
    local tf = widgets.findText(bc, 3)
    if tf then
      tf.text = label
    end
  end
  local function walk(clip, depth)
    if not clip or not clip.alive or depth > 4 then
      return
    end
    for _, c in ipairs(clip:children()) do
      if c.kind == "text" then
        local raw = tostring(c.text or ""):gsub("[\r\n%s]+$", "")
        if raw == "GO TO" or raw == "$GoTo" or raw == label then
          c.text = label
        end
      elseif c.kind == "movieclip" then
        walk(c, depth + 1)
      end
    end
  end
  walk(goToClip, 0)
end

local function cc3CloseGoTo()
  if not s or not s.cc3GoTo or not s.cc3GoTo.alive then
    return
  end
  s.cc3GoToOpen = false
  if (s.numAvailTows or 1) <= 1 then
    s.cc3GoTo:gotoAndStop("_hide")
    s.cc3GoTo.visible = false
    return
  end
  s.cc3GoTo.visible = true
  if not s.cc3GoTo:gotoAndStop(9) then
    s.cc3GoTo:gotoAndStop("_up")
  end
  cc3LocalizeGoToTexts(s.cc3GoTo)
  cc3PreviewMiniMap(s.towPos)

  for _, c in ipairs(s.cc3GoTo:children()) do
    if c.kind == "button" then
      c:on("click", function()
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        if s and not s.cc3GoToOpen then
          -- Open GoTo popup at settled _over frame 20
          s.cc3GoToOpen = true
          if not s.cc3GoTo:gotoAndStop(20) then
            s.cc3GoTo:gotoAndStop("_over")
          end
          cc3LocalizeGoToTexts(s.cc3GoTo)

          -- Background dismiss button sits at depth 1 on frame 20, trigger button at depth 141
          for _, btn in ipairs(s.cc3GoTo:children()) do
            if btn.kind == "button" then
              btn:on("click", function()
                widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
                cc3CloseGoTo()
              end)
            end
          end

          local gf = s.cc3GoTo:child("GotoFrame")
          if gf then
            local tows = (s.cf and s.cf.tows) or {}
            local numAvail = math.max(1, math.min(6, math.min(#tows, s.numAvailTows or 1)))

            -- Resize GotoFrame middle & bottom to Location<numAvail> (MissionSelect.tac SetSize)
            local loc = gf:child("Location" .. tostring(numAvail))
            local bottom = gf:child("bottom")
            local middle = gf:child("middle")
            if middle and not s.cc3GoToBaseMidH then
              local _, my0, _, my1 = middle:localBounds()
              s.cc3GoToBaseMidH = (my0 and my1 and (my1 - my0) > 0.1) and (my1 - my0) or 9.3
              s.cc3GoToBaseMidScaleY = middle.scaleY or 1.0
            end
            if loc and bottom then
              bottom.y = loc.y
            end
            if loc and middle and s.cc3GoToBaseMidH then
              local wantH = math.max(1.0, loc.y - middle.y)
              middle.scaleY = (s.cc3GoToBaseMidScaleY or 1.0) * (wantH / s.cc3GoToBaseMidH)
            end

            for k = 0, 5 do
              local guide = gf:child("Location" .. tostring(k + 1))
              if guide then
                guide.visible = false
              end
              local b = gf:child(tostring(k))
              local tw = tows[k + 1]
              if b then
                if tw and (k + 1) <= numAvail then
                  local lbl = widgets.str(tw.displayNameKey, tw.displayName ~= "" and tw.displayName or ("TOW " .. tostring(k + 1)))
                  widgets.button(b, lbl, function()
                    cc3CloseGoTo()
                    cc3LoadTow(k + 1)
                  end, {
                    visible = true,
                    enabled = true,
                    onEnter = function()
                      cc3PreviewMiniMap(k + 1)
                    end,
                    onLeave = function()
                      cc3PreviewMiniMap(s and s.towPos or 1)
                    end,
                  })
                  local hitB = b:child("Bttn") or b
                  hitB:on("enter", function()
                    widgets.playSound("Gui_ShellButtonHover", "GuiShellButtonHover")
                    local ov = b:child("OverState")
                    local up = b:child("UpState")
                    if ov then ov.visible = true end
                    if up then up.visible = false end
                    cc3PreviewMiniMap(k + 1)
                  end)
                  hitB:on("leave", function()
                    local ov = b:child("OverState")
                    local dn = b:child("DownState")
                    local up = b:child("UpState")
                    if ov then ov.visible = false end
                    if dn then dn.visible = false end
                    if up then up.visible = true end
                    cc3PreviewMiniMap(s and s.towPos or 1)
                  end)
                else
                  b.visible = false
                  b.enabled = false
                end
              end
            end
          end
        end
      end)
    end
  end
end

cc3LoadTow = function(towPos)
  if not s or not s.cf then
    return
  end
  cc3StopPipMovie()
  local shell = require("cnc3.shell")
  local tows = s.cf.tows or {}
  local missions = s.cf.missions or {}
  local chosenPos = math.max(1, math.min(math.max(1, #tows), tonumber(towPos) or 1))
  s.towPos = chosenPos
  local tow = tows[chosenPos]
  s.currentTow = tow
  s.selectedMission = nil
  s.cc3HotspotLabels = {}

  if shell.setArgs then
    shell.setArgs({ faction = s.faction, towPos = chosenPos })
  end

  -- Retail Campaign.tac GetTowTitle(): localized Theater of War title ONLY (e.g. "Europe" / "欧洲")
  local towTitle = tow and widgets.str(tow.displayNameKey, tow.displayName ~= "" and tow.displayName or tow.id)
    or widgets.str(s.cf.displayNameKey, s.cf.displayName or s.faction)
  s.currentTowTitle = towTitle

  if tow and tow.selectionMusic and tow.selectionMusic ~= "" and game.music then
    game.music(tow.selectionMusic)
  end

  -- Collect missions belonging to this TOW
  local towMissions = {}
  if tow then
    local wantTowIdx = tonumber(tow.index) or chosenPos
    for _, m in ipairs(missions) do
      if tonumber(m.towIndex) == wantTowIdx then
        towMissions[#towMissions + 1] = m
      end
    end
    if #towMissions == 0 and tow.missionIndices then
      for _, rawMi in ipairs(tow.missionIndices) do
        local m = missions[tonumber(rawMi) or 1]
        if m then
          towMissions[#towMissions + 1] = m
        end
      end
    end
  else
    for _, m in ipairs(missions) do
      towMissions[#towMissions + 1] = m
    end
  end
  s.towMissions = towMissions

  -- 1. Load 4 TowContentLoader_Maps layers (_startMap, _endMap, _radarMap, _buttons)
  local aptSwf = tow and tostring(tow.aptTow or "") or ""
  local aptSwfLower = string.lower(aptSwf)
  s.cc3Hotspots = {}

  local function loadTowLayer(holder, labelName, vis)
    if not holder or not holder.alive then
      return nil
    end
    local target = holder:child("Replace") or holder
    if aptSwfLower ~= "" and target:loadMovie(aptSwfLower) then
      holder.visible = (vis ~= false)
      holder.alpha = 1.0
      target.visible = true
      target.alpha = 1.0
      target:gotoAndStop(labelName)
      hideDebugClips(target, 0)
      return target
    else
      holder.visible = false
      return nil
    end
  end

  if s.radarSweep and s.radarSweep.alive then
    loadTowLayer(s.radarSweep:child("StartMap"), "_startMap", true)
    loadTowLayer(s.radarSweep:child("RadarMap"), "_radarMap", false)
    loadTowLayer(s.radarSweep:child("EndMap"), "_endMap", true)
    local missionsWrap = s.radarSweep:child("Missions")
    if missionsWrap then
      missionsWrap.visible = true
      missionsWrap.alpha = 1.0
      local dbgTf = missionsWrap:child("Text")
      if dbgTf and dbgTf.kind == "text" then
        dbgTf.visible = false
      end
    end
    local btnHolder = missionsWrap and missionsWrap:child("Buttons") or nil
    local btnMovie = loadTowLayer(btnHolder, "_buttons", true)
    if btnMovie then
      local innerBtns = btnMovie:child("Buttons")
      if innerBtns then
        if not innerBtns:gotoAndStop("_revealAll") and (innerBtns.frames or 1) >= 61 then
          innerBtns:gotoAndStop(61)
        end
        innerBtns.visible = true
        innerBtns.alpha = 1.0
        local innerDbg = innerBtns:child("Text")
        if innerDbg and innerDbg.kind == "text" then
          innerDbg.visible = false
        end
        hideDebugClips(innerBtns, 0)

        for spotIdx = 0, 5 do
          local tb = innerBtns:child(tostring(spotIdx))
          if tb then
            -- Note: m.towMissionIndex from C++ is 1-based (1..N), whereas APT TowButton names are 0-based ("0".."5")
            local matchedM = nil
            for _, m in ipairs(towMissions) do
              if tonumber(m.towMissionIndex) == spotIdx + 1 then
                matchedM = m
                break
              end
            end
            if not matchedM then
              matchedM = towMissions[spotIdx + 1]
            end
            if matchedM then
              local mIdx = tonumber(matchedM.index) or 1
              local mid = tostring(matchedM.id or "")
              local stStr = (s.prog and s.prog.stateById[mid]) or "Avail"
              local isDone = (stStr == "Done")
              local isAvail = isDone or (stStr == "Avail")
              local medalIdx = (s.prog and s.prog.medalById[mid]) or difficultySpec(s.difficulty).medalIdx
              local hs = wireTowHotspot(
                tb,
                matchedM,
                s.faction,
                isDone,
                isAvail,
                medalIdx,
                function()
                  return s and s.selectedMission and tonumber(s.selectedMission.index) == mIdx
                end,
                function(clickedM)
                  cc3SelectMission(clickedM)
                end,
                function(hoverOn)
                  -- Retail Campaign.tac RollOverTowBttn / RollOutTowBttn: preview briefing text ONLY when unselected
                  if not s or s.selectedMission ~= nil then
                    return
                  end
                  if hoverOn then
                    cc3ShowPipText(matchedM, false)
                  else
                    cc3ShowPipLogo()
                  end
                end
              )
              if hs then
                s.cc3Hotspots[#s.cc3Hotspots + 1] = hs
              end
            else
              tb.visible = false
              tb.enabled = false
            end
          end
        end
      end
    end
  end

  -- 2. Update PipMiniMap (towminimapgdi / towminimapnod / towminimapalien) + GoTo Act switcher
  if s.cc3MiniMap and s.cc3MiniMap.alive then
    local mmSwf = (s.faction == "NOD" and "towminimapnod")
      or (s.faction == "Alien" and "towminimapalien")
      or "towminimapgdi"
    if s.cc3MiniMap:loadMovie(mmSwf) then
      s.cc3MiniMap.visible = true
      s.cc3MiniMap.alpha = 1.0
      local targetFrame = math.max(1, math.min(s.cc3MiniMap.frames or 1, chosenPos))
      s.cc3MiniMap:gotoAndStop(targetFrame)
    end
  end

  cc3CloseGoTo()

  -- 3. Default state on entering a Theater of War: unselected (5-button Main Bar + glowing faction emblem in PipMovie),
  -- unless s.preferredMissionIdx was explicitly requested via args.selectMission.
  cc3SyncBottomNavBar()
  cc3ShowPipLogo()

  if s.preferredMissionIdx then
    local wantIdx = s.preferredMissionIdx
    s.preferredMissionIdx = nil
    for _, hs in ipairs(s.cc3Hotspots or {}) do
      if hs.mission and tonumber(hs.mission.index) == wantIdx then
        cc3SelectMission(hs.mission)
        break
      end
    end
  end
end

local function cc3SwitchFaction(facKey, explicitTowPos, selectMissionIdx)
  if not s then
    return
  end
  local fk = normalizeFactionKey(facKey)
  local cf = findCampaignByFaction(s.allCampaigns, fk)
  if not cf then
    return
  end
  s.faction = normalizeFactionKey(cf.faction)
  s.cf = cf
  local missions = cf.missions or {}
  local tows = cf.tows or {}
  s.unlockedCount = unlockedMissionCount(s.cstate, s.faction, #missions, s.browseAll)
  s.prog = cc3ComputeProgression(cf, s.cstate, s.browseAll, difficultySpec(s.difficulty).medalIdx)
  s.numAvailTows = s.prog.numAvailTows

  local startTowPos = tonumber(explicitTowPos)
  if not startTowPos then
    if selectMissionIdx then
      for tPos, tw in ipairs(tows) do
        local twIdx = tonumber(tw.index) or tPos
        for _, m in ipairs(missions) do
          if tonumber(m.towIndex) == twIdx and tonumber(m.index) == selectMissionIdx then
            startTowPos = tPos
            break
          end
        end
      end
    end
    startTowPos = startTowPos or s.numAvailTows
  end
  startTowPos = math.max(1, math.min(math.max(1, #tows), startTowPos))
  s.preferredMissionIdx = selectMissionIdx

  cc3LoadTow(startTowPos)
end

local function setupCc3MissionSelect(screen)
  hideDebugClips(screen, 0)
  local shell = require("cnc3.shell")
  shell.title(screen)

  local radarSweep = screen:child("RadarSweep") or screen
  if radarSweep ~= screen and (radarSweep.frames or 1) >= 100 then
    radarSweep:gotoAndStop(100) -- "_done"
    -- Settle RadarSweep's 60-frame initial flash wipe sprite (character 64 at depth 17) to its stopped end frame (40)
    for _, c in ipairs(radarSweep:children()) do
      if c.kind == "movieclip" and c.name == "" and (c.frames or 1) == 60 then
        c:gotoAndStop(40)
      end
    end
  end
  hideDebugClips(radarSweep, 0)
  s.radarSweep = radarSweep

  s.allCampaigns = (game.campaigns and game.campaigns()) or {}
  s.cstate = (game.campaignState and game.campaignState()) or {}
  s.browseAll = (s.args.unlockAll == true)
  s.difficulty = normalizeDifficulty(s.args.difficulty or s.cstate.difficulty or "medium")

  -- Locate PipWindows (PipMiniMap & PipMovie) and bottom nav clip (depth 33, character 95)
  local pipWin = radarSweep:child("PipWindows")
  if pipWin then
    if (pipWin.frames or 1) >= 2 then
      pipWin:gotoAndStop(2)
    end
    pipWin.visible = true
    pipWin.alpha = 1.0
    local pipDbg = pipWin:child("Text")
    if pipDbg and pipDbg.kind == "text" then
      pipDbg.visible = false
    end
    local pipMini = pipWin:child("PipMiniMap")
    if pipMini then
      if (pipMini.frames or 1) >= 10 then
        pipMini:gotoAndStop(10)
      end
      pipMini.visible = true
      pipMini.alpha = 1.0
      s.cc3MiniMap = pipMini:child("MiniMap")
      s.cc3GoTo = pipMini:child("GoTo")
    end
    s.cc3PipMovie = pipWin:child("PipMovie")
    if s.cc3PipMovie then
      s.cc3PipMovie.visible = true
      s.cc3PipMovie.alpha = 1.0
    end
  end

  for _, c in ipairs(radarSweep:children()) do
    if c.kind == "movieclip" and c:child("TowTitle") then
      s.cc3NavClip = c
      break
    end
  end

  -- Fullscreen 16:9 letterboxed movie surface + backdrop + subtitles for Briefing / Intro FMV playback
  mountFullScreenMovieOverlay(screen)

  local startFaction = s.args.faction or (s.cstate.faction ~= "" and s.cstate.faction) or "GDI"
  cc3SwitchFaction(startFaction, tonumber(s.args.towPos), tonumber(s.args.selectMission))
end

-- ===================================================================================================
-- MODE C: Shared "missionsummary" (Summary / Objectives / Intel / Stats + Medals & Postgame)
-- ===================================================================================================

local SUMMARY_TABS = {
  { id = "summary",    label = "Summary",    aptLabel = "_stats" },
  { id = "objectives", label = "Objectives", aptLabel = "_primary" },
  { id = "intel",      label = "Intel",      aptLabel = "_intel" },
  { id = "stats",      label = "Stats",      aptLabel = "_stats" },
}

local function formatClock(seconds)
  local sec = math.max(0, math.floor((tonumber(seconds) or 0) + 0.5))
  return string.format("%d:%02d", math.floor(sec / 60), sec % 60)
end

local function summaryAttachAwards(msScreen, facKey, diffId, showRibbon1, showRibbon2)
  if not msScreen or not msScreen.alive then
    return
  end
  local medalClip = msScreen:child("Medal")
  local diffClip = msScreen:child("Difficulty")
  if diffClip and diffClip.alive then
    diffClip:gotoAndStop("_show")
    local tf = widgets.findText(diffClip, 4)
    if tf then
      tf.text = difficultyLabel(diffId)
    end
  end
  if medalClip and medalClip.alive then
    if showRibbon2 then
      medalClip:gotoAndStop("_showRibbon2")
    elseif showRibbon1 then
      medalClip:gotoAndStop("_showRibbon1")
    else
      medalClip:gotoAndStop("_showMedal")
    end
    if s.sumMedalAttach and s.sumMedalAttach.alive then
      s.sumMedalAttach:remove()
    end
    if s.sumRib1Attach and s.sumRib1Attach.alive then
      s.sumRib1Attach:remove()
    end
    if s.sumRib2Attach and s.sumRib2Attach.alive then
      s.sumRib2Attach:remove()
    end
    local exportFac = (facKey == "NOD" and "NOD") or (facKey == "Alien" and "Alien") or "GDI"
    local mIdx = difficultySpec(diffId).medalIdx
    s.sumMedalAttach = medalClip:attach("Medal" .. exportFac .. tostring(mIdx), "medalArt", 20)
    if showRibbon1 then
      s.sumRib1Attach = medalClip:attach("Ribbon" .. exportFac .. "1", "rib1Art", 21)
      if s.sumRib1Attach then s.sumRib1Attach.y = 78 end
    end
    if showRibbon2 then
      s.sumRib2Attach = medalClip:attach("Ribbon" .. exportFac .. "2", "rib2Art", 22)
      if s.sumRib2Attach then s.sumRib2Attach.y = 112 end
    end
  end
end

local function summaryContinueAction()
  if not s then
    return
  end
  local shell = require("cnc3.shell")
  if s.won == true and s.missionIdx < s.totalMissions and s.cf and s.cf.missions then
    local nextM = nil
    for _, m in ipairs(s.cf.missions) do
      if tonumber(m.index) == s.missionIdx + 1 then
        nextM = m
        break
      end
    end
    if nextM then
      if widgets.kwCampaignUiActive and widgets.kwCampaignUiActive() then
        shell.go("campaign", {
          faction = s.faction,
          selectMission = tonumber(nextM.index),
          difficulty = s.difficulty,
          startMode = "play_selected",
          instant = true,
        })
        return
      end
      launchCampaignMission(s.faction, nextM, s.difficulty)
      return
    end
  end
  shell.go("campaign", { faction = s.faction, lostGame = (s.won == false) })
end

local function summaryReplayAction()
  if not s or not s.missionObj then
    return
  end
  launchCampaignMission(s.faction, s.missionObj, s.difficulty)
end

local function summaryBackAction()
  if not s then
    return
  end
  local shell = require("cnc3.shell")
  shell.go("campaign", { faction = s.faction, lostGame = (s.won == false) })
end

local function summaryWireNativeFrameButtons(msScreen)
  if not msScreen or not msScreen.alive then
    return
  end
  local shell = require("cnc3.shell")
  -- Hide native template guides & section headers underneath our unified tab content panel
  local sp = msScreen:child("StatsPage")
  if sp then
    sp.visible = false
  end
  for _, c in ipairs(msScreen:children()) do
    if c.kind == "text" then
      c.text = ""
      c.visible = false
    elseif c.kind == "movieclip" and c.name == "" and (c.depth >= 780 and c.depth <= 835) then
      c.visible = false
    end
  end

  local nextBtn = findDescendant(msScreen, "Next", 3)
  local contBtn = findDescendant(msScreen, "Continue", 3) or findDescendant(msScreen, "Done", 3)
  local backBtn = findDescendant(msScreen, "Back", 3)
  local saveBtn = findDescendant(msScreen, "Save", 3)

  if nextBtn then
    widgets.button(nextBtn, "$Continue", summaryContinueAction, { visible = true, enabled = true })
  end
  if contBtn then
    widgets.button(contBtn, "$Continue", summaryContinueAction, { visible = true, enabled = true })
  end
  if backBtn then
    widgets.button(backBtn, "$Back", summaryBackAction, { visible = true, enabled = true })
  end
  if saveBtn then
    widgets.button(saveBtn, "$Save", function()
      if game.saveCampaignSlot then
        local slotName = string.format("%s - %s", s.faction, s.sumMissionTitle)
        game.saveCampaignSlot(slotName, s.faction, s.missionIdx, s.difficulty)
        dialogs.notify("Campaign progress saved.")
      elseif shell.has("saveload") then
        shell.go("saveload", { mode = "save", gameType = "Campaign" })
      end
    end, { visible = true, enabled = true })
  end
end

local function summarySelectTab(tabId)
  if not s or not s.msScreen or not s.msScreen.alive then
    return
  end
  s.summaryTab = tabId
  local tabSpec = SUMMARY_TABS[1]
  for _, ts in ipairs(SUMMARY_TABS) do
    if ts.id == tabId then
      tabSpec = ts
      break
    end
  end

  s.msScreen:gotoAndStop(tabSpec.aptLabel)
  summaryWireNativeFrameButtons(s.msScreen)
  if s.sumBackFallback and s.sumBackFallback.alive then
    s.sumBackFallback.visible = (tabSpec.aptLabel == "_stats")
  end

  if s.won ~= false then
    local rib1 = (s.hasAllBonus == true) or (not s.hasRuntimeObjectives and tabId == "objectives")
    local rib2 = (s.hasNewIntel == true) or (not s.hasRuntimeObjectives and tabId == "intel")
    summaryAttachAwards(s.msScreen, s.faction, s.difficulty, rib1, rib2)
  end

  local th = widgets.theme()
  for _, tp in ipairs(s.sumTabPills or {}) do
    local act = (tp.id == tabId)
    tp.clip:clearLines()
    tp.bg.image = string.format("color:%06x", act and th.bgSelected or th.bgAlt)
    tp.bg.imageFits = true
    tp.lbl.setColor(act and th.gold or th.text)
    widgets.drawBorder(tp.clip, 0, 0, tp.w, 26, act and th.accentBright or th.borderDim, act and 1.4 or 1.0)
  end

  if not s.sumList then
    return
  end

  local rows = {}
  local m = s.missionObj

  if tabId == "summary" then
    rows[#rows + 1] = { isHeader = true, cols = { "=== MISSION OVERVIEW ===", "" }, color = th.gold }
    rows[#rows + 1] = { cols = { "Mission", s.sumMissionTitle }, colColors = { th.textDim, th.textBright }, disabled = true }
    rows[#rows + 1] = { cols = { "Faction / Theater", string.format("%s  —  %s", s.faction, s.sumActTitle) }, colColors = { th.textDim, widgets.factionInfo(s.faction).color }, disabled = true }
    rows[#rows + 1] = { cols = { "Difficulty", difficultyLabel(s.difficulty) }, colColors = { th.textDim, th.gold }, disabled = true }
    rows[#rows + 1] = { cols = { "Status", s.outcomeBanner }, colColors = { th.textDim, s.won == false and th.accentBright or th.gold }, disabled = true }
    if s.hasRuntimeObjectives then
      rows[#rows + 1] = { cols = { "Primary Objectives", string.format("%d / %d", s.primDone or 0, s.primTotal or 0) }, colColors = { th.textDim, th.textBright }, disabled = true }
      rows[#rows + 1] = { cols = { "Bonus Objectives", (s.bonusTotal or 0) > 0 and string.format("%d / %d", s.bonusDone or 0, s.bonusTotal or 0) or "0 / 0" }, colColors = { th.textDim, s.hasAllBonus and th.gold or th.textBright }, disabled = true }
      rows[#rows + 1] = { cols = { "New Intel Gathered", tostring(s.newIntelCount or 0) }, colColors = { th.textDim, (s.newIntelCount or 0) > 0 and th.gold or th.textBright }, disabled = true }
    else
      rows[#rows + 1] = { cols = { "Objectives Recorded", tostring(m and #(m.objectives or {}) or 0) }, colColors = { th.textDim, th.textBright }, disabled = true }
    end
    rows[#rows + 1] = { cols = { "Faction Intel Entries", tostring(#(s.relatedIntel or {})) }, colColors = { th.textDim, th.textBright }, disabled = true }
    rows[#rows + 1] = { isHeader = true, cols = { "=== TACTICAL BRIEFING ===", "" }, color = th.gold }
    local brief = missionBriefingOf(m)
    for _, ln in ipairs(wrapTextLines(brief ~= "" and brief or "No briefing transcript recorded.", 66)) do
      rows[#rows + 1] = { cols = { ln, "" }, colColors = { th.text, th.text }, disabled = true }
    end

  elseif tabId == "objectives" then
    if s.hasRuntimeObjectives and s.lastObjectives and #s.lastObjectives > 0 then
      local prim, bon = {}, {}
      for _, o in ipairs(s.lastObjectives) do
        if o.bonus then bon[#bon + 1] = o else prim[#prim + 1] = o end
      end
      local function emitRuntimeGroup(headerText, list)
        if #list == 0 then return end
        rows[#rows + 1] = { isHeader = true, cols = { headerText, "STATUS" }, color = th.gold }
        for idx, o in ipairs(list) do
          local rawKey = (o.title and o.title ~= "") and o.title or (o.description or "")
          local txt = widgets.str(rawKey, rawKey)
          local stStr, stCol
          if o.status == "completed" then
            stStr, stCol = "[COMPLETED]", th.gold
          elseif o.status == "failed" then
            stStr, stCol = "[FAILED]", th.accentBright
          else
            stStr, stCol = "[INCOMPLETE]", th.textDim
          end
          local ord = tonumber(o.ordinal) or idx
          rows[#rows + 1] = {
            cols = { string.format("%02d. %s", ord, txt), stStr },
            colColors = { th.textBright, stCol },
            disabled = true,
          }
        end
      end
      emitRuntimeGroup("=== PRIMARY OBJECTIVES ===", prim)
      emitRuntimeGroup("=== BONUS OBJECTIVES ===", bon)
    else
      rows[#rows + 1] = { isHeader = true, cols = { "=== MISSION OBJECTIVES ===", "STATUS" }, color = th.gold }
      local objs = (m and m.objectives) or {}
      if #objs > 0 then
        for idx, rawObj in ipairs(objs) do
          local txt = widgets.str(rawObj, rawObj)
          local stStr = (s.won == true) and "[COMPLETED]" or ((s.won == false) and "[INCOMPLETE]" or "[ASSIGNED]")
          local stCol = (s.won == true) and th.gold or ((s.won == false) and th.accentBright or th.text)
          rows[#rows + 1] = {
            cols = { string.format("%d. %s", idx, txt), stStr },
            colColors = { th.textBright, stCol },
            disabled = true,
          }
        end
      else
        rows[#rows + 1] = {
          cols = { "1. Complete all tactical directives in " .. s.sumMissionTitle, (s.won == true) and "[COMPLETED]" or "[ACTIVE]" },
          colColors = { th.textBright, th.gold },
          disabled = true,
        }
      end
    end

  elseif tabId == "intel" then
    rows[#rows + 1] = { isHeader = true, cols = { "=== RELATED INTELLIGENCE ARCHIVES ===", "CATEGORY" }, color = th.gold }
    for _, ie in ipairs(s.relatedIntel or {}) do
      local tag = ie.newlyAcquired and "[NEWLY ACQUIRED] " or (ie.unlocked and "[UNLOCKED] " or "[ARCHIVE] ")
      rows[#rows + 1] = {
        cols = { tag .. tostring(ie.title or ie.entryId), tostring(ie.catTitle or ie.categoryId) },
        colColors = { (ie.newlyAcquired or ie.unlocked) and th.gold or th.textBright, th.textDim },
        disabled = true,
      }
      if ie.header and ie.header ~= "" and ie.header ~= ie.title then
        rows[#rows + 1] = {
          cols = { "    " .. tostring(ie.header), "" },
          colColors = { th.text, th.textDim },
          disabled = true,
        }
      end
    end
    if #(s.relatedIntel or {}) == 0 then
      rows[#rows + 1] = { cols = { "No faction intelligence entries found.", "" }, disabled = true }
    end

  elseif tabId == "stats" then
    rows[#rows + 1] = { isHeader = true, cols = { "=== COMBAT & ECONOMY STATISTICS ===", "VALUE" }, color = th.gold }
    local pg = s.postgame
    local me = nil
    if pg and type(pg.players) == "table" then
      for _, p in ipairs(pg.players) do
        if p["local"] then me = p; break end
      end
      if not me then me = pg.players[1] end
    end
    local st = (me and me.stats) or {}
    local dur = (pg and tonumber(pg.length)) or 0
    local statPairs = {
      { "Session Duration", dur > 0 and formatClock(dur) or "--:--" },
      { "Units Built", tostring(tonumber(st.unitsBuilt) or 0) },
      { "Enemy Units Killed", tostring(tonumber(st.unitsKilled) or 0) },
      { "Units Lost", tostring(tonumber(st.unitsLost) or 0) },
      { "Unit Kill / Loss Ratio", string.format("%.2f", (tonumber(st.unitsKilled) or 0) / math.max(1, tonumber(st.unitsLost) or 0)) },
      { "Structures Built", tostring(tonumber(st.structuresBuilt) or 0) },
      { "Enemy Structures Destroyed", tostring(tonumber(st.structuresKilled) or 0) },
      { "Structures Lost", tostring(tonumber(st.structuresLost) or 0) },
      { "Structures Captured", tostring(tonumber(st.structuresCaptured) or 0) },
      { "Resources Harvested", "$" .. tostring(tonumber(st.moneyEarned) or 0) },
      { "Resources Spent", "$" .. tostring(tonumber(st.moneySpent) or 0) },
    }
    for _, sp in ipairs(statPairs) do
      rows[#rows + 1] = {
        cols = { sp[1], sp[2] },
        colColors = { th.text, th.gold },
        disabled = true,
      }
    end
  end

  s.sumList.scrollOffset = 0
  s.sumList:setItems(rows, nil)
end

-- ===================================================================================================
-- Retail KW 1.2 Native 4-Step MissionSummary.apt (_stats -> _primary -> _secondary -> _intel)
-- (KW 1.2 0x004684E7, 0x0045DBC4, 0x0045DE28, 0x0045582C, 0x0046848C, 0x01657580..0x016576B9)
-- ===================================================================================================

local KW_SUMMARY_STEPS = {
  { idx = 1, id = "stats",     frame = 1,  label = "_stats",     titleKey = "$APT:MissionSummaryTitle",    fallback = "Mission Summary" },
  { idx = 2, id = "primary",   frame = 10, label = "_primary",   titleKey = "$APT:PrimaryObjectivesTitle", fallback = "Primary Objectives" },
  { idx = 3, id = "secondary", frame = 20, label = "_secondary", titleKey = "$APT:BonusObjectivesTitle",   fallback = "Bonus Objectives" },
  { idx = 4, id = "intel",     frame = 30, label = "_intel",     titleKey = "$APT:NewIntelGathered",       fallback = "New Intel Gathered" },
}

local function kwFormatSessionClock(seconds)
  local sec = math.max(0, math.floor((tonumber(seconds) or 0) + 0.5))
  local days = math.floor(sec / 86400)
  local hours = math.floor((sec % 86400) / 3600)
  local mins = math.floor((sec % 3600) / 60)
  local secs = sec % 60
  if days > 0 then
    return string.format("%02d:%02d:%02d:%02d", days, hours, mins, secs)
  end
  return string.format("%02d:%02d:%02d", hours, mins, secs)
end

local function kwTryCsfString(rawKey)
  if not rawKey or rawKey == "" then
    return nil
  end
  local clean = tostring(rawKey):gsub("^%$", "")
  local val = ui.string and ui.string(clean) or nil
  if type(val) == "string" and val ~= "" and val ~= clean and val ~= ("$" .. clean) then
    return val
  end
  return nil
end

local function kwSummaryContinueAction()
  if not s then
    return
  end
  local shell = require("cnc3.shell")
  -- Retail Campaign.apt OnBttnContinueCampaign (0x3b80) + KW 1.2 OnMissionSummaryComplete (0x0046848C):
  -- If player beat the frontier campaign mission and has not just completed mission 13/13, advance straight into next mission;
  -- otherwise (replaying an earlier completed mission, or just completed 13/13) return to SelectMission.
  if s.kwSumWonLastAvail and (not s.kwSumJustCompleted) and s.missionIdx < s.totalMissions and s.cf and s.cf.missions then
    local nextM = nil
    for _, m in ipairs(s.cf.missions) do
      if tonumber(m.index) == s.missionIdx + 1 then
        nextM = m
        break
      end
    end
    if nextM then
      shell.go("campaign", {
        faction = s.faction,
        selectMission = tonumber(nextM.index),
        difficulty = s.difficulty,
        startMode = "play_selected",
        instant = true,
      })
      return
    end
  end
  shell.go("campaign", { faction = s.faction })
end

local function kwSummarySaveAction()
  if not s then
    return
  end
  local shell = require("cnc3.shell")
  local saveMissionIdx = math.min(s.totalMissions, s.missionIdx + ((s.kwSumWonLastAvail and not s.kwSumJustCompleted) and 1 or 0))
  local saveM = (s.cf and s.cf.missions and s.cf.missions[saveMissionIdx]) or s.missionObj
  local slotName = string.format("%s - %s", s.faction, missionTitleOf(saveM))
  -- Retail char 231 Save (0x18b88 -> Campaign.OnBttnSummarySave 0x3ce4): completes summary and opens Campaign Save screen
  if shell.has("saveload") then
    shell.go("saveload", {
      mode = "save",
      tab = "campaign",
      saveType = "campaign",
      faction = s.faction,
      mission = saveMissionIdx,
      difficulty = s.difficulty,
      defaultName = slotName,
      from = "campaign",
      fromArgs = { faction = s.faction },
    })
    return
  end
  if game.saveCampaignSlot then
    game.saveCampaignSlot(slotName, s.faction, saveMissionIdx, s.difficulty)
  end
  shell.go("campaign", { faction = s.faction })
end

local function kwSummarySyncAwards(msScreen, stepIdx)
  if not s or not msScreen or not msScreen.alive then
    return
  end
  local diffIdx = difficultySpec(s.difficulty).idx
  local diffColor = (diffIdx == 1 and 0xFFCC6600) or (diffIdx == 3 and 0xFFFFCC00) or 0xFFCCCCCC
  local diffRailFrame = (diffIdx == 1 and 2) or (diffIdx == 3 and 21) or 11
  local exportFac = (s.faction == "GDI" and "GDI") or (s.faction == "Alien" and "Alien") or "NOD"
  local mixedFac = cc3MixedFaction(s.faction)

  -- 1. Right-top Difficulty panel (char 228 at depth 843)
  local diffClip = msScreen:child("Difficulty")
  if diffClip and diffClip.alive then
    diffClip.visible = true
    if (diffClip.frames or 1) >= 21 then
      diffClip:gotoAndStop(21)
    else
      diffClip:gotoAndStop("_show")
    end
    local boxframe = diffClip:child("Boxframe")
    if boxframe and boxframe.alive then
      if (boxframe.frames or 1) >= 33 then
        boxframe:gotoAndStop(33)
      end
      for _, rc in ipairs(boxframe:children()) do
        if rc.kind == "movieclip" and (rc.frames or 1) == 30 then
          rc:gotoAndStop(diffRailFrame)
        end
      end
    end
    local dTextWrap = diffClip:child("Text")
    local dtf1 = dTextWrap and dTextWrap:child("Text") or nil
    local dtf2 = dTextWrap and dTextWrap:child("Text2") or nil
    if dtf1 then dtf1.textColor = diffColor end
    if dtf2 then dtf2.textColor = diffColor end
    if stepIdx == 2 then
      local dKey = (diffIdx == 1 and "$APT:MissionCompletedEasy")
        or (diffIdx == 3 and "$APT:MissionCompletedHard")
        or "$APT:MissionCompletedMedium"
      local rawStr = widgets.str(dKey, "Mission Completed")
      if dtf1 then
        dtf1.visible = true
        dtf1.text = table.concat(wrapTextLines(rawStr, 21), "\n")
      end
      if dtf2 then
        dtf2.visible = false
        dtf2.text = ""
      end
    elseif stepIdx == 3 then
      local sKey = s.kwSumSecondaryComplete and "$APT:BonusObjectivesCompleted" or "$APT:BonusObjectivesMissed"
      local rawStr = widgets.str(sKey, s.kwSumSecondaryComplete and "All Bonus Objectives Completed" or "Bonus Objective Failed")
      if dtf1 then
        dtf1.visible = false
        dtf1.text = ""
      end
      if dtf2 then
        dtf2.visible = true
        dtf2.text = table.concat(wrapTextLines(rawStr, 21), "\n")
      end
    else
      local iKey = s.kwSumNewIntelComplete and "$APT:AllIntelligence" or "$APT:IntelligenceMissed"
      local rawStr = widgets.str(iKey, s.kwSumNewIntelComplete and "All Intelligence Discovered" or "Intelligence Item Missed")
      if dtf1 then
        dtf1.visible = false
        dtf1.text = ""
      end
      if dtf2 then
        dtf2.visible = true
        dtf2.text = table.concat(wrapTextLines(rawStr, 21), "\n")
      end
    end
  end

  -- 2. Right-bottom Medal & Ribbons panel (char 205 at depth 841; Award char 204 sits at depth 1)
  local medalClip = msScreen:child("Medal")
  if medalClip and medalClip.alive then
    medalClip.visible = true
    local mFrame = (stepIdx >= 4 and 29) or (stepIdx == 3 and 15) or 3
    if (medalClip.frames or 1) >= mFrame then
      medalClip:gotoAndStop(mFrame)
    end
    local center = medalClip:child("Center")
    if center then
      center.visible = false
    end

    for _, dynName in ipairs({ "Medal", "Ribbon1", "Ribbon2", "medalArt", "rib1Art", "rib2Art" }) do
      local prev = medalClip:child(dynName)
      if prev and prev.alive then
        prev:remove()
      end
    end

    local function settleAwardExport(holder, targetFrame)
      if not holder or not holder.alive then
        return
      end
      for _, ch in ipairs(holder:children()) do
        if ch.kind == "movieclip" and (ch.frames or 1) >= targetFrame then
          ch:gotoAndStop(targetFrame)
        end
      end
    end

    local mArt = medalClip:attach("Medal" .. exportFac .. tostring(diffIdx), "Medal", 10)
    settleAwardExport(mArt, 58)

    if stepIdx >= 3 and s.kwSumSecondaryComplete then
      local r1Art = medalClip:attach("Ribbon" .. exportFac .. "1", "Ribbon1", 11)
      settleAwardExport(r1Art, 10)
    end
    if stepIdx >= 4 and s.kwSumNewIntelComplete then
      local r2Art = medalClip:attach("Ribbon" .. exportFac .. "2", "Ribbon2", 12)
      settleAwardExport(r2Art, 10)
    end

    local award = medalClip:child("Award")
    if award and award.alive then
      if (award.frames or 1) >= 27 then
        award:gotoAndStop(27)
      end
      local aTextWrap = award:child("Text")
      local atf1 = aTextWrap and aTextWrap:child("Text") or nil
      local atf2 = aTextWrap and aTextWrap:child("Text2") or nil
      if atf1 then atf1.textColor = diffColor end
      if atf2 then atf2.textColor = diffColor end
      if stepIdx == 2 then
        local mKey = (diffIdx == 1 and "$APT:MissionCompletedBronze")
          or (diffIdx == 3 and "$APT:MissionCompletedGold")
          or "$APT:MissionCompletedSilver"
        local rawStr = widgets.str(mKey, "Medal Awarded")
        if atf1 then
          atf1.visible = true
          atf1.text = table.concat(wrapTextLines(rawStr, 21), "\n")
        end
        if atf2 then
          atf2.visible = false
          atf2.text = ""
        end
      elseif stepIdx == 3 then
        local r1Key = s.kwSumSecondaryComplete and ("$APT:BonusObjectiveRibbonAwarded" .. mixedFac) or "$APT:BonusObjectivesFailed"
        local rawStr = widgets.str(r1Key, s.kwSumSecondaryComplete and "Mark of Loyalty Bestowed" or "Complete all Bonus Objectives to receive a Distinction")
        if atf1 then
          atf1.visible = false
          atf1.text = ""
        end
        if atf2 then
          atf2.visible = true
          atf2.text = table.concat(wrapTextLines(rawStr, 21), "\n")
        end
      else
        local r2Key = s.kwSumNewIntelComplete and ("$APT:IntelligenceRibbonAwarded" .. mixedFac) or "$APT:IntelligenceFailed"
        local rawStr = widgets.str(r2Key, s.kwSumNewIntelComplete and "Order of the Grand Confessor Bestowed" or "Locate all Intelligence items to receive a Distinction")
        if atf1 then
          atf1.visible = false
          atf1.text = ""
        end
        if atf2 then
          atf2.visible = true
          atf2.text = table.concat(wrapTextLines(rawStr, 21), "\n")
        end
      end
    end
  end
end

local function kwSummaryPopulateCompletedList(pageClip, rows)
  if not pageClip or not pageClip.alive then
    return
  end
  local listHost = nil
  for _, c in ipairs(pageClip:children()) do
    if c.kind == "movieclip" and c.depth == 5 then
      listHost = c
      break
    end
  end
  if not listHost then
    listHost = findDescendant(pageClip, "Guide", 3)
    listHost = listHost and listHost.parent or nil
  end
  if not listHost or not listHost.alive then
    return
  end

  local guide = listHost:child("Guide")
  local gx, gy = 10.0, -41.0
  if guide then
    gx = guide.x or gx
    gy = guide.y or gy
    guide.visible = false
  end

  for i = 1, 24 do
    local old = listHost:child("_" .. tostring(i))
    if old and old.alive then
      old:remove()
    end
  end

  local n = #rows
  if n == 0 then
    return
  end
  local ySpace = (n > 8) and (328.0 / n) or 41.0
  for i, row in ipairs(rows) do
    local lineClip = listHost:attach("missionsummary:CompletedLine", "_" .. tostring(i), 10 + i)
    if lineClip then
      lineClip.x = gx
      lineClip.y = gy + (i - 1) * ySpace
      lineClip.visible = true
      if row.completed then
        if not lineClip:gotoAndStop(41) then
          lineClip:gotoAndStop("_complete")
        end
        local tfClip = lineClip:child("TextFlash")
        if tfClip then
          tfClip:gotoAndStop(11)
          local nameTf = tfClip:child("Name") or widgets.findText(tfClip, 2)
          if nameTf then
            nameTf.text = tostring(row.text or "")
          end
        end
      else
        if not lineClip:gotoAndStop(51) then
          lineClip:gotoAndStop("_incomplete")
        end
        local tfClip = lineClip:child("TextFlash")
        if tfClip then
          if not tfClip:gotoAndStop(12) then
            tfClip:gotoAndStop("_failure")
          end
          local nameTf = tfClip:child("Name") or widgets.findText(tfClip, 2)
          if nameTf then
            nameTf.text = tostring(row.text or "")
          end
        end
      end
    end
  end
end

kwSummarySetStep = function(stepIdx)
  if not s or not s.kwSummaryNative or not s.msScreen or not s.msScreen.alive then
    return false
  end
  local idx = math.max(1, math.min(#KW_SUMMARY_STEPS, tonumber(stepIdx) or 1))
  local spec = KW_SUMMARY_STEPS[idx]
  s.kwSummaryStep = idx
  s.summaryTab = spec.id

  local msScreen = s.msScreen
  if not msScreen:gotoAndStop(spec.frame) then
    msScreen:gotoAndStop(spec.label)
  end
  hideDebugClips(msScreen, 0)

  -- Header MissionName (char 180 at depth 871 on Screen, KW 1.2 0x004684E7 -> sub_45582C(1))
  for _, c in ipairs(msScreen:children()) do
    if c.kind == "text" and c.depth == 871 then
      c.visible = true
      c.text = s.sumMissionTitle or ""
    end
  end

  if idx == 1 then
    -- Step 1 (_stats): StatsPage (char 179 at depth 752) + 7 StatLineContainer rows + bottom Next button
    local sp = msScreen:child("StatsPage")
    if sp and sp.alive then
      sp.visible = true
      for _, c in ipairs(sp:children()) do
        if c.kind == "text" then
          c.visible = true
          c.text = widgets.str(spec.titleKey, spec.fallback)
        elseif c.kind == "movieclip" and c.depth == 7 and (c.frames or 1) >= 19 then
          c:gotoAndStop(19)
        end
      end
      local statsClip = sp:child("Stats")
      if statsClip and statsClip.alive then
        local guide = statsClip:child("Guide")
        local gx, gy = 0.0, 0.0
        if guide then
          gx = guide.x or 0.0
          gy = guide.y or 0.0
          guide.visible = false
        end
        for i = 1, 12 do
          local old = statsClip:child("_" .. tostring(i))
          if old and old.alive then
            old:remove()
          end
        end
        local ySpace = 50.6
        for i, pair in ipairs(s.kwSumStats or {}) do
          local rowClip = statsClip:attach("missionsummary:StatLineContainer", "_" .. tostring(i), 10 + i)
          if rowClip then
            rowClip.x = gx
            rowClip.y = gy + (i - 1) * ySpace
            rowClip.visible = true
            if not rowClip:gotoAndStop(2) then
              rowClip:gotoAndStop("_show")
            end
            local innerGuide = rowClip:child("Guide")
            if innerGuide then
              if (innerGuide.frames or 1) >= 11 then
                innerGuide:gotoAndStop(11)
              end
              local nameTf = innerGuide:child("Name")
              local valTf = innerGuide:child("Value")
              if nameTf then nameTf.text = tostring(pair[1] or "") end
              if valTf then valTf.text = tostring(pair[2] or "") end
            end
          end
        end
      end
    end

    local navClip = nil
    for _, c in ipairs(msScreen:children()) do
      if c.kind == "movieclip" and c.depth == 750 then
        navClip = c
      elseif c.kind == "movieclip" and c.depth == 1 then
        local bgBack = c:child("Back")
        if bgBack then
          bgBack.visible = false
        end
      end
    end
    local nextBtn = (navClip and navClip:child("Next")) or findDescendant(msScreen, "Next", 3)
    if nextBtn then
      s.btnPlay = widgets.button(nextBtn, widgets.str("$APT:NEXT", "NEXT"), function()
        kwSummarySetStep(2)
      end, { visible = true, enabled = true })
    end
    s.btnBack = nil
    s.btnSave = nil
  else
    -- Steps 2..4 (_primary, _secondary, _intel): CompletedLine rows + Difficulty & Medal/Ribbons + Back/Next or Back/Save/Continue
    local pageDepth = (idx == 4) and 825 or 789
    local pageClip = nil
    local navClip = nil
    for _, c in ipairs(msScreen:children()) do
      if c.kind == "movieclip" and c.depth == pageDepth then
        pageClip = c
      elseif c.kind == "movieclip" and c.depth == 751 then
        navClip = c
      elseif c.kind == "movieclip" and c.depth == 1 then
        local bgBack = c:child("Back")
        if bgBack then
          bgBack.visible = false
        end
      end
    end
    if pageClip and pageClip.alive then
      pageClip.visible = true
      for _, c in ipairs(pageClip:children()) do
        if c.kind == "text" then
          c.visible = true
          c.text = widgets.str(spec.titleKey, spec.fallback)
        elseif c.kind == "movieclip" and c.depth == 7 and (c.frames or 1) >= 19 then
          c:gotoAndStop(19)
        end
      end
      local rows = (idx == 2 and s.kwSumPrimary)
        or (idx == 3 and s.kwSumSecondary)
        or s.kwSumIntel
        or {}
      kwSummaryPopulateCompletedList(pageClip, rows)
    end

    kwSummarySyncAwards(msScreen, idx)

    local backBtn = (navClip and navClip:child("Back")) or findDescendant(msScreen, "Back", 3)
    if backBtn then
      s.btnBack = widgets.button(backBtn, widgets.str("$APT:Back", "BACK"), function()
        kwSummarySetStep(idx - 1)
      end, { visible = true, enabled = true })
    end

    if idx < 4 then
      local nextBtn = (navClip and navClip:child("Next")) or findDescendant(msScreen, "Next", 3)
      if nextBtn then
        s.btnPlay = widgets.button(nextBtn, widgets.str("$APT:NEXT", "NEXT"), function()
          kwSummarySetStep(idx + 1)
        end, { visible = true, enabled = true })
      end
      s.btnSave = nil
    else
      local saveBtn = (navClip and navClip:child("Save")) or findDescendant(msScreen, "Save", 3)
      if saveBtn then
        s.btnSave = widgets.button(saveBtn, widgets.str("$APT:Save", "SAVE"), function()
          kwSummarySaveAction()
        end, { visible = true, enabled = true })
      end
      local contBtn = (navClip and navClip:child("Continue")) or findDescendant(msScreen, "Continue", 3)
      if contBtn then
        s.btnPlay = widgets.button(contBtn, widgets.str("$APT:Continue", "CONTINUE"), function()
          kwSummaryContinueAction()
        end, { visible = true, enabled = true })
      end
    end
  end

  return true
end

setupKwMissionSummary = function(screen)
  hideDebugClips(screen, 0)
  local shell = require("cnc3.shell")
  shell.title(screen, "$APT:MissionDebrief")

  local msRoot = screen:child("MissionSummary") or screen
  if msRoot ~= screen and (msRoot.frames or 1) >= 1 then
    msRoot:gotoAndStop(1) -- "_summary"
  end
  local msScreen = msRoot:child("Screen") or msRoot
  s.msRoot = msRoot
  s.msScreen = msScreen
  s.kwSummaryNative = true

  local allCampaigns = (game.campaigns and game.campaigns()) or {}
  local cstate = (game.campaignState and game.campaignState()) or {}
  local fac = normalizeFactionKey(s.args.faction or cstate.faction or "NOD")
  local cf = findCampaignByFaction(allCampaigns, fac)
  local missions = (cf and cf.missions) or {}
  local totalMissions = math.max(1, #missions)
  local mIdx = math.max(1, math.min(totalMissions, tonumber(s.args.mission or cstate.nodMission or cstate.mission or 1) or 1))
  local mObj = nil
  for _, m in ipairs(missions) do
    if tonumber(m.index) == mIdx then
      mObj = m
      break
    end
  end
  if not mObj then
    mObj = missions[1]
  end

  local summaryMusicStarted = false
  if cf and cf.tows and mObj then
    for _, tw in ipairs(cf.tows) do
      if tonumber(tw.index) == tonumber(mObj.towIndex) and tw.summaryMusic and tw.summaryMusic ~= "" and game.music then
        if game.music(tw.summaryMusic) then
          summaryMusicStarted = true
        end
        break
      end
    end
  end
  if not summaryMusicStarted then
    shell.ensureMusic()
  end

  s.faction = fac
  s.cf = cf
  s.cstate = cstate
  s.missionIdx = mIdx
  s.totalMissions = tonumber(s.args.missionCount) or totalMissions
  s.missionObj = mObj
  s.difficulty = normalizeDifficulty(s.args.difficulty or cstate.difficulty or "medium")
  s.won = (s.args.won ~= false)
  s.postgame = s.args.postgame or (game.postgame and game.postgame()) or nil
  s.sumMissionTitle = missionTitleOf(mObj)
  s.kwSumWonLastAvail = (s.args.wonLastAvailMission ~= nil) and (s.args.wonLastAvailMission == true) or false
  s.kwSumJustCompleted = (s.args.justCompletedCampaign ~= nil) and (s.args.justCompletedCampaign == true) or false

  -- 1. Build 7 Stats rows per KW 1.2 sub_45DBC4 (0x0045DBC4)
  local pg = s.postgame
  local me = nil
  if pg and type(pg.players) == "table" then
    for _, p in ipairs(pg.players) do
      if p["local"] then
        me = p
        break
      end
    end
    if not me then
      me = pg.players[1]
    end
  end
  local st = (me and me.stats) or {}
  local sessionSec = tonumber(me and me.length) or tonumber(pg and pg.length) or 0
  local unitsKilled = tonumber(st.unitsKilled) or 0
  local unitsLost = tonumber(st.unitsLost) or 0
  local structuresKilled = tonumber(st.structuresKilled) or 0
  local structuresLost = tonumber(st.structuresLost) or 0
  local moneyEarned = tonumber(st.moneyEarned) or 0
  -- Retail 0x0045DBC4: if (unitsLost != 0) ratio = unitsKilled / unitsLost; else ratio = 1.0f
  local kdRatio = (unitsLost ~= 0) and (unitsKilled / unitsLost) or 1.0

  s.kwSumStats = {
    { widgets.str("$CSTAT:SESSION_LENGTH", "Session Length"), kwFormatSessionClock(sessionSec) },
    { widgets.str("$CSTAT:UNIT_KILL_DEATH_RATIO", "Unit Kill/Death Ratio"), string.format("%.2f", kdRatio) },
    { widgets.str("$CSTAT:NUM_ENEMY_UNITS_KILLED", "# Enemy Units Killed"), tostring(unitsKilled) },
    { widgets.str("$CSTAT:NUM_UNITS_LOST", "# Units Lost"), tostring(unitsLost) },
    { widgets.str("$CSTAT:NUM_ENEMY_STRUCTURES_DESTROYED", "# Enemy Structures Destroyed"), tostring(structuresKilled) },
    { widgets.str("$CSTAT:NUM_STRUCTURES_LOST", "# Structures Lost"), tostring(structuresLost) },
    { widgets.str("$CSTAT:TOTAL_RESOURCES_GATHERED", "Total Resources Gathered"), tostring(moneyEarned) },
  }

  -- 2. Build Primary & Secondary Objective rows (0x00465073 / 0x004650B1 / 0x01657580..0x01657662)
  local mid = tostring((mObj and mObj.id) or "")
  local primaryRows = {}
  local secondaryRows = {}
  local hiddenBonusCount = 0

  if type(s.args.objectives) == "table" and #s.args.objectives > 0 then
    for _, ob in ipairs(s.args.objectives) do
      local stNum = tonumber(ob.status) or 1
      local rawTxt = (type(ob.title) == "string" and ob.title ~= "" and ob.title)
        or (type(ob.description) == "string" and ob.description ~= "" and ob.description)
        or tostring(ob.id or "")
      local resolvedTxt = widgets.str(rawTxt, rawTxt)
      if ob.bonus == true then
        if stNum == 0 then
          hiddenBonusCount = hiddenBonusCount + 1
        else
          secondaryRows[#secondaryRows + 1] = {
            text = resolvedTxt,
            completed = (stNum == 2),
          }
        end
      else
        if stNum ~= 0 then
          primaryRows[#primaryRows + 1] = {
            text = resolvedTxt,
            completed = (stNum == 2),
          }
        end
      end
    end
  else
    if mid ~= "" then
      for i = 1, 8 do
        local txt = kwTryCsfString(string.format("SCRIPT:%s_Obj_%d_Summary", mid, i))
          or kwTryCsfString(string.format("SCRIPT:%s_Obj_%d", mid, i))
        if txt then
          primaryRows[#primaryRows + 1] = { text = txt, completed = (s.won ~= false) }
        end
      end
      local secDoneDefault = (s.args.secondaryComplete == true)
        or (s.args.secondaryComplete == nil and type(cstate.completedRibbon1) == "table" and cstate.completedRibbon1[mid] == true)
      for i = 1, 4 do
        local txt = kwTryCsfString(string.format("SCRIPT:%s_BonusObj_%d_Summary", mid, i))
          or kwTryCsfString(string.format("SCRIPT:%s_BonusObj_%d", mid, i))
        if txt then
          secondaryRows[#secondaryRows + 1] = { text = txt, completed = secDoneDefault }
        end
      end
    end
    if #primaryRows == 0 and mObj and type(mObj.objectives) == "table" then
      for _, rawObj in ipairs(mObj.objectives) do
        primaryRows[#primaryRows + 1] = {
          text = widgets.str(rawObj, rawObj),
          completed = (s.won ~= false),
        }
      end
    end
  end

  local computedSecComplete = (hiddenBonusCount == 0)
  for _, sr in ipairs(secondaryRows) do
    if not sr.completed then
      computedSecComplete = false
      break
    end
  end
  if hiddenBonusCount > 0 then
    local fmtKey = (hiddenBonusCount == 1)
      and "$AptCampaign:OneBonusObjectiveNotFound"
      or "$AptCampaign:BonusObjectivesNotFound"
    secondaryRows[#secondaryRows + 1] = {
      text = string.format(widgets.str(fmtKey, "%d bonus objectives missed"), hiddenBonusCount),
      completed = false,
    }
  end

  if s.args.secondaryComplete ~= nil then
    s.kwSumSecondaryComplete = (s.args.secondaryComplete == true)
  elseif type(s.args.objectives) == "table" and #s.args.objectives > 0 then
    s.kwSumSecondaryComplete = computedSecComplete
  else
    s.kwSumSecondaryComplete = (#secondaryRows > 0 and computedSecComplete)
      or (type(cstate.completedRibbon1) == "table" and cstate.completedRibbon1[mid] == true)
      or false
  end

  s.kwSumPrimary = primaryRows
  s.kwSumSecondary = secondaryRows

  -- 3. Build Intel rows per KW 1.2 sub_45DE28 (0x0045DE28)
  local intelRows = {}
  local gathered = type(s.args.gatheredIntel) == "table" and s.args.gatheredIntel or {}
  for _, ie in ipairs(gathered) do
    local catId = tostring(ie.categoryId or "")
    local entId = tostring(ie.entryId or "")
    local titleTxt = (catId ~= "" and entId ~= "" and kwTryCsfString("IDB:" .. catId .. "_" .. entId .. "_title"))
      or (entId ~= "" and kwTryCsfString("IDB:" .. entId .. "_title"))
      or (type(ie.title) == "string" and ie.title ~= "" and ie.title)
      or entId
    if titleTxt ~= "" then
      intelRows[#intelRows + 1] = {
        text = titleTxt,
        completed = true,
      }
    end
  end
  local missedIntel = tonumber(s.args.missedIntelCount) or 0
  if missedIntel > 0 then
    local fmtKey = (missedIntel == 1)
      and "$AptCampaign:OneIntelNotFound"
      or "$AptCampaign:IntelNotFound"
    intelRows[#intelRows + 1] = {
      text = string.format(widgets.str(fmtKey, "%d intel entries not discovered"), missedIntel),
      completed = false,
    }
  end

  if s.args.newIntelComplete ~= nil then
    s.kwSumNewIntelComplete = (s.args.newIntelComplete == true)
  elseif s.args.gatheredIntel ~= nil or s.args.missedIntelCount ~= nil then
    s.kwSumNewIntelComplete = (missedIntel == 0)
  else
    s.kwSumNewIntelComplete = (type(cstate.completedRibbon2) == "table" and cstate.completedRibbon2[mid] == true) or false
  end
  s.kwSumIntel = intelRows

  -- Initial step (1 = _stats, or explicit args.step / args.tab)
  local initStep = tonumber(s.args.step)
  if not initStep and type(s.args.tab) == "string" then
    local wantTab = string.lower(s.args.tab)
    for _, sp in ipairs(KW_SUMMARY_STEPS) do
      if sp.id == wantTab or sp.label == wantTab then
        initStep = sp.idx
        break
      end
    end
  end
  kwSummarySetStep(initStep or 1)

  -- 4. Optional pre-summary VictoryMovie (+ FinalMovie on campaign completion) fullscreen playback (0x0046C09B case 2)
  mountFullScreenMovieOverlay(screen)
  if s.args.fromLiveVictory == true and s.args.skipVictoryMovie ~= true then
    local victoryMovies = {}
    local seen = {}
    local rawVic = (type(s.args.victoryMovieFiles) == "table" and #s.args.victoryMovieFiles > 0 and s.args.victoryMovieFiles)
      or (mObj and type(mObj.victoryMovieFiles) == "table" and mObj.victoryMovieFiles)
      or {}
    for _, fn in ipairs(rawVic) do
      local k = string.lower(tostring(fn or ""))
      if k ~= "" and not seen[k] then
        seen[k] = true
        victoryMovies[#victoryMovies + 1] = fn
      end
    end
    if s.kwSumJustCompleted and cf and type(cf.finalMovieFiles) == "table" then
      for _, fn in ipairs(cf.finalMovieFiles) do
        local k = string.lower(tostring(fn or ""))
        if k ~= "" and not seen[k] then
          seen[k] = true
          victoryMovies[#victoryMovies + 1] = fn
        end
      end
    end
    if #victoryMovies > 0 then
      if msRoot and msRoot ~= screen then
        msRoot.visible = false
      end
      cc3StartFullScreenMovie(victoryMovies, "victory", function()
        if s and s.msRoot and s.msRoot.alive then
          s.msRoot.visible = true
        end
      end)
    end
  end
end

local function setupMissionSummary(screen)
  if widgets.kwCampaignUiActive and widgets.kwCampaignUiActive() then
    return setupKwMissionSummary(screen)
  end
  hideDebugClips(screen, 0)
  local shell = require("cnc3.shell")
  shell.title(screen, "$APT:MissionDebrief")

  local msRoot = screen:child("MissionSummary") or screen
  local msScreen = msRoot:child("Screen") or msRoot
  s.msRoot = msRoot
  s.msScreen = msScreen

  local allCampaigns = (game.campaigns and game.campaigns()) or {}
  local cstate = (game.campaignState and game.campaignState()) or {}
  local fac = normalizeFactionKey(s.args.faction or cstate.faction or (widgets.isKW() and "NOD" or "GDI"))
  local cf = findCampaignByFaction(allCampaigns, fac)
  local missions = (cf and cf.missions) or {}
  local totalMissions = math.max(1, #missions)
  local mIdx = math.max(1, math.min(totalMissions, tonumber(s.args.mission or cstate.mission or 1) or 1))
  local mObj = nil
  for _, m in ipairs(missions) do
    if tonumber(m.index) == mIdx then
      mObj = m
      break
    end
  end
  if not mObj then
    mObj = missions[1]
  end

  local actTitle = "Campaign"
  if cf and cf.tows and mObj then
    for tPos, tw in ipairs(cf.tows) do
      if tonumber(tw.index) == tonumber(mObj.towIndex) then
        actTitle = widgets.str(tw.displayNameKey, tw.displayName ~= "" and tw.displayName or ("Act " .. tostring(tPos)))
        break
      end
    end
  end

  local summaryMusic = ""
  if cf and cf.tows and mObj then
    for _, tw in ipairs(cf.tows) do
      if tonumber(tw.index) == tonumber(mObj.towIndex) and tw.summaryMusic and tw.summaryMusic ~= "" then
        summaryMusic = tw.summaryMusic
        if game.music then
          game.music(summaryMusic)
        end
        break
      end
    end
  end

  local newIntelList = (type(s.args.lastUnlockedIntel) == "table") and s.args.lastUnlockedIntel or {}
  local newIntelSet = {}
  for _, eid in ipairs(newIntelList) do
    newIntelSet[string.lower(tostring(eid))] = true
  end

  -- Gather newly acquired + faction-related Intel entries from game.intelCatalog()
  local rawIntel = (game.intelCatalog and game.intelCatalog()) or { categories = {}, entries = {} }
  local catTitles = {}
  for _, c in ipairs(rawIntel.categories or {}) do
    catTitles[tostring(c.id or "")] = c.title or c.id
  end
  local newRelIntel, otherRelIntel = {}, {}
  for _, e in ipairs(rawIntel.entries or {}) do
    local eidLow = string.lower(tostring(e.entryId or ""))
    local isNew = (newIntelSet[eidLow] == true)
    local cid = string.lower(tostring(e.categoryId or ""))
    local wantLow = string.lower(fac)
    if isNew or widgets.isKW() or cid:find(wantLow, 1, true) or (fac == "Alien" and cid:find("scrin", 1, true)) then
      local rec = {
        categoryId = e.categoryId,
        catTitle = catTitles[tostring(e.categoryId or "")] or e.categoryId,
        entryId = e.entryId,
        title = e.title,
        header = e.header,
        unlocked = e.unlocked or isNew,
        newlyAcquired = isNew,
      }
      if isNew then
        newRelIntel[#newRelIntel + 1] = rec
      elseif #otherRelIntel < 16 then
        otherRelIntel[#otherRelIntel + 1] = rec
      end
    end
  end
  local relIntel = {}
  for _, r in ipairs(newRelIntel) do relIntel[#relIntel + 1] = r end
  for _, r in ipairs(otherRelIntel) do
    if #relIntel >= 20 then break end
    relIntel[#relIntel + 1] = r
  end

  local lastObjectives = (type(s.args.lastObjectives) == "table") and s.args.lastObjectives or {}
  local primDone, primTotal, bonusDone, bonusTotal = 0, 0, 0, 0
  for _, o in ipairs(lastObjectives) do
    if o.bonus then
      bonusTotal = bonusTotal + 1
      if o.status == "completed" then bonusDone = bonusDone + 1 end
    else
      primTotal = primTotal + 1
      if o.status == "completed" then primDone = primDone + 1 end
    end
  end

  s.faction = fac
  s.cf = cf
  s.summaryMusic = summaryMusic
  s.missionIdx = mIdx
  s.totalMissions = tonumber(s.args.missionCount) or totalMissions
  s.missionObj = mObj
  s.difficulty = normalizeDifficulty(s.args.difficulty or cstate.difficulty or "medium")
  s.won = s.args.won -- true / false / nil (debrief preview)
  s.postgame = s.args.postgame or (game.postgame and game.postgame()) or nil
  s.relatedIntel = relIntel
  s.lastObjectives = lastObjectives
  s.hasRuntimeObjectives = (#lastObjectives > 0)
  s.primDone, s.primTotal = primDone, primTotal
  s.bonusDone, s.bonusTotal = bonusDone, bonusTotal
  s.hasAllBonus = (bonusTotal > 0 and bonusDone == bonusTotal)
  s.newIntelCount = #newIntelList
  s.hasNewIntel = (#newIntelList > 0)
  s.sumMissionTitle = missionTitleOf(mObj)
  s.sumActTitle = actTitle
  s.outcomeBanner = (s.won == true and "MISSION ACCOMPLISHED — VICTORY")
    or (s.won == false and "MISSION FAILED — DEFEAT")
    or "TACTICAL MISSION DEBRIEF"
  s.sumHeaderTitle = string.format("%02d. %s  [%s]", mIdx, s.sumMissionTitle, difficultyLabel(s.difficulty))

  local th = widgets.theme()
  -- Top Banner + 4 Multi-Page Tabs (Summary, Objectives, Intel, Stats)
  local topBar = widgets.container(screen, "sumTopBar", 60, 186, 19500)
  s.sumTabPills = {}
  if topBar then
    local bannerCol = (s.won == false) and th.accentBright or th.gold
    widgets.rect(topBar, 0, -28, 576, 24, th.bgAlt, 0.92, 1)
    widgets.drawBorder(topBar, 0, -28, 576, 24, bannerCol, 1.2)
    widgets.label(topBar, string.format("[%s] %s   —   %s", fac:upper(), s.outcomeBanner, s.sumActTitle), 10, -24, {
      size = 13,
      color = bannerCol,
      shadow = true,
      maxChars = 70,
      depth = 2,
    })

    local tw = 138
    for idx, ts in ipairs(SUMMARY_TABS) do
      local tx = (idx - 1) * (tw + 8)
      local tc = widgets.container(topBar, "sumTab_" .. ts.id, tx, 2, 10 + idx)
      local tBg = widgets.rect(tc, 0, 0, tw, 26, th.bgAlt, 0.95, 1)
      local tLbl = widgets.label(tc, ts.label:upper(), 26, 5, { size = 13, color = th.text, shadow = true, depth = 2 })
      local tHit = widgets.rect(tc, 0, 0, tw, 26, 0x000000, 0.001, 5)
      s.sumTabPills[#s.sumTabPills + 1] = { id = ts.id, clip = tc, bg = tBg, lbl = tLbl, w = tw }
      tHit:on("click", function()
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        summarySelectTab(ts.id)
      end)
    end
  end

  -- Content ListBox inside the left/main debrief frame (x=60..636, y=222..648; leaves clean gap for Medal/Difficulty at x>=652)
  s.sumList = widgets.listbox(nil, {
    rect = { parent = screen, x = 60, y = 222, w = 576, h = 426, screenName = screen.screen },
    name = "missionSummaryList",
    columns = {
      { width = 424, maxChars = 64 },
      { width = 130, maxChars = 18 },
    },
    rowHeight = 23,
    fontSize = 13,
  })

  -- Replay Mission button alongside native Back & Continue buttons at bottom
  local replayBox = widgets.container(screen, "sumReplayBtn", 304, 684, 19600)
  if replayBox then
    local rBg = widgets.rect(replayBox, 0, 0, 164, 36, th.bgAlt, 0.95, 1)
    local rLbl = widgets.label(replayBox, widgets.str("$ReplayMissionBttn", "REPLAY MISSION"), 20, 9, {
      size = 13,
      color = th.gold,
      shadow = true,
      depth = 2,
    })
    widgets.drawBorder(replayBox, 0, 0, 164, 36, th.border, 1.3)
    local rHit = widgets.rect(replayBox, 0, 0, 164, 36, 0x000000, 0.001, 5)
    rHit:on("enter", function() rBg.image = string.format("color:%06x", th.bgHover); rBg.imageFits = true; rLbl.setColor(th.textBright) end)
    rHit:on("leave", function() rBg.image = string.format("color:%06x", th.bgAlt); rBg.imageFits = true; rLbl.setColor(th.gold) end)
    rHit:on("click", function()
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      summaryReplayAction()
    end)
  end

  -- Also add explicit Back button on _stats frame (where native _stats only has Next!)
  local backFallback = widgets.container(screen, "sumBackFallback", 98, 684, 19601)
  s.sumBackFallback = backFallback
  if backFallback then
    local bBg = widgets.rect(backFallback, 0, 0, 164, 36, th.bgAlt, 0.95, 1)
    local bLbl = widgets.label(backFallback, widgets.str("$Back", "CAMPAIGN"), 38, 9, {
      size = 13,
      color = th.textBright,
      shadow = true,
      depth = 2,
    })
    widgets.drawBorder(backFallback, 0, 0, 164, 36, th.border, 1.3)
    local bHit = widgets.rect(backFallback, 0, 0, 164, 36, 0x000000, 0.001, 5)
    bHit:on("enter", function() bBg.image = string.format("color:%06x", th.bgHover); bBg.imageFits = true; bLbl.setColor(th.gold) end)
    bHit:on("leave", function() bBg.image = string.format("color:%06x", th.bgAlt); bBg.imageFits = true; bLbl.setColor(th.textBright) end)
    bHit:on("click", function()
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      summaryBackAction()
    end)
  end

  summarySelectTab((s.args and s.args.tab) or "summary")

  -- Fullscreen 16:9 letterboxed Victory / Campaign Finale FMV playback on fresh victory return from game
  if s.args and s.args.fromGame == true and s.won == true and mObj then
    local victoryMovies = {}
    local seenMv = {}
    local function addMovies(list, fallbackSingle)
      if type(list) == "table" and #list > 0 then
        for _, fn in ipairs(list) do
          local low = string.lower(tostring(fn or ""))
          if low ~= "" and not seenMv[low] then
            seenMv[low] = true
            victoryMovies[#victoryMovies + 1] = fn
          end
        end
      elseif type(fallbackSingle) == "string" and fallbackSingle ~= "" then
        local low = string.lower(fallbackSingle)
        if not seenMv[low] then
          seenMv[low] = true
          victoryMovies[#victoryMovies + 1] = fallbackSingle
        end
      end
    end

    addMovies(mObj.victoryMovieFiles, mObj.victoryMovieName)
    if s.missionIdx >= s.totalMissions and cf then
      if s.args.useAlternateFinale == true and ((cf.alternateFinalMovieFiles and #cf.alternateFinalMovieFiles > 0) or (cf.alternateFinalMovieName and cf.alternateFinalMovieName ~= "")) then
        addMovies(cf.alternateFinalMovieFiles, cf.alternateFinalMovieName)
      else
        addMovies(cf.finalMovieFiles, cf.finalMovieName)
      end
    end

    if #victoryMovies > 0 then
      s.cc3MovieBackdrop = widgets.rect(screen, 0, 0, 1024, 768, 0x000000, 1.0, 59995, "cc3VictoryMovieBackdrop")
      if s.cc3MovieBackdrop then s.cc3MovieBackdrop.visible = false end
      s.cc3MovieSurface = widgets.rect(screen, 0, 96, 1024, 576, 0xFFFFFF, 1.0, 60000, "cc3VictoryMovie")
      if s.cc3MovieSurface then
        s.cc3MovieSurface.image = nil
        s.cc3MovieSurface.visible = false
      end
      s.cc3MovieHit = widgets.rect(screen, 0, 0, 1024, 768, 0x000000, 0.001, 60010, "cc3VictoryMovieHit")
      if s.cc3MovieHit then
        s.cc3MovieHit.visible = false
        s.cc3MovieHit.enabled = false
        s.cc3MovieHit:on("click", function()
          cc3FinishFullScreenMovie()
        end)
      end
      s.cc3SubBg = widgets.rect(screen, 200, CC3_SUBTITLE_Y, 100, 100, 0x000000, 0.72, 60020, "cc3VictorySubBg")
      if s.cc3SubBg then s.cc3SubBg.visible = false end
      s.cc3SubLbl = widgets.label(screen, "", 220, CC3_SUBTITLE_Y + 3, {
        size = CC3_SUBTITLE_FONT,
        color = 0xFFFFFF,
        outline = true,
        depth = 60021,
      })
      if s.cc3SubLbl then s.cc3SubLbl.setVisible(false) end

      cc3StartFullScreenMovie(victoryMovies, "victory", function()
        if s and s.summaryMusic and s.summaryMusic ~= "" and game.music then
          game.music(s.summaryMusic)
        end
      end)
    end
  end
end

-- ===================================================================================================
-- Controller Entry Points
-- ===================================================================================================

function campaign.onShow(screen, args)
  local sname = string.lower((screen and screen.screen) or "")
  local mode = "cc3_select"
  if sname == "missionsummary" or (args and args.screenMode == "summary") then
    mode = "summary"
  elseif sname == "selectmission" then
    mode = "kw_select"
  end

  s = {
    screen = screen,
    sname = sname,
    mode = mode,
    args = type(args) == "table" and args or {},
    playingMovie = false,
  }

  if mode == "summary" then
    setupMissionSummary(screen)
  elseif mode == "kw_select" then
    setupKwSelectMission(screen)
  else
    setupCc3MissionSelect(screen)
  end
end

function campaign.onUpdate(screen)
  if not s or s.screen ~= screen then
    return
  end
  if s.kwNativeUi then
    kwUpdateTelemetry()
    if not s.kwAwardsSynced then
      kwSyncAwardsOnMap()
    end
    if not s.kwBriefSynced then
      kwSyncTextOnPanel()
    end
  end
  if s.cc3HotspotLabels then
    for _, item in ipairs(s.cc3HotspotLabels) do
      if not item.aligned and item.tf and item.tf.alive and item.tbox and item.tbox.alive then
        local tw = item.tf.textWidth
        if tw and tw > 0 then
          -- Retail TowButtons char 164 (0x22803) sets tf.align = "right" across x=[0..142] when TextPosition contains "Left"
          item.tbox.x = item.baseX + 142.0 - tw
          item.aligned = true
        end
      end
    end
  end
  if s.playingPipMovie then
    local mv = game.movie and game.movie() or nil
    if not mv or mv.ended then
      local q = s.pipMovieQueue
      local nxt = (s.pipMovieQueueIdx or 0) + 1
      local advanced = false
      if q and game.playMovie then
        while nxt <= #q do
          if game.playMovie(q[nxt]) then
            s.pipMovieQueueIdx = nxt
            advanced = true
            break
          end
          nxt = nxt + 1
        end
      end
      if not advanced then
        local doneM = s.pipMovieMission or s.selectedMission
        s.pipMovieMission = nil
        cc3StopPipMovie()
        if doneM and s.selectedMission and tonumber(doneM.index) == tonumber(s.selectedMission.index) then
          cc3ShowPipText(doneM, true)
        end
      end
    end
  end
  if s.playingMovie then
    local mv = game.movie and game.movie() or nil
    if not mv or mv.ended then
      local q = s.movieQueue
      local nxt = (s.movieQueueIdx or 0) + 1
      local advanced = false
      if q and game.playMovie then
        while nxt <= #q do
          if game.playMovie(q[nxt]) then
            s.movieQueueIdx = nxt
            cc3HideMovieSubtitle()
            s.cc3MovieSubtitles = (game.movieSubtitles and game.movieSubtitles(q[nxt])) or {}
            advanced = true
            break
          end
          nxt = nxt + 1
        end
      end
      if not advanced then
        cc3FinishFullScreenMovie()
      end
    else
      cc3UpdateMovieSubtitle(mv)
    end
  end
end

function campaign.onKey(screen, key, down, repeated, shift, caps)
  if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
    return true
  end
  if not down or not s then
    return false
  end
  if key == "ESC" or key == "ESCAPE" then
    if s.playingMovie then
      cc3FinishFullScreenMovie()
      return true
    end
    if s.mode == "cc3_select" then
      if s.cc3GoToOpen then
        cc3CloseGoTo()
        return true
      end
      if s.selectedMission ~= nil then
        cc3SelectMission(nil)
        return true
      end
    elseif s.mode == "kw_select" and s.kwNativeUi then
      if s.selectedMission ~= nil then
        kwNativeSelectMission(nil, false)
        return true
      end
    end
    local shell = require("cnc3.shell")
    if s.mode == "summary" then
      if s.kwSummaryNative then
        if (s.kwSummaryStep or 1) > 1 then
          kwSummarySetStep((s.kwSummaryStep or 1) - 1)
        else
          shell.go("campaign", { faction = s.faction })
        end
      else
        summaryBackAction()
      end
    else
      shell.go("main")
    end
    return true
  elseif key == "ENTER" or key == "RETURN" then
    if s.mode == "summary" then
      if s.kwSummaryNative then
        if (s.kwSummaryStep or 1) < 4 then
          kwSummarySetStep((s.kwSummaryStep or 1) + 1)
        else
          kwSummaryContinueAction()
        end
      else
        summaryContinueAction()
      end
      return true
    elseif s.mode == "cc3_select" and s.selectedMission then
      cc3PlaySelectedMission()
      return true
    elseif s.mode == "kw_select" and s.kwNativeUi and s.selectedMission then
      kwPlaySelectedMission()
      return true
    elseif s.selectedMission then
      local mIdx = tonumber(s.selectedMission.index) or 1
      if mIdx <= (s.unlockedCount or 1) or s.browseAll then
        launchCampaignMission(s.faction, s.selectedMission, s.difficulty)
        return true
      end
    end
  end
  return false
end

function campaign.selectMission(idxOrNil, instant)
  if not s then
    return false
  end
  if s.mode == "kw_select" and s.kwNativeUi then
    if idxOrNil == nil or tonumber(idxOrNil) == nil or tonumber(idxOrNil) < 1 then
      kwNativeSelectMission(nil, instant == true)
      return true
    end
    local m = s.cf and s.cf.missions and s.cf.missions[tonumber(idxOrNil)] or nil
    if not m then
      return false
    end
    kwNativeSelectMission(m, instant == true)
    return true
  elseif s.mode == "cc3_select" then
    if idxOrNil == nil then
      cc3SelectMission(nil)
      return true
    end
    for _, hs in ipairs(s.cc3Hotspots or {}) do
      if hs.mission and tonumber(hs.mission.index) == tonumber(idxOrNil) then
        cc3SelectMission(hs.mission)
        return true
      end
    end
  end
  return false
end

function campaign.setDifficulty(diffId)
  if not s then
    return false
  end
  if s.mode == "kw_select" and s.kwNativeUi then
    kwNativeSetDifficulty(diffId)
    return true
  end
  s.difficulty = normalizeDifficulty(diffId)
  if s.mode == "cc3_select" then
    cc3SyncDifficultyLabel()
  end
  return true
end

function campaign.setSummaryStep(stepIdx)
  if not s or not s.kwSummaryNative then
    return false
  end
  return kwSummarySetStep(stepIdx)
end

function campaign.onHide()
  if s then
    if s.playingPipMovie then
      cc3StopPipMovie()
    end
    if s.playingMovie then
      if game.stopMovie then
        game.stopMovie()
      end
      s.playingMovie = false
    end
  end
  s = nil
end

function campaign.state()
  local listItems = nil
  if s and s.kwNativeUi and s.kwListItems then
    listItems = {}
    for i = 1, 13 do
      local it = s.kwListItems[i]
      listItems[i] = it and {
        index = i,
        id = it.mission and it.mission.id or nil,
        state = it.state,
        playable = it.playable,
        title = it.title,
      } or nil
    end
  end
  return s and {
    mode = s.mode,
    nativeUi = s.kwNativeUi == true,
    screen = s.sname,
    faction = s.faction,
    difficulty = s.difficulty,
    unlockedCount = s.unlockedCount,
    numAvailTows = s.numAvailTows,
    isComplete = s.isComplete == true,
    inChinaTerritory = s.inChinaTerritory == true,
    lastMapName = s.kwLastMapName,
    selectedRegion = s.kwSelectedRegion,
    selectedMedal = s.kwSelectedMedal or 0,
    selectedRibbon1 = s.kwSelectedRibbon1 == true,
    selectedRibbon2 = s.kwSelectedRibbon2 == true,
    nextMission = s.nextMission and {
      id = s.nextMission.id,
      index = s.nextMission.index,
      title = missionTitleOf(s.nextMission),
    } or nil,
    listItems = listItems,
    goToOpen = s.cc3GoToOpen == true,
    playingPipMovie = s.playingPipMovie == true,
    playingMovie = s.playingMovie == true,
    browseAll = s.browseAll,
    towPos = s.towPos,
    towTitle = s.currentTowTitle,
    hotspotCount = #(s.cc3Hotspots or {}),
    selectedMission = s.selectedMission and {
      id = s.selectedMission.id,
      index = s.selectedMission.index,
      title = missionTitleOf(s.selectedMission),
    } or nil,
    summaryTab = s.summaryTab,
    summaryNativeUi = s.kwSummaryNative == true,
    summaryStep = s.kwSummaryStep,
    secondaryComplete = s.kwSumSecondaryComplete,
    newIntelComplete = s.kwSumNewIntelComplete,
    wonLastAvailMission = s.kwSumWonLastAvail,
    justCompletedCampaign = s.kwSumJustCompleted,
    summaryStats = s.kwSumStats,
    summaryPrimary = s.kwSumPrimary,
    summarySecondary = s.kwSumSecondary,
    summaryIntel = s.kwSumIntel,
  } or nil
end

return campaign
