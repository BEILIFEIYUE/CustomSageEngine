-- shell/objectivesbriefing.lua -- CustomSageEngine: Campaign Tactical Objectives Briefing & Co-Commander / Difficulty Setup
-- (fes_m_objectivesBriefing + <mission>_objective_briefing), controller of "fes_m_objectivesbriefing".
--
-- Screen structure & behaviour (matching fes_m_objectivesBriefing):
--   - ScreenTitleBarSymbol ($MISSION_BRIEFING)
--   - Left map panel ("panelMap"):
--       "tfMissionName": short mission display name
--       "mcMapClip": loads <BriefingFLA> APT tactical map animation (e.g. "s01_objective_briefing"), plays "_run"
--       "btnReplayMap": $REPLAY_BRIEFING (play_buttonContentMC), restarts tactical map animation
--   - Top right tabs ("rctlTopTabs"):
--       "radTopLeft"  ($MISSION_OBJECTIVES&Outline) -> shows "panelSummary"
--       "radTopRight" ($MISSION_COMMANDERS&Outline) -> shows "panelCoCommanders"
--       ("panelChat" hidden in solo AI mode)
--   - "panelSummary": "objectiveList" + "objectiveListScrollBar" (mission summary & primary objectives)
--   - "panelCoCommanders": RenderImage portrait ("CocommanderPortrait"), "CoCommanderName",
--                          "AI_descriptionList" + "AL_descriptionistScrollBar"
--   - "panelDifficulty": "ddDifficulty" ($EASYDIFFICULTY / $MEDIUMDIFFICULTY / $HARDDIFFICULTY)
--   - "commanderPanelMC": "commanderNameTF" (active profile), "co_commanderNameTF" (AI Co-Commander),
--                         "gfxCmdrCheckmark" & "gfxCoCmdrCheckmark"
--   - Bottom buttons:
--       "btnBack" ($BACK -> returns to Stage 2 of "missionbriefing"; ESC too)
--       "btnMainMenu" (hidden in solo AI mode, matching original fes_m_objectivesBriefing)
--       "btnPlay" ($PLAY -> records campaign state & autosave slot WITHOUT loading actual 3D map, transitions through
--                  feg_m_load EngagingContent screen for that mission, then returns to "main")
--
-- For scripts (tests): objectivesbriefing.state(), objectivesbriefing.ui(), objectivesbriefing.selectTab(tab),
-- objectivesbriefing.selectDifficulty(diff), objectivesbriefing.replayMap(), objectivesbriefing.back(),
-- objectivesbriefing.play().

local ui = require("ui")
local button = require("cafe.button")
local dropdown = require("cafe.dropdown")
local listbox = require("cafe.listbox")
local radio = require("cafe.radio")
local scrollbar = require("cafe.scrollbar")

local objectivesbriefing = {}

local OBJ_WIDTH, OBJ_LEFT, OBJ_RIGHT = 415, 1, 40
local OBJ_RENDER_WIDTH, OBJ_RENDER_HEIGHT = 456, 203
local OBJ_ENTRIES, OBJ_ENTRY_HEIGHT, OBJ_FONT = 10, 20, 16

local AI_WIDTH, AI_LEFT, AI_RIGHT = 288, 1, 33
local AI_RENDER_WIDTH, AI_RENDER_HEIGHT = 322, 165
local AI_ENTRIES, AI_ENTRY_HEIGHT, AI_FONT = 8, 20, 16

local DIFFICULTY_VALUES = { "easy", "medium", "hard" }
local DIFFICULTY_KEYS = { "$EASYDIFFICULTY", "$MEDIUMDIFFICULTY", "$HARDDIFFICULTY" }

local s = nil

local function pureUprising()
  return game.uprisingMode and game.uprisingMode() == "pure"
end

local function fetchText(key)
  local clean = (key or ""):gsub("^%$", "")
  return ui.string(clean) or ui.string("APT:" .. clean) or clean
end

local function normalizeSide(raw)
  local low = tostring(raw or ""):lower()
  if low:find("yuriko", 1, true) then
    return "Yuriko"
  elseif low:find("allies", 1, true) or low:find("allied", 1, true) then
    return "Allies"
  elseif low:find("japan", 1, true) or low:find("empire", 1, true) or low:find("rising", 1, true) then
    return "Japan"
  end
  return "Soviet"
