-- cnc3/saveload.lua -- Unified C&C3: Tiberium Wars ("cc3") & Kane's Wrath ("kw") Save / Load / Replay Theater controller.
--
-- Clip tree, frame labels, and gadget names are 100% shared between CC3 and KW:
--   - `args.mode == "replays"` : Replay Theater (`UI` -> `_loadReplayGame`, `MainButtons` -> `_load`)
--   - `args.mode == "load"`    : Load Game (`UI` -> `_loadCampaign` <-> `_loadSkirmish` via `UI.Tabs`, `MainButtons` -> `_load`)
--   - `args.mode == "save"`    : Save Game / Replay (`UI` -> `_saveGame`, `MainButtons` -> `_save`)
-- Embedded `MessageBox` clip is hidden in favor of `cnc3.dialogs.confirm` / `dialogs.alert`.

local ui = require("ui")
local widgets = require("cnc3.widgets")
local dialogs = require("cnc3.dialogs")
local shell = require("cnc3.shell")

local saveload = {}

-- Column widths matching `Column0` (-420.1), `Column1` (-183.85), `Column3` (177.4), `Column4` (302.2) inside `UI`
local LIST_COLUMNS = {
  { width = 236 },
  { width = 360 },
  { width = 125 },
  { width = 112 },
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

local function trimText(raw)
  return tostring(raw or ""):gsub("^%s+", ""):gsub("%s+$", "")
end

local function formatDuration(seconds)
  local secs = math.max(0, math.floor(tonumber(seconds) or 0))
  local m = math.floor(secs / 60)
  local r = secs % 60
  return string.format("%02d:%02d", m, r)
end

local origTextTags = {}

local function localizeStaticTexts(clip, overrides, maxDepth)
  if not clip or not clip.alive then
    return
  end
  local limit = maxDepth or 5
  if clip.kind == "text" then
    local tag = origTextTags[clip.id]
    if not tag then
      tag = (clip.text or ""):gsub("[\r\n]+$", "")
      origTextTags[clip.id] = tag
    end
    if overrides and overrides[tag] ~= nil then
      clip.text = overrides[tag]
    elseif tag:sub(1, 1) == "$" then
      clip.text = widgets.str(tag)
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

local function cleanupUiWidgets()
  if not s then
    return
  end
  widgets.resetScreenState("saveload")
  if s.field then
    s.field:destroy()
    s.field = nil
  end
  if s.detailLabel then
    s.detailLabel.remove()
    s.detailLabel = nil
  end
  for _, c in ipairs(s.dynamicClips or {}) do
    if c and c.alive then
      c:remove()
    end
  end
  s.dynamicClips = {}
  s.autoList = nil
  s.mainList = nil
  s.commentaryCheck = nil
  s.selectedEntry = nil
  s.selectedSource = nil
end

local function goBack()
  local from = s and s.from
  if s and s.onBack then
    s.onBack()
  else
    shell.back(from or "main")
  end
end

local function resolveCampaignMissionTitle(faction, missionIdx)
  if not game.campaigns then
    return string.format("%s Mission %d", tostring(faction or "NOD"), tonumber(missionIdx) or 1)
  end
  for _, cf in ipairs(game.campaigns() or {}) do
    if string.lower(tostring(cf.faction)) == string.lower(tostring(faction or "")) then
      local m = cf.missions and cf.missions[tonumber(missionIdx) or 1]
      if m and m.displayName and m.displayName ~= "" then
        return m.displayName
      end
    end
  end
  return string.format("%s #%d", tostring(faction or "NOD"), tonumber(missionIdx) or 1)
end

local function formatEntryDetails(entry)
  if not entry then
    return ""
  end
  if entry.kind == "replay" then
    local parts = {}
    parts[#parts + 1] = (entry.title or entry.file or "")
    if entry.map and entry.map ~= "" then
      parts[#parts + 1] = tr({ "APT:Map", "APT:TabMap" }, "Map") .. ": " .. entry.map
    end
    if entry.players and entry.players > 0 then
      parts[#parts + 1] = tr({ "APT:HeaderPlayers" }, "Players") .. ": " .. tostring(entry.players)
    end
    if entry.durationStr and entry.durationStr ~= "" then
      parts[#parts + 1] = entry.durationStr
    end
    if entry.date and entry.date ~= "" then
      parts[#parts + 1] = entry.date .. ((entry.time and entry.time ~= "") and (" " .. entry.time) or "")
    end
    return table.concat(parts, "   |   ")
  elseif entry.kind == "campaign" then
    local parts = {}
    if entry.missionName and entry.missionName ~= "" then
      parts[#parts + 1] = entry.missionName
    end
    if entry.faction and entry.faction ~= "" then
      parts[#parts + 1] = tostring(entry.faction)
    end
    if entry.difficulty and entry.difficulty ~= "" then
      local dCap = tostring(entry.difficulty):sub(1, 1):upper() .. tostring(entry.difficulty):sub(2):lower()
      parts[#parts + 1] = widgets.str("$" .. dCap, dCap)
    end
    if entry.date and entry.date ~= "" then
      parts[#parts + 1] = entry.date .. ((entry.time and entry.time ~= "") and (" " .. entry.time) or "")
    end
    return table.concat(parts, "   |   ")
  elseif entry.kind == "sav" then
    local parts = {}
    if entry.name and entry.name ~= "" then
      parts[#parts + 1] = entry.name
    end
    if entry.map and entry.map ~= "" then
      parts[#parts + 1] = entry.map
    end
    if entry.date and entry.date ~= "" then
      parts[#parts + 1] = entry.date .. ((entry.time and entry.time ~= "") and (" " .. entry.time) or "")
    end
    return table.concat(parts, "   |   ")
  end
  return ""
end

local function updateActionButtons()
  if not s then
    return
  end
  local entry = s.selectedEntry
  if s.detailLabel then
    s.detailLabel.setText(formatEntryDetails(entry))
  end

  if s.mode == "save" then
    local typed = trimText(s.field and s.field:text() or "")
    if s.btnSave then
      s.btnSave.setEnabled(#typed > 0)
    end
    if s.btnDelete then
      s.btnDelete.setEnabled(entry ~= nil and entry.deletable ~= false)
    end
  else
    if s.btnLoad then
      s.btnLoad.setEnabled(entry ~= nil and entry.playable ~= false)
    end
    if s.btnDelete then
      s.btnDelete.setEnabled(entry ~= nil and entry.deletable ~= false)
    end
  end
end

local function selectEntryFrom(source, entry)
  if not s then
    return
  end
  s.selectedSource = source
  s.selectedEntry = entry
  if source == "auto" and s.mainList then
    s.mainList:select(nil)
  elseif source == "main" and s.autoList then
    s.autoList:select(nil)
  end
  if s.mode == "save" and s.field and entry and not entry.isAuto then
    s.field:setText(entry.saveName or entry.title or "")
  end
  updateActionButtons()
end

local function collectReplayEntries()
  local autoItems, mainItems = {}, {}
  local raw = (game.replays and game.replays()) or {}
  local sorted = {}
  for _, r in ipairs(raw) do
    sorted[#sorted + 1] = r
  end
  table.sort(sorted, function(a, b)
    if (a.last and true or false) ~= (b.last and true or false) then
      return a.last and true or false
    end
    if (a.date or "") ~= (b.date or "") then
      return (a.date or "") > (b.date or "")
    end
    if (a.time or "") ~= (b.time or "") then
      return (a.time or "") > (b.time or "")
    end
    return tostring(a.file or "") < tostring(b.file or "")
  end)

  local versionStr = (game.version and game.version()) or "1.0"
  for _, r in ipairs(sorted) do
    if r.playable ~= false then
      local mapStr = (r.mapName and r.mapName ~= "") and r.mapName or (r.map or "")
      local dispName = (r.name and r.name ~= "") and r.name
        or (r.last and tr({ "GUI:LastReplay" }, "Last Replay") or tostring(r.file or ""))
      local dur = r.seconds and formatDuration(r.seconds) or ""
      local timeCol = (r.time and r.time ~= "") and r.time or dur
      local row = {
        kind = "replay",
        file = r.file,
        title = dispName,
        saveName = r.file,
        map = mapStr,
        time = r.time or "",
        date = r.date or "",
        players = r.players or 0,
        durationStr = dur,
        version = versionStr,
        playable = r.playable ~= false,
        deletable = true,
        isAuto = r.last and true or false,
        cols = { mapStr, dispName, timeCol, r.date or "" },
      }
      if r.last then
        autoItems[#autoItems + 1] = row
      else
        mainItems[#mainItems + 1] = row
      end
    end
  end
  return autoItems, mainItems
end

local function collectCampaignEntries()
  local autoItems, mainItems = {}, {}
  -- Active profile auto-continue checkpoint (if available)
  if s.mode == "load" and game.campaignState then
    local st = game.campaignState()
    if st and st.hasContinue and st.faction and st.faction ~= "" then
      local mTitle = resolveCampaignMissionTitle(st.faction, st.mission)
      local dStr = tostring(st.difficulty or "medium")
      local autoLabel = tr({ "APT:HeaderAutoSave" }, "Auto Save") .. " (" .. tostring(st.faction) .. ")"
      autoItems[#autoItems + 1] = {
        kind = "campaign",
        id = nil,
        name = autoLabel,
        saveName = autoLabel,
        faction = st.faction,
        mission = st.mission or 1,
        missionName = mTitle,
        difficulty = dStr,
        time = "--:--",
        date = tr({ "APT:Continue" }, "Continue"),
        playable = true,
        deletable = false,
        isAuto = true,
        cols = { mTitle, autoLabel, "--:--", tr({ "APT:Continue" }, "Continue") },
      }
    end
  end

  for _, cs in ipairs((game.campaignSaves and game.campaignSaves()) or {}) do
    local mTitle = (cs.missionName and cs.missionName ~= "") and cs.missionName
      or resolveCampaignMissionTitle(cs.faction, cs.mission)
    local dStr = tostring(cs.difficulty or "medium")
    local dLabel = widgets.str("$" .. dStr:sub(1, 1):upper() .. dStr:sub(2):lower(), dStr)
    local nameWithMeta = string.format("%s [%s - %s]", tostring(cs.name or ""), tostring(cs.faction or ""), dLabel)
    mainItems[#mainItems + 1] = {
      kind = "campaign",
      id = cs.id or cs.name,
      name = cs.name or "",
      saveName = cs.name or "",
      faction = cs.faction,
      mission = cs.mission or 1,
      missionName = mTitle,
      difficulty = dStr,
      time = cs.time or "",
      date = cs.date or "",
      playable = true,
      deletable = true,
      cols = { mTitle, nameWithMeta, cs.time or "", cs.date or "" },
    }
  end
  return autoItems, mainItems
end

local function collectSavedGameEntries()
  local items = {}
  for _, g in ipairs((game.savedGames and game.savedGames()) or {}) do
    local mapStr = (g.mapName and g.mapName ~= "") and g.mapName or tostring(g.file or "")
    local nm = (g.name and g.name ~= "") and g.name or tostring(g.file or "")
    items[#items + 1] = {
      kind = "sav",
      file = g.file,
      name = nm,
      saveName = nm,
      map = mapStr,
      time = g.time or "",
      date = g.date or "",
      playable = true,
      deletable = true,
      cols = { mapStr, nm, g.time or "", g.date or "" },
    }
  end
  return items
end

local function executeLoadOrPlay()
  if not s or not s.selectedEntry then
    return
  end
  local entry = s.selectedEntry
  if entry.kind == "replay" then
    local ok, why = game.playReplay(entry.file)
    if not ok then
      dialogs.alert(
        tr({ "APT:ErrorLoadingReplay", "APT:HeaderLoadSavedReplay" }, "Replay Error"),
        tostring(why or "Unable to play replay.")
      )
    end
  elseif entry.kind == "sav" then
    local ok, why = game.loadSavedGame(entry.file)
    if not ok then
      dialogs.alert(
        tr({ "APT:HeaderLoadSavedGame", "APT:HeaderLoadGame" }, "Load Failed"),
        tostring(why or "Unable to load saved game.")
      )
    end
  elseif entry.kind == "campaign" then
    if game.setCampaignState then
      game.setCampaignState({
        faction = entry.faction,
        mission = entry.mission,
        difficulty = entry.difficulty,
        hasContinue = true,
        markLaunched = true,
      })
    end
    if game.startCampaignMission then
      local ok, why = game.startCampaignMission(entry.faction, entry.mission, entry.difficulty)
      if not ok then
        dialogs.alert(
          tr({ "APT:HeaderLoadSavedGame" }, "Load Campaign"),
          tostring(why or "Unable to start campaign mission.")
        )
      end
    end
  end
end

local buildCurrentView -- forward declaration

local function executeSave()
  if not s or s.mode ~= "save" then
    return
  end
  local name = trimText(s.field and s.field:text() or "")
  if name == "" then
    return
  end

  local function commitSave()
    if s.saveType == "replay" then
      local ok, why = game.saveReplay(name)
      if not ok then
        dialogs.alert(tr({ "APT:HeaderSaveReplay" }, "Save Replay"), tostring(why or "Could not save replay."))
        return
      end
      s.savedName = name
      goBack()
    else
      local st = (game.campaignState and game.campaignState()) or {}
      local cm = (game.campaignMission and game.campaignMission()) or {}
      local fac = s.saveSpec.faction or (cm.faction ~= "" and cm.faction) or st.faction or (widgets.isKW() and "NOD" or "GDI")
      local mis = tonumber(s.saveSpec.mission) or (cm.mission and cm.mission > 0 and cm.mission) or st.mission or 1
      local diff = s.saveSpec.difficulty or (cm.difficulty ~= "" and cm.difficulty) or st.difficulty or "medium"
      local ok = game.saveCampaignSlot and game.saveCampaignSlot(name, fac, mis, diff)
      if not ok then
        dialogs.alert(tr({ "APT:HeaderSaveGame" }, "Save Game"), "Could not save campaign slot.")
        return
      end
      s.savedName = name
      goBack()
    end
  end

  local exists = false
  for _, item in ipairs(s.mainEntries or {}) do
    if string.lower(tostring(item.saveName or "")) == string.lower(name) then
      exists = true
      break
    end
  end
  if exists then
    dialogs.confirm({
      title = s.saveType == "replay" and "$HeaderSaveReplay" or "$HeaderSaveGame",
      message = tr({ "APT:OverwriteSaveConfirmation" }, "A save with this name already exists. Overwrite it?"),
      onYes = commitSave,
    })
  else
    commitSave()
  end
end

local function executeDelete()
  if not s or not s.selectedEntry or s.selectedEntry.deletable == false then
    return
  end
  local entry = s.selectedEntry
  dialogs.confirm({
    title = "$Delete",
    message = tr({ "APT:DeleteGameConfirmation" }, "Are you sure you want to delete the selected file?"),
    onYes = function()
      if entry.kind == "replay" and game.deleteReplay then
        game.deleteReplay(entry.file)
      elseif entry.kind == "sav" and game.deleteSavedGame then
        game.deleteSavedGame(entry.file)
      elseif entry.kind == "campaign" and game.deleteCampaignSave then
        game.deleteCampaignSave(entry.id or entry.name)
      end
      if s then
        buildCurrentView()
      end
    end,
  })
end

local function wireLoadTabs(tabsClip)
  if not tabsClip or not tabsClip.alive then
    return
  end
  if s.tab == "skirmish" then
    tabsClip:gotoAndStop("_skirmish")
    local activeLbl = tabsClip:child("TabSkirmish")
    if activeLbl then
      widgets.setText(activeLbl, tr({ "APT:TabSkirmish" }, "Skirmish"))
    end
    local campBtn = tabsClip:child("CampaignTab")
    if campBtn then
      widgets.button(campBtn, tr({ "APT:TabCampaign" }, "Campaign"), function()
        saveload.selectTab("campaign")
      end)
    end
  else
    tabsClip:gotoAndStop("_campaign")
    local activeLbl = tabsClip:child("TabCampaign")
    if activeLbl then
      widgets.setText(activeLbl, tr({ "APT:TabCampaign" }, "Campaign"))
    end
    local skirmBtn = tabsClip:child("SkirmishTab")
    if skirmBtn then
      widgets.button(skirmBtn, tr({ "APT:TabSkirmish" }, "Skirmish"), function()
        saveload.selectTab("skirmish")
      end)
    end
  end
end

buildCurrentView = function()
  if not s or not s.uiClip or not s.uiClip.alive then
    return
  end
  cleanupUiWidgets()

  local uiClip = s.uiClip
  local mainBtns = s.mainBtns
  local th = widgets.theme()

  if s.mode == "replays" then
    shell.title(s.screen, "$HeaderLoadSavedReplay")
    uiClip:gotoAndStop("_loadReplayGame")
    localizeStaticTexts(uiClip, {
      ["MISSION"] = tr({ "APT:Map", "APT:TabMap" }, "Map"),
      ["NAME"]    = tr({ "APT:Name", "APT:HeaderPlayerName" }, "Name"),
      ["TIME"]    = tr({ "APT:Time" }, "Time"),
      ["DATE"]    = tr({ "APT:Date" }, "Date"),
    })

    local commHolder = uiClip:child("AddCommentary")
    if commHolder and commHolder.alive then
      s.commentaryCheck = widgets.checkbox(commHolder, false, nil, { enabled = false })
      if s.commentaryCheck then
        table.insert(s.dynamicClips, s.commentaryCheck.clip)
      end
    end

    local autoEntries, mainEntries = collectReplayEntries()
    s.autoEntries = autoEntries
    s.mainEntries = mainEntries

    local autoHolder = uiClip:child("2~AutoSaveList")
    if autoHolder and autoHolder.alive then
      s.autoList = widgets.listbox(autoHolder, {
        rowHeight = 20,
        fontSize = 12,
        columns = LIST_COLUMNS,
        alwaysFireSelect = true,
        onSelect = function(_, row)
          selectEntryFrom("auto", row)
        end,
        onDoubleClick = function(_, row)
          selectEntryFrom("auto", row)
          executeLoadOrPlay()
        end,
      })
      if s.autoList then
        table.insert(s.dynamicClips, s.autoList.clip)
        s.autoList:setItems(autoEntries, nil)
      end
    end

    local mainHolder = uiClip:child("2~GameList")
    if mainHolder and mainHolder.alive then
      s.mainList = widgets.listbox(mainHolder, {
        rowHeight = 21,
        fontSize = 13,
        columns = LIST_COLUMNS,
        alwaysFireSelect = true,
        onSelect = function(_, row)
          selectEntryFrom("main", row)
        end,
        onDoubleClick = function(_, row)
          selectEntryFrom("main", row)
          executeLoadOrPlay()
        end,
      })
      if s.mainList then
        table.insert(s.dynamicClips, s.mainList.clip)
        s.mainList:setItems(mainEntries, nil)
      end
    end

    if #mainEntries > 0 and s.mainList then
      s.mainList:select(1)
      selectEntryFrom("main", mainEntries[1])
    elseif #autoEntries > 0 and s.autoList then
      s.autoList:select(1)
      selectEntryFrom("auto", autoEntries[1])
    end

  elseif s.mode == "save" then
    local isReplaySave = (s.saveType == "replay")
    shell.title(s.screen, isReplaySave and "$HeaderSaveReplay" or "$HeaderSaveGame")
    uiClip:gotoAndStop("_saveGame")
    localizeStaticTexts(uiClip, {
      ["MISSION"] = isReplaySave and tr({ "APT:Map" }, "Map") or tr({ "APT:Mission" }, "Mission"),
      ["NAME"]    = tr({ "APT:Name" }, "Name"),
      ["TIME"]    = tr({ "APT:Time" }, "Time"),
      ["DATE"]    = tr({ "APT:Date" }, "Date"),
    })

    local entries = {}
    if isReplaySave then
      local _, savedReps = collectReplayEntries()
      entries = savedReps
    else
      local _, campSaves = collectCampaignEntries()
      entries = campSaves
    end
    s.autoEntries = {}
    s.mainEntries = entries

    local listHolder = uiClip:child("4~GameList")
    if listHolder and listHolder.alive then
      s.mainList = widgets.listbox(listHolder, {
        rowHeight = 21,
        fontSize = 13,
        columns = LIST_COLUMNS,
        alwaysFireSelect = true,
        onSelect = function(_, row)
          selectEntryFrom("main", row)
        end,
      })
      if s.mainList then
        table.insert(s.dynamicClips, s.mainList.clip)
        s.mainList:setItems(entries, nil)
      end
    end

    local inputHolder = uiClip:child("4~FileNameTextEntry")
    if inputHolder and inputHolder.alive then
      s.field = widgets.textinput(inputHolder, s.defaultName or "", function()
        updateActionButtons()
      end, {
        maxLength = 40,
        placeholder = tr({ "APT:NameFile" }, "Enter save file name"),
        onEnter = function()
          executeSave()
        end,
      })
      if s.field then
        s.field:focus(true)
      end
    end

  else
    -- `mode == "load"` (with `s.tab == "campaign"` or `"skirmish"`)
    shell.title(s.screen, "$HeaderLoadSavedGame")
    if s.tab == "skirmish" then
      uiClip:gotoAndStop("_loadSkirmish")
      localizeStaticTexts(uiClip, {
        ["MISSION"] = tr({ "APT:Map", "APT:TabMap" }, "Map"),
        ["NAME"]    = tr({ "APT:Name" }, "Name"),
        ["TIME"]    = tr({ "APT:Time" }, "Time"),
        ["DATE"]    = tr({ "APT:Date" }, "Date"),
      })
      wireLoadTabs(uiClip:child("Tabs"))

      local savEntries = collectSavedGameEntries()
      s.autoEntries = {}
      s.mainEntries = savEntries

      local listHolder = uiClip:child("3~GameList")
      if listHolder and listHolder.alive then
        s.mainList = widgets.listbox(listHolder, {
          rowHeight = 21,
          fontSize = 13,
          columns = LIST_COLUMNS,
          alwaysFireSelect = true,
          onSelect = function(_, row)
            selectEntryFrom("main", row)
          end,
          onDoubleClick = function(_, row)
            selectEntryFrom("main", row)
            executeLoadOrPlay()
          end,
        })
        if s.mainList then
          table.insert(s.dynamicClips, s.mainList.clip)
          s.mainList:setItems(savEntries, (#savEntries > 0) and 1 or nil)
          if #savEntries > 0 then
            selectEntryFrom("main", savEntries[1])
          end
        end
      end
    else
      uiClip:gotoAndStop("_loadCampaign")
      localizeStaticTexts(uiClip, {
        ["MISSION"] = tr({ "APT:Mission" }, "Mission"),
        ["NAME"]    = tr({ "APT:Name" }, "Name"),
        ["TIME"]    = tr({ "APT:Time" }, "Time"),
        ["DATE"]    = tr({ "APT:Date" }, "Date"),
      })
      wireLoadTabs(uiClip:child("Tabs"))

      local autoEntries, campEntries = collectCampaignEntries()
      s.autoEntries = autoEntries
      s.mainEntries = campEntries

      local autoHolder = uiClip:child("3~AutoSaveList")
      if autoHolder and autoHolder.alive then
        s.autoList = widgets.listbox(autoHolder, {
          rowHeight = 21,
          fontSize = 13,
          columns = LIST_COLUMNS,
          alwaysFireSelect = true,
          onSelect = function(_, row)
            selectEntryFrom("auto", row)
          end,
          onDoubleClick = function(_, row)
            selectEntryFrom("auto", row)
            executeLoadOrPlay()
          end,
        })
        if s.autoList then
          table.insert(s.dynamicClips, s.autoList.clip)
          s.autoList:setItems(autoEntries, nil)
        end
      end

      local mainHolder = uiClip:child("3~GameList")
      if mainHolder and mainHolder.alive then
        s.mainList = widgets.listbox(mainHolder, {
          rowHeight = 21,
          fontSize = 13,
          columns = LIST_COLUMNS,
          alwaysFireSelect = true,
          onSelect = function(_, row)
            selectEntryFrom("main", row)
          end,
          onDoubleClick = function(_, row)
            selectEntryFrom("main", row)
            executeLoadOrPlay()
          end,
        })
        if s.mainList then
          table.insert(s.dynamicClips, s.mainList.clip)
          s.mainList:setItems(campEntries, nil)
        end
      end

      if #campEntries > 0 and s.mainList then
        s.mainList:select(1)
        selectEntryFrom("main", campEntries[1])
      elseif #autoEntries > 0 and s.autoList then
        s.autoList:select(1)
        selectEntryFrom("auto", autoEntries[1])
      end
    end
  end

  -- Selected item metadata bar at bottom of `UI` panel (for load & replay modes)
  if s.mode ~= "save" then
    s.detailLabel = widgets.label(uiClip, formatEntryDetails(s.selectedEntry), -420, 460, {
      size = 13,
      color = th.gold,
      maxChars = 110,
      name = "cnc3_saveload_detail",
      depth = 61000,
    })
  end

  -- Wire bottom `MainButtons` (`_save` vs `_load`)
  if mainBtns and mainBtns.alive then
    if s.mode == "save" then
      mainBtns:gotoAndStop("_save")
      s.btnCancel = widgets.button(mainBtns:child("Cancel"), "$Cancel", goBack)
      s.btnSave   = widgets.button(mainBtns:child("Save"),   "$Save",   executeSave)
      s.btnDelete = widgets.button(mainBtns:child("Delete"), "$Delete", executeDelete)
      s.btnLoad   = nil
    else
      mainBtns:gotoAndStop("_load")
      local loadLabel = (s.mode == "replays") and tr({ "APT:Load", "APT:Play" }, "Load") or "$Load"
      s.btnCancel = widgets.button(mainBtns:child("Cancel"), "$Back",   goBack)
      s.btnLoad   = widgets.button(mainBtns:child("Load"),   loadLabel, executeLoadOrPlay)
      s.btnDelete = widgets.button(mainBtns:child("Delete"), "$Delete", executeDelete)
      s.btnSave   = nil
    end
  end

  updateActionButtons()
end

function saveload.selectTab(tab)
  if not s then
    return false
  end
  local want = (string.lower(tostring(tab or "")) == "skirmish") and "skirmish" or "campaign"
  if s.mode ~= "load" then
    s.mode = "load"
  end
  s.tab = want
  buildCurrentView()
  return true
end

function saveload.setMode(mode, tab)
  if not s then
    return false
  end
  local m = string.lower(tostring(mode or "load"))
  if m == "replay" or m == "replays" then
    s.mode = "replays"
  elseif m == "save" then
    s.mode = "save"
  else
    s.mode = "load"
    if tab then
      s.tab = (string.lower(tostring(tab)) == "skirmish") and "skirmish" or "campaign"
    end
  end
  buildCurrentView()
  return true
end

function saveload.choose(fileOrNameOrIndex)
  if not s then
    return false
  end
  if type(fileOrNameOrIndex) == "number" then
    local idx = fileOrNameOrIndex
    if s.mainEntries and s.mainEntries[idx] and s.mainList then
      s.mainList:select(idx)
      selectEntryFrom("main", s.mainEntries[idx])
      return true
    end
    return false
  end
  local q = string.lower(tostring(fileOrNameOrIndex or ""))
  for i, r in ipairs(s.mainEntries or {}) do
    if string.lower(tostring(r.file or "")) == q or string.lower(tostring(r.saveName or "")) == q then
      if s.mainList then
        s.mainList:select(i)
      end
      selectEntryFrom("main", r)
      return true
    end
  end
  for i, r in ipairs(s.autoEntries or {}) do
    if string.lower(tostring(r.file or "")) == q or string.lower(tostring(r.saveName or "")) == q then
      if s.autoList then
        s.autoList:select(i)
      end
      selectEntryFrom("auto", r)
      return true
    end
  end
  return false
end

function saveload.onShow(screen, args)
  args = args or {}
  screen:gotoAndStop(14) -- settled `_open` frame where `UI` and `MainButtons` are at full alpha=1

  -- Hide embedded `MessageBox` clip by default (confirmations use `cnc3.dialogs.confirm`)
  local mb = screen:child("MessageBox")
  if mb and mb.alive then
    mb:gotoAndStop(2)
    mb.visible = false
    mb.enabled = false
  end

  -- Set Commander welcome banner (`Difficulty` -> `Commander:Commander NameFlash`)
  local cmdBanner = screen:child("Difficulty")
  if cmdBanner and cmdBanner.alive then
    cmdBanner:gotoAndStop("_commanderDone")
    local prof = (game.currentProfile and game.currentProfile()) or "Player"
    local welcome = widgets.formatCommander(prof, { "APT:WelcomeCommanderName", "APT:CommanderProfileName" }, "Commander")
    widgets.setText(cmdBanner, welcome, { shadow = true })
  end

  local rawMode = string.lower(tostring(args.mode or "load"))
  local mode = "load"
  if rawMode == "replays" or rawMode == "replay" then
    mode = "replays"
  elseif rawMode == "save" then
    mode = "save"
  end

  local tab = (string.lower(tostring(args.tab or "campaign")) == "skirmish") and "skirmish" or "campaign"

  s = {
    screen = screen,
    uiClip = screen:child("UI"),
    mainBtns = screen:child("MainButtons"),
    mode = mode,
    tab = tab,
    saveType = args.saveType or (args.replay and "replay" or "campaign"),
    saveSpec = {
      faction = args.faction,
      mission = args.mission,
      difficulty = args.difficulty,
    },
    defaultName = args.defaultName or "",
    from = args.from or "main",
    onBack = args.onBack,
    dynamicClips = {},
    autoEntries = {},
    mainEntries = {},
    selectedEntry = nil,
    selectedSource = nil,
  }

  buildCurrentView()
end

function saveload.onHide()
  cleanupUiWidgets()
  s = nil
end

function saveload.onKey(screen, key, down, repeated, shift, caps)
  if not s then
    return false
  end
  if dialogs.isOpen() then
    return false
  end
  if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
    return true
  end
  if down and not repeated then
    if key == "ESC" or key == "ESCAPE" then
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      goBack()
      return true
    elseif key == "ENTER" or key == "RETURN" or key == "NUMPADENTER" then
      if s.mode == "save" then
        executeSave()
      elseif s.selectedEntry then
        executeLoadOrPlay()
      end
      return true
    elseif key == "DEL" or key == "DELETE" then
      if s.selectedEntry and s.selectedEntry.deletable ~= false then
        executeDelete()
        return true
      end
    end
  end
  return false
end

function saveload.state()
  return s and {
    mode = s.mode,
    tab = s.tab,
    autoCount = #(s.autoEntries or {}),
    mainCount = #(s.mainEntries or {}),
    selected = s.selectedEntry and (s.selectedEntry.file or s.selectedEntry.saveName) or nil,
    selectedSource = s.selectedSource,
    input = s.field and s.field:text() or nil,
    saved = s.savedName,
  } or nil
end

return saveload