end

local function normalizeDifficulty(raw)
  local low = tostring(raw or "medium"):lower()
  if low == "easy" or low == "1" then
    return "easy", 1
  elseif low == "hard" or low == "3" then
    return "hard", 3
  end
  return "medium", 2
end

local function utf8Chars(str)
  local out = {}
  local i, len = 1, #str
  while i <= len do
    local b = str:byte(i)
    local step = 1
    if b >= 0xF0 then
      step = 4
    elseif b >= 0xE0 then
      step = 3
    elseif b >= 0xC0 then
      step = 2
    end
    out[#out + 1] = { ch = str:sub(i, i + step - 1), cjk = (step >= 3) }
    i = i + step
  end
  return out
end

local function trimLeadingSpace(str)
  local out = tostring(str or ""):gsub("^%s+", "")
  while out:sub(1, 3) == "\227\128\128" do
    out = out:sub(4):gsub("^%s+", "")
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
      local tokens = {}
      local k = 1
      while k <= #chars do
        if chars[k].cjk then
          tokens[#tokens + 1] = { text = chars[k].ch, w = cjkW, space = false }
          k = k + 1
        elseif chars[k].ch:match("%s") then
          while k <= #chars and not chars[k].cjk and chars[k].ch:match("%s") do
            k = k + 1
          end
          tokens[#tokens + 1] = { text = " ", w = fontSize * 0.32, space = true }
        else
          local word = {}
          while k <= #chars and not chars[k].cjk and not chars[k].ch:match("%s") do
            word[#word + 1] = chars[k].ch
            k = k + 1
          end
          local wStr = table.concat(word)
          tokens[#tokens + 1] = { text = wStr, w = #word * latinW, space = false }
        end
      end

      local OPENING_PUNCT = { ["“"] = true, ["‘"] = true, ["（"] = true, ["《"] = true, ["「"] = true, ["『"] = true, ["【"] = true }
      local CLOSING_PUNCT = { ["。"] = true, ["，"] = true, ["、"] = true, ["！"] = true, ["？"] = true, ["；"] = true, ["："] = true,
                              ["”"] = true, ["’"] = true, ["）"] = true, ["》"] = true, ["」"] = true, ["』"] = true, ["】"] = true }
      local cur, curW = "", 0
      for _, tok in ipairs(tokens) do
        if tok.space then
          if cur ~= "" and curW + tok.w <= availPx then
            cur = cur .. " "
            curW = curW + tok.w
          end
        else
          if cur ~= "" and curW + tok.w > availPx and not CLOSING_PUNCT[tok.text] then
            local tail3 = #cur > 3 and cur:sub(-3) or nil
            if tail3 and OPENING_PUNCT[tail3] then
              lines[#lines + 1] = (cur:sub(1, -4):gsub("%s+$", ""))
              cur, curW = tail3 .. tok.text, cjkW + tok.w
            else
              lines[#lines + 1] = (cur:gsub("%s+$", ""))
              cur, curW = tok.text, tok.w
            end
          else
            cur = cur .. tok.text
            curW = curW + tok.w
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

local function findMissionData(side, missionIdx)
  local campaigns = (game.campaigns and game.campaigns()) or {}
  for _, cf in ipairs(campaigns) do
    if cf.faction == side then
      local list = cf.missions or {}
      local idx = math.max(1, math.min(tonumber(missionIdx) or 1, math.max(1, #list)))
      return list[idx], idx
    end
  end
  return nil, tonumber(missionIdx) or 1
end

local function findPortraitClip(panel)
  if not panel then
    return nil
  end
  for _, o in ipairs(panel:children()) do
    if o.kind == "movieclip" then
      local p = o:params()
      if p and (p._imageMap == "CocommanderPortrait" or p._type == "RenderImage") then
        return o
      end
    end
  end
  for _, o in ipairs(panel:children()) do
    if o.depth == 3 and o.kind == "movieclip" then
      return o
    end
  end
  return nil
end

local function applyTab(tab)
  if not s then
    return false
  end
  local want = (tab == "commander" or tab == 2) and "commander" or "objectives"
  s.tab = want
  if s.panelChat and s.panelChat.alive then
    s.panelChat.visible = false
  end
  if s.panelSummary and s.panelSummary.alive then
    s.panelSummary.visible = (want == "objectives")
  end
  if s.panelCoCommanders and s.panelCoCommanders.alive then
    s.panelCoCommanders.visible = (want == "commander")
  end
  if s.tabGroup then
    local target = (want == "commander") and s.tabRight or s.tabLeft
    if target and s.tabGroup:checked() ~= target then
      s.tabGroup:check(target)
    end
  end
  return true
end

local function applyDifficulty(diff)
  if not s then
    return false
  end
  local norm, idx = normalizeDifficulty(diff)
  s.difficulty = norm
  if s.ddDifficulty and s.ddDifficulty:index() ~= idx then
    s.ddDifficulty:select(idx)
  end
  if game.setCampaignState then
    game.setCampaignState({
      faction = s.faction,
      mission = s.mission,
      difficulty = norm,
    })
  end
  return true
end

local function stopLastVo()
  if s and s.lastVoPlayed and ui.stopSound then
    ui.stopSound(s.lastVoPlayed)
    s.lastVoPlayed = nil
  end
end

local function resetSubtitlePanel()
  if not s then
    return
  end
  s.subtitleVisible = false
  s.subtitleText = nil
  if s.subtitleTF and s.subtitleTF.alive then
    s.subtitleTF.text = ""
  end
  if s.subtitleMC and s.subtitleMC.alive then
    s.subtitleMC:gotoAndStop("_init")
  end
end

local function showTacticalSubtitle(rawKey)
  if not s or not s.subtitleMC or not s.subtitleMC.alive then
    return
  end
  if game.showSubtitles and not game.showSubtitles() then
    return
  end
  local text = fetchText(rawKey)
  if not text or text == "" then
    return
  end
  s.subtitleText = text
  if s.subtitleTF and s.subtitleTF.alive then
    s.subtitleTF.text = text
  end
  if not s.subtitleVisible or (s.subtitleMC.frame and s.subtitleMC.frame >= 20) then
    s.subtitleVisible = true
    s.subtitleMC:gotoAndPlay("_fadeIn")
  end
end

local function hideTacticalSubtitle()
  if not s or not s.subtitleMC or not s.subtitleMC.alive then
    return
  end
  if s.subtitleVisible then
    s.subtitleVisible = false
    s.subtitleMC:gotoAndPlay("_fadeOut")
  end
end

local function processMapCues()
  if not s or not s.mcMapClip or not s.mcMapClip.alive or not s.mapLoaded or not s.mapCues then
    return
  end
  local cur = s.mcMapClip.frame or 0
  if cur <= 0 then
    return
  end
  local prev = s.lastCueFrame or 0
  if cur < prev then
    prev = 0
  end
  if cur > prev then
    for _, cue in ipairs(s.mapCues) do
      if cue.frame > prev and cue.frame <= cur then
        local isVo = (cue.subtitle ~= nil and cue.subtitle ~= "")
        if isVo then
          stopLastVo()
        end
        for _, snd in ipairs(cue.sounds or {}) do
          ui.sound(snd)
          if isVo then
            s.lastVoPlayed = snd
          end
        end
        if cue.subtitle and cue.subtitle ~= "" then
          showTacticalSubtitle(cue.subtitle)
        elseif cue.showSubtitle and s.subtitleText then
          if not s.subtitleVisible and s.subtitleMC and s.subtitleMC.alive and (not game.showSubtitles or game.showSubtitles()) then
            s.subtitleVisible = true
            s.subtitleMC:gotoAndPlay("_fadeIn")
          end
        end
        if cue.hideSubtitle then
          hideTacticalSubtitle()
        end
      end
    end
    s.lastCueFrame = cur
  end
end

local function applyCommander(which)
  if not s or not s.missionData then
    return false
  end
  local list = s.missionData.commanders or {}
  if #list == 0 then
    return false
  end
  local picked, pickedIdx = nil, nil
  if type(which) == "number" then
    if which >= 1 and which <= #list then
      picked, pickedIdx = list[which], which
    end
  elseif type(which) == "string" and which ~= "" then
    local low = which:lower()
    for i, cc in ipairs(list) do
      if tostring(cc.portrait or ""):lower() == low
         or tostring(cc.personality or ""):lower() == low
         or tostring(cc.name or ""):lower() == low then
        picked, pickedIdx = cc, i
        break
      end
    end
  end
  if not picked then
    return false
  end
  s.commander = picked
  s.commanderIndex = pickedIdx
  s.commanderExplicit = (pickedIdx and pickedIdx > 1) or false
  if s.portraitClip and s.portraitClip.alive then
    s.portraitClip.image = (picked.portrait ~= "" and picked.portrait) or nil
  end
  if s.panelCoCommanders and s.panelCoCommanders.alive then
    local tfCoName = s.panelCoCommanders:child("CoCommanderName")
    if tfCoName and tfCoName.kind == "text" then
      tfCoName.text = ((picked.name) or "") .. "&Outline"
    end
  end
  if s.aiDescList then
    local wrapped = wrapLines(picked.description or "", AI_WIDTH, AI_FONT)
    s.aiDescList:setColumn(1, wrapped)
    s.aiDescList:refresh()
  end
  if s.commanderPanelMC and s.commanderPanelMC.alive then
    local tfCo = s.commanderPanelMC:child("co_commanderNameTF")
    if tfCo and tfCo.kind == "text" then
      tfCo.text = picked.name or ""
    end
  end
  return true
end

function objectivesbriefing.selectTab(tab)
  return applyTab(tab)
end

function objectivesbriefing.selectDifficulty(diff)
  return applyDifficulty(diff)
end

function objectivesbriefing.selectCommander(which)
  return applyCommander(which)
end

function objectivesbriefing.replayMap()
  if not s or not s.mcMapClip or not s.mcMapClip.alive or not s.mapLoaded then
    return false
  end
  stopLastVo()
  resetSubtitlePanel()
  s.mcMapClip:gotoAndPlay("_run")
  s.lastCueFrame = math.max(0, (s.mcMapClip.frame or 1) - 1)
  local sub = s.mcMapClip:child("briefingMC")
  if sub then
    sub:gotoAndPlay(1)
  end
  processMapCues()
  return true
end

local function briefingTrackForSide(side)
  return (pureUprising() and side == "Yuriko") and "YurikoBriefingTrack" or "BriefingTrack"
end

local function stopIntroPlayback()
  if not s or not s.introPlaying then
    return false
  end
  s.introPlaying = false
  if game.stopMovie then
    game.stopMovie()
  end
  if s.introClip and s.introClip.alive then
    s.introClip.surface = nil
    s.introClip.visible = false
  end
  if s.introSavedVis and s.screen and s.screen.alive then
    for _, child in ipairs(s.screen:children()) do
      local was = s.introSavedVis[child.id]
      if was ~= nil then
        child.visible = was
      end
    end
  end
  s.introSavedVis = nil
  game.music(briefingTrackForSide(s.faction))
  return true
end

local function tryStartIntroPlayback()
  if not s or not s.introClip or not game.playMovie then
    return false
  end
  local files = (s.missionData and s.missionData.introMovieFiles) or {}
  local started = false
  for _, fn in ipairs(files) do
    if fn and fn ~= "" and game.playMovie(fn) then
      started = true
      break
    end
  end
  if not started then
    return false
  end
  s.introSavedVis = {}
  for _, child in ipairs(s.screen:children()) do
    if child.id ~= s.introClip.id then
      s.introSavedVis[child.id] = child.visible
      child.visible = false
    end
  end
  game.music("")
  s.introClip.x, s.introClip.y = 0, 0
  s.introClip.scaleX, s.introClip.scaleY = 13.65, 7.68
  s.introClip.alpha = 1
  s.introClip.color = 0xFFFFFF
  s.introClip.imageFits = false
  s.introClip.visible = true
  s.introClip.surface = "movie"
  s.introPlaying = true
  return true
end

function objectivesbriefing.back()
  if not s then
    return false
  end
  if s.introPlaying then
    stopIntroPlayback()
    return true
  end
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  stopLastVo()
  if pureUprising() then
    return shell.go(s.from or "main")
  end
  s.goingBackToBriefing = true
  return shell.go("missionbriefing", {
    faction = s.faction,
    mission = s.mission,
    difficulty = s.difficulty,
    stage = "briefing",
  })
end

function objectivesbriefing.play()
  if not s then
    return false
  end
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  stopLastVo()
  if game.setCampaignState then
    game.setCampaignState({
      faction = s.faction,
      mission = s.mission,
      difficulty = s.difficulty,
      hasContinue = true,
      markLaunched = true,
    })
  end
  local launch = (game.launch and game.launch()) or {}
  local uiScript = tostring(launch.ui or "")
  local dryRunUiTest = (uiScript == "tests/shell/campaign" or uiScript == "tests/shell/rau_campaign_challenge")
  if not dryRunUiTest and game.startCampaignMission then
    local cmdrOverride = nil
    if s.commanderExplicit and s.commander then
      cmdrOverride = (s.commander.personality and s.commander.personality ~= "" and s.commander.personality)
                     or s.commander.portrait
    end
    local ok = game.startCampaignMission(s.faction, s.mission, s.difficulty, cmdrOverride)
    if ok then
      s.launched = true
      if shell.has("engagingload") then
        return shell.go("engagingload", {
          mapName = (s.missionData and s.missionData.mapName) or "",
          faction = s.faction,
          mission = s.mission,
        })
      end
      return true
    end
  end
  s.launched = true
  if shell.has("engagingload") then
    return shell.go("engagingload", {
      simulated = true,
      mapName = (s.missionData and s.missionData.mapName) or "",
      faction = s.faction,
      mission = s.mission,
      returnTo = "main",
    })
  end
  return shell.go("main")
end

function objectivesbriefing.onShow(screen, args)
  args = args or {}
  local shell = require("shell.shell")
  shell.title(screen)

  local progress = (game.campaignState and game.campaignState()) or {}
  local side = normalizeSide(args.faction or progress.faction or "Soviet")
  local mv, idx = findMissionData(side, args.mission or progress.mission or 1)
  local diff, diffIdx = normalizeDifficulty(args.difficulty or progress.difficulty or "medium")
  local commander = (mv and mv.commanders and mv.commanders[1]) or nil

  s = {
    screen = screen,
    from = args.from or "main",
    faction = side,
    mission = idx,
    difficulty = diff,
    missionData = mv,
    commander = commander,
    commanderIndex = commander and 1 or 0,
    commanderExplicit = false,
    tab = "objectives",
    mapLoaded = false,
    mapScreen = nil,
    mapCues = {},
    lastCueFrame = 0,
    lastVoPlayed = nil,
    subtitleVisible = false,
    subtitleText = nil,
    introPlaying = false,
    introSavedVis = nil,
    launched = false,
    goingBackToBriefing = false,
    panelChat = screen:child("panelChat"),
    panelSummary = screen:child("panelSummary"),
    panelCoCommanders = screen:child("panelCoCommanders"),
    panelDifficulty = screen:child("panelDifficulty"),
    panelMap = screen:child("panelMap"),
    commanderPanelMC = screen:child("commanderPanelMC"),
    subtitleMC = screen:child("subtitleMC"),
    buttons = {},
  }

  -- Uprising Yuriko campaign uses chapter header tokens ($CHAPTER_BRIEFING, $CHAPTER_OBJECTIVE_PANEL_TITLE, $CHAPTER_DIFFICULTY)
  if pureUprising() and side == "Yuriko" then
    local mcTitle = screen:child("mcTitle")
    if mcTitle then
      local chTitle = fetchText("CHAPTER_BRIEFING")
      local tTF = mcTitle:child("titleTF")
      local sTF = mcTitle:child("shadowTF")
      if tTF and tTF.kind == "text" then
        tTF.text = chTitle .. "&Outline"
      end
      if sTF and sTF.kind == "text" then
        sTF.text = chTitle
      end
    end
    local tfObjHeader = screen:child("tfObjectiveTitle")
    if tfObjHeader and tfObjHeader.kind == "text" then
      tfObjHeader.text = fetchText("CHAPTER_OBJECTIVE_PANEL_TITLE")
    end
    local tfDiffHeader = screen:child("tfDifficultyTitle")
    if tfDiffHeader and tfDiffHeader.kind == "text" then
      tfDiffHeader.text = fetchText("CHAPTER_DIFFICULTY")
    end
  end

  if s.panelChat then
    s.panelChat.visible = false
  end
  local startsIn = screen:child("mcGameStartsIn")
  if startsIn then
    startsIn.visible = false
  end
  if s.subtitleMC then
    local subTF = s.subtitleMC:find("textMC.subtitleTF")
    if subTF and subTF.kind == "text" then
      s.subtitleTF = subTF
      subTF.text = ""
    end
    s.subtitleMC:gotoAndStop("_init")
  end

  -- Top tabs (Objectives vs Co-Commander; absent in Uprising single-player fes_m_objectivesBriefing)
  if screen:child("radTopLeft") or screen:child("radTopRight") then
    s.tabGroup = radio.group(function(_, picked)
      if picked == s.tabRight then
        applyTab("commander")
      else
        applyTab("objectives")
      end
    end)
    s.tabLeft = s.tabGroup:add(screen:child("radTopLeft"))
    s.tabRight = s.tabGroup:add(screen:child("radTopRight"))
  end

  -- Left tactical map panel (nested inside panelMap in RA3, placed directly on screen root in Uprising)
  local mapHost = s.panelMap or screen
  if mapHost then
    local tfName = mapHost:child("tfMissionName")
    if tfName and tfName.kind == "text" then
      local mTitle = (mv and (mv.shortDisplayName or mv.displayName)) or ""
      tfName.text = mTitle
    end
    s.mcMapClip = mapHost:child("mcMapClip")
    if s.mcMapClip and mv and mv.briefingFLA and mv.briefingFLA ~= "" then
      local ok = s.mcMapClip:loadMovie(mv.briefingFLA)
      s.mapLoaded = ok and true or false
      s.mapScreen = mv.briefingFLA
      if s.mapLoaded then
        s.mapCues = (s.mcMapClip.cues and s.mcMapClip:cues()) or {}
        s.mcMapClip.visible = true
        s.mcMapClip:gotoAndPlay("_run")
        s.lastCueFrame = math.max(0, (s.mcMapClip.frame or 1) - 1)
        local sub = s.mcMapClip:child("briefingMC")
        if sub then
          sub:gotoAndPlay(1)
        end
        processMapCues()
      end
    end
    local replayHolder = mapHost:child("btnReplayMap")
    s.buttons.replayMap = button.make(replayHolder, "$REPLAY_BRIEFING", objectivesbriefing.replayMap, {
      content = "fes_m_objectivesbriefing:play_buttonContentMC",
    })
    if replayHolder and side == "Yuriko" and #s.mapCues == 0 and (not s.mcMapClip or (s.mcMapClip.frames or 1) <= 1) then
      replayHolder.visible = false
    end
  end

  -- Summary / Objectives list (nested inside panelSummary in RA3, placed directly on screen root in Uprising)
  local summaryHost = s.panelSummary or screen
  local objClip = summaryHost and summaryHost:child("objectiveList")
  if objClip then
    local objBar = scrollbar.new(summaryHost:child("objectiveListScrollBar"))
    local objParams = objClip:params() or {}
    local paramEntries = tonumber(objParams.m_numEntries) or 0
    local objEntries = (paramEntries >= 6 and paramEntries) or (s.panelSummary and OBJ_ENTRIES or 17)
    local objHeight = s.panelSummary and OBJ_RENDER_HEIGHT or (objEntries * OBJ_ENTRY_HEIGHT + 4)
    s.objectiveList = listbox.new(objClip, {
      columns = { { width = OBJ_WIDTH, left = OBJ_LEFT, right = OBJ_RIGHT, fontSize = OBJ_FONT } },
      width = OBJ_RENDER_WIDTH,
      height = objHeight,
      entryHeight = OBJ_ENTRY_HEIGHT,
      entries = objEntries,
      padding = 0,
      margin = 2,
      background = true,
      alwaysShowScrollbar = true,
      highlights = false,
      selectable = false,
      scrollbar = objBar,
    })
    if s.objectiveList then
      if objBar then
        objBar.clip.x = objClip.x + s.objectiveList.width - objBar:width()
        objBar.clip.y = objClip.y
        objBar:setSize(s.objectiveList.height)
      end
      local lines = {}
      local objs = (mv and mv.objectives) or {}
      local unnumberedOverview = (side == "Yuriko" and #objs == 1)
      for i, objText in ipairs(objs) do
        local formatted = unnumberedOverview and tostring(objText) or string.format("%d. %s", i, objText)
        for _, ln in ipairs(wrapLines(formatted, OBJ_WIDTH, OBJ_FONT)) do
          lines[#lines + 1] = ln
        end
      end
      if #lines == 0 and mv and mv.briefingSummary and mv.briefingSummary ~= "" then
        for _, ln in ipairs(wrapLines(mv.briefingSummary, OBJ_WIDTH, OBJ_FONT)) do
          lines[#lines + 1] = ln
        end
      end
      if #lines == 0 then
        lines[1] = " "
      end
      s.objectiveList:setColumn(1, lines)
      s.objectiveList:refresh()
    end
  end

  -- AI Co-Commander panel
  if s.panelCoCommanders then
    s.portraitClip = findPortraitClip(s.panelCoCommanders)
    if s.portraitClip then
      s.portraitClip.imageFits = true
      s.portraitClip.image = (commander and commander.portrait ~= "" and commander.portrait) or nil
    end
    local tfCoName = s.panelCoCommanders:child("CoCommanderName")
    if tfCoName and tfCoName.kind == "text" then
      tfCoName.text = ((commander and commander.name) or "") .. "&Outline"
    end
    local aiClip = s.panelCoCommanders:child("AI_descriptionList")
    local aiBar = scrollbar.new(s.panelCoCommanders:child("AL_descriptionistScrollBar"))
    s.aiDescList = aiClip and listbox.new(aiClip, {
      columns = { { width = AI_WIDTH, left = AI_LEFT, right = AI_RIGHT, fontSize = AI_FONT } },
      width = AI_RENDER_WIDTH,
      height = AI_RENDER_HEIGHT,
      entryHeight = AI_ENTRY_HEIGHT,
      entries = AI_ENTRIES,
      padding = 0,
      margin = 2,
      background = true,
      alwaysShowScrollbar = true,
      highlights = false,
      selectable = false,
      scrollbar = aiBar,
    })
    if s.aiDescList then
      if aiBar then
        aiBar.clip.x = aiClip.x + s.aiDescList.width - aiBar:width()
        aiBar.clip.y = aiClip.y
        aiBar:setSize(s.aiDescList.height)
      end
      local bio = (commander and commander.description) or ""
      local wrapped = wrapLines(bio, AI_WIDTH, AI_FONT)
      s.aiDescList:setColumn(1, wrapped)
      s.aiDescList:refresh()
    end
  end

  -- Difficulty drop-down (nested inside panelDifficulty in RA3, placed directly on screen root in Uprising)
  local diffHost = s.panelDifficulty or screen
  local ddHolder = diffHost and diffHost:child("ddDifficulty")
  if ddHolder then
    s.ddDifficulty = dropdown.new(ddHolder, {
      onChange = function(_, _, val)
        applyDifficulty(val)
      end,
    })
    if s.ddDifficulty then
      local labels = {}
      for i, k in ipairs(DIFFICULTY_KEYS) do
        labels[i] = fetchText(k)
      end
      s.ddDifficulty:setData(labels, DIFFICULTY_VALUES)
      s.ddDifficulty:select(diffIdx)
      s.ddDifficulty:enable(true)
    end
  end

  -- Game Commanders slot summary panel
  if s.commanderPanelMC then
    local pName = (game.currentProfile and game.currentProfile()) or "Player"
    local tfPlayer = s.commanderPanelMC:child("commanderNameTF")
    if tfPlayer and tfPlayer.kind == "text" then
      tfPlayer.text = pName
    end
    local tfCo = s.commanderPanelMC:child("co_commanderNameTF")
    if tfCo and tfCo.kind == "text" then
      tfCo.text = (commander and commander.name) or ""
    end
    local chk1 = s.commanderPanelMC:child("gfxCmdrCheckmark")
    if chk1 then
      chk1.visible = true
    end
    local chk2 = s.commanderPanelMC:child("gfxCoCmdrCheckmark")
    if chk2 then
      chk2.visible = true
    end
  end

  -- Bottom buttons (btnMainMenu hidden in solo AI mode, matching original fes_m_objectivesBriefing)
  local btnMain = screen:child("btnMainMenu")
  if btnMain then
    btnMain.visible = false
  end
  s.buttons.back = button.make(screen:child("btnBack"), "$BACK", objectivesbriefing.back)
  s.buttons.play = button.make(screen:child("btnPlay"), "$PLAY", objectivesbriefing.play)

  applyTab(args.tab or "objectives")
  game.music(briefingTrackForSide(side))

  if pureUprising() and args.playIntro then
    s.introClip = screen:attach("fe_components:MovieComponentSymbol", "introMovieClip", 20000)
                  or screen:attach("std_mousescrollinglistbox:ScrollingListboxSizer", "introMovieClip", 20000)
    if s.introClip then
      s.introClip.visible = false
      s.introClip:on("press", function()
        if s and s.introPlaying then
          stopIntroPlayback()
        end
      end)
      tryStartIntroPlayback()
    end
  end
end

function objectivesbriefing.onUpdate(screen, ms)
  if not s then
    return
  end
  if s.introPlaying then
    local m = game.movie and game.movie()
    if not (m and m.playing) then
      stopIntroPlayback()
    end
    return
  end
  processMapCues()
end

function objectivesbriefing.onKey(screen, key, down, repeated)
  if s and s.introPlaying then
    if down and not repeated and (key == "ESC" or key == "SPACE" or key == "ENTER" or key == "NUMPADENTER") then
      stopIntroPlayback()
    end
    return true
  end
  if s and s.ddDifficulty and s.ddDifficulty:isOpen() and key == "ESC" then
    if down and not repeated then
      s.ddDifficulty:close()
    end
    return true
  end
  if key == "ESC" then
    if down and not repeated then
      objectivesbriefing.back()
    end
    return true
  elseif key == "ENTER" or key == "NUMPADENTER" then
    if down and not repeated then
      objectivesbriefing.play()
    end
    return true
  end
  return false
end

function objectivesbriefing.onHide(screen)
  if s then
    if s.introPlaying and game.stopMovie then
      game.stopMovie()
    end
    stopLastVo()
    if s.ddDifficulty then
      s.ddDifficulty:close(true)
    end
    if not s.goingBackToBriefing then
      game.music("MenuTrack")
    end
  end
  s = nil
end

function objectivesbriefing.state()
  return s and {
    faction = s.faction,
    mission = s.mission,
    missionId = s.missionData and s.missionData.id or nil,
    missionTitle = s.missionData and s.missionData.shortDisplayName or nil,
    difficulty = s.difficulty,
    tab = s.tab,
    mapLoaded = s.mapLoaded,
    mapScreen = s.mapScreen,
    mapFrame = (s.mcMapClip and s.mcMapClip.alive and s.mcMapClip.frame) or 0,
    commanderName = s.commander and s.commander.name or nil,
    commanderPortrait = s.commander and s.commander.portrait or nil,
    commanderCount = (s.missionData and s.missionData.commanders and #s.missionData.commanders) or 0,
    objectiveCount = (s.missionData and s.missionData.objectives and #s.missionData.objectives) or 0,
    mapCueCount = (s.mapCues and #s.mapCues) or 0,
    lastVoPlayed = s.lastVoPlayed,
    subtitleVisible = s.subtitleVisible,
    subtitleText = s.subtitleText,
    launched = s.launched,
  }
end

function objectivesbriefing.ui()
  return s and {
    screen = s.screen,
    tabLeft = s.tabLeft,
    tabRight = s.tabRight,
    objectiveList = s.objectiveList,
    aiDescList = s.aiDescList,
    portraitClip = s.portraitClip,
    ddDifficulty = s.ddDifficulty,
    mcMapClip = s.mcMapClip,
    subtitleMC = s.subtitleMC,
    subtitleTF = s.subtitleTF,
    replayMap = s.buttons.replayMap,
    back = s.buttons.back,
    play = s.buttons.play,
  }
end

return objectivesbriefing
