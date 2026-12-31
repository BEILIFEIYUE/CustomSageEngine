-- shell/missionbriefing.lua -- CustomSageEngine: Campaign Mission Briefing & Co-Commander Mode Selection
-- (fes_m_missionBriefing + <mission>_global_briefing), controller of "fes_m_missionbriefing".
--
-- Screen structure & behaviour (matching fes_m_missionBriefing):
--   - Optional full-screen IntroMovie playback on entry (args.playIntro) or when "btnReplayVideo" is clicked;
--     ESC / SPACE skips the intro FMV into Stage 1 (Co-Commander Mode Selection).
--   - Stage 1 ("chooser", Co-Commander Mode Selection):
--       "mcTransmission" (visible, alpha 1): "helpTextScrollList" + "helpTextScrollBar" ($CAMPAIGNMODESELECTIONHELPTEXT)
--       "mcBtnBar1": "btnMainMenu" ($MAIN_MENU_BUTTON -> main), "btnRecruit" ($RECRUIT_BUTTON, disabled offline),
--                    "btnAI" ($AI_BUTTON -> transitions to Stage 2 Global Briefing),
--                    "btnReplayVideo" ($REPLAY_VIDEO_BUTTON -> replays mission IntroMovie)
--   - Stage 2 ("briefing", Animated Global Briefing):
--       "mcBackground" ("_enable"), "dashBoardMC" ("_enable", mission title in "titleMC.titleTF" / "shadowTF")
--       "mcBGMovie": loads <OverviewBackground> APT animation (e.g. "s01_global_briefing"), plays "_run"
--       "mcTalkingHead" ("_enable"): child "movTalkingHead" plays <OverviewTalkingHead> VP6 video (e.g. "SMB01")
--       Music: "BriefingTrack"
--       "mcBtnBar2": "btnMainMenu" ($MAIN_MENU_BUTTON -> main), "btnReplay" ($REPLAY_BUTTON -> restarts briefing),
--                    "btnSkip" ($SKIP while playing, $CONTINUE once finished -> navigates to "objectivesbriefing")
--
-- For scripts (tests): missionbriefing.state(), missionbriefing.ui(), missionbriefing.skipIntro(),
-- missionbriefing.chooseSolo(), missionbriefing.replayVideo(), missionbriefing.replayBriefing(),
-- missionbriefing.continueToObjectives(), missionbriefing.mainMenu().

local ui = require("ui")
local button = require("cafe.button")
local listbox = require("cafe.listbox")
local scrollbar = require("cafe.scrollbar")

local missionbriefing = {}

local HELP_WIDTH = 540
local HELP_LEFT = 0
local HELP_RIGHT = 40
local HELP_RENDER_WIDTH = 580
local HELP_RENDER_HEIGHT = 270
local HELP_ENTRIES = 13
local HELP_ENTRY_HEIGHT = 20
local HELP_FONT = 16

local STAGE_CENTER_X = 682.5
local SUBTITLE_Y = 650
local SUBTITLE_FONT = 16

local s = nil

local function fetchText(key)
  local clean = (key or ""):gsub("^%$", "")
  return ui.string(clean) or ui.string("APT:" .. clean) or clean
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

-- UTF-8 token iterator and pixel-width line wrapper (supports both Latin words and CJK characters)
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

local function applyDashboardTitle()
  if not s or not s.dashBoardMC or not s.dashBoardMC.alive then
    return
  end
  local title = (s.missionData and s.missionData.displayName) or ""
  local titleTF = s.dashBoardMC:find("titleMC.titleTF")
  if titleTF and titleTF.kind == "text" then
    titleTF.text = title .. "&Outline"
  end
  local shadowTF = s.dashBoardMC:find("titleMC.shadowTF")
  if shadowTF and shadowTF.kind == "text" then
    shadowTF.text = title
  end
end

local function estimateSubtitleWidth(str, fontSize)
  local chars = utf8Chars(tostring(str or ""))
  local w = 0
  for _, c in ipairs(chars) do
    w = w + (c.cjk and (fontSize * 1.015) or (fontSize * 0.58))
  end
  return math.max(24, w)
end

local function hideMovieSubtitle()
  if not s then
    return
  end
  s.currentSubtitleText = nil
  if s.subBg and s.subBg.alive then
    s.subBg.visible = false
  end
  if s.subClip and s.subClip.alive then
    s.subClip.visible = false
  end
end

local function loadSubtitlesForMovie(movieName)
  if not s then
    return
  end
  hideMovieSubtitle()
  s.movieSubtitles = (movieName and movieName ~= "" and game.movieSubtitles and game.movieSubtitles(movieName)) or {}
end

local function updateMovieSubtitle()
  if not s or not s.subClip or not s.subClip.alive or not s.subTF or not s.subTF.alive then
    return
  end
  local m = game.movie and game.movie()
  if not (m and m.playing) or m.showSubtitles == false or not s.movieSubtitles or #s.movieSubtitles == 0 then
    hideMovieSubtitle()
    return
  end
  local sec = tonumber(m.seconds) or 0
  local active = nil
  for _, sub in ipairs(s.movieSubtitles) do
    if sec >= sub.startTime and sec < sub.endTime then
      active = sub.text
    end
  end
  if not active or active == "" then
    hideMovieSubtitle()
    return
  end
  local changed = (s.currentSubtitleText ~= active)
  if changed then
    s.currentSubtitleText = active
    s.subTF.text = active
    s.subTF.font = "Lucida Sans"
    s.subTF.fontHeight = SUBTITLE_FONT
    s.subTF.textColor = 0xFFFFFF
  end
  local measured = (not changed and s.subTF.textWidth and s.subTF.textWidth > 4) and s.subTF.textWidth or nil
  local tw = measured or estimateSubtitleWidth(active, SUBTITLE_FONT)
  local boxW, boxH = tw + 16, 24
  if s.subBg and s.subBg.alive then
    s.subBg.x = STAGE_CENTER_X - boxW * 0.5
    s.subBg.y = SUBTITLE_Y
    s.subBg.scaleX = boxW / 100
    s.subBg.scaleY = boxH / 100
    s.subBg.visible = true
  end
  s.subClip.x = STAGE_CENTER_X - tw * 0.5 - 2
  s.subClip.y = SUBTITLE_Y + 1
  s.subClip.visible = true
end

local function processBgCues()
  if not s or s.stage ~= "briefing" or not s.mcBGMovie or not s.mcBGMovie.alive or not s.bgLoaded or not s.bgCues then
    return
  end
  local cur = s.mcBGMovie.frame or 0
  if cur <= 0 then
    return
  end
  local prev = s.lastBgCueFrame or 0
  if cur < prev then
    prev = 0
  end
  if cur > prev then
    for _, cue in ipairs(s.bgCues) do
      if cue.frame > prev and cue.frame <= cur then
        for _, snd in ipairs(cue.sounds or {}) do
          ui.sound(snd)
        end
      end
    end
    s.lastBgCueFrame = cur
  end
end

local function stopTalkingHead()
  if game.stopMovie then
    game.stopMovie()
  end
  if s and s.movTalkingHead and s.movTalkingHead.alive then
    s.movTalkingHead.surface = nil
    s.movTalkingHead.visible = false
  end
  if s then
    s.talkingHeadPlaying = false
    if not s.introPlaying then
      s.movieSubtitles = {}
      hideMovieSubtitle()
    end
  end
end

local function stopIntroPlayback()
  if not s or not s.introPlaying then
    return false
  end
  s.introPlaying = false
  s.introQueue = {}
  s.introPos = 0
  if game.stopMovie then
    game.stopMovie()
  end
  if s.introClip and s.introClip.alive then
    s.introClip.surface = nil
    s.introClip.visible = false
  end
  s.movieSubtitles = {}
  hideMovieSubtitle()
  if s.savedVis and s.screen and s.screen.alive then
    for _, child in ipairs(s.screen:children()) do
      local was = s.savedVis[child.id]
      if was ~= nil then
        child.visible = was
      end
    end
  end
  s.savedVis = nil
  if s.hadComlink and apt.hasScript("shell/comlink") then
    ui.show("feg_m_comlink", nil, require("shell.comlink"))
  end
  s.hadComlink = false
  if s.stage == "chooser" then
    game.music("MenuTrack")
  else
    game.music("BriefingTrack")
  end
  return true
end

local function advanceIntroQueue()
  if not s or not s.introPlaying then
    return false
  end
  while s.introPos < #s.introQueue do
    s.introPos = s.introPos + 1
    local fn = s.introQueue[s.introPos]
    if fn and fn ~= "" and game.playMovie and game.playMovie(fn) then
      s.introCurrentFile = fn
      loadSubtitlesForMovie(fn)
      return true
    end
  end
  s.introCurrentFile = nil
  stopIntroPlayback()
  return false
end

local function startIntroPlayback()
  if not s or not s.introClip or not s.introClip.alive then
    return false
  end
  local files = (s.missionData and s.missionData.introMovieFiles) or {}
  if #files == 0 then
    return false
  end
  if s.introPlaying then
    stopIntroPlayback()
  end
  stopTalkingHead()

  s.savedVis = {}
  for _, child in ipairs(s.screen:children()) do
    if child.id ~= s.introClip.id and (not s.subBg or child.id ~= s.subBg.id) and (not s.subClip or child.id ~= s.subClip.id) then
      s.savedVis[child.id] = child.visible
      child.visible = false
    end
  end
  s.hadComlink = ui.screen("feg_m_comlink") ~= nil
  if s.hadComlink then
    ui.hide("feg_m_comlink")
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
  s.introQueue = {}
  for i, fn in ipairs(files) do
    s.introQueue[i] = fn
  end
  s.introPos = 0
  return advanceIntroQueue()
end

local function enterChooserStage()
  if not s then
    return
  end
  stopTalkingHead()
  s.stage = "chooser"

  if s.mcTransmission and s.mcTransmission.alive then
    s.mcTransmission.visible = true
    s.mcTransmission.alpha = 1
  end
  if s.mcBtnBar1 and s.mcBtnBar1.alive then
    s.mcBtnBar1.visible = true
  end
  if s.mcBtnBar2 and s.mcBtnBar2.alive then
    s.mcBtnBar2.visible = false
  end
  if s.mcBGMovie and s.mcBGMovie.alive then
    s.mcBGMovie:stop()
    s.mcBGMovie.visible = false
  end
  if s.mcBackground and s.mcBackground.alive then
    s.mcBackground:gotoAndPlay("_disable")
  end
  if s.dashBoardMC and s.dashBoardMC.alive then
    s.dashBoardMC:gotoAndPlay("_disable")
    applyDashboardTitle()
  end
  if s.mcTalkingHead and s.mcTalkingHead.alive then
    s.mcTalkingHead:gotoAndPlay("_disable")
  end
  if s.movTalkingHead and s.movTalkingHead.alive then
    s.movTalkingHead.visible = false
  end
  game.music("MenuTrack")
end

local function playGlobalBriefing()
  if not s then
    return false
  end
  s.briefingFinished = false
  if s.btn2.skip then
    s.btn2.skip:setLabel("$SKIP")
    s.skipLabel = "SKIP"
  end

  if s.mcBGMovie and s.mcBGMovie.alive and s.bgLoaded then
    s.mcBGMovie.visible = true
    s.mcBGMovie:gotoAndPlay("_run")
    s.lastBgCueFrame = math.max(0, (s.mcBGMovie.frame or 1) - 1)
    processBgCues()
  end

  stopTalkingHead()
  local thFile = s.missionData and s.missionData.talkingHeadFile
  if thFile and thFile ~= "" and s.movTalkingHead and s.movTalkingHead.alive and game.playMovie then
    -- Inner red frame of mcTalkingHead (geo 45, 396x239) has interior 11..375 x 11..218 (364x207);
    -- 360x203 at (13, 13) leaves an exact 2px black margin inside all 4 sides of the red border.
    s.movTalkingHead.x, s.movTalkingHead.y = 13, 13
    s.movTalkingHead.scaleX, s.movTalkingHead.scaleY = 3.6, 2.03
    s.movTalkingHead.imageFits = false
    s.movTalkingHead.visible = true
    s.movTalkingHead.alpha = 1
    s.movTalkingHead.color = 0xFFFFFF
    s.movTalkingHead.surface = "movie"
    if game.playMovie(thFile) then
      s.talkingHeadPlaying = true
      s.talkingHeadFile = thFile
      loadSubtitlesForMovie(s.missionData.overviewTalkingHead ~= "" and s.missionData.overviewTalkingHead or thFile)
      if #s.movieSubtitles == 0 then
        loadSubtitlesForMovie(thFile)
      end
    else
      s.movTalkingHead.surface = nil
      s.movTalkingHead.visible = false
    end
  end
  return true
end

local function enterBriefingStage()
  if not s then
    return false
  end
  if s.introPlaying then
    stopIntroPlayback()
  end
  s.stage = "briefing"

  if s.mcTransmission and s.mcTransmission.alive then
    s.mcTransmission.visible = false
  end
  if s.mcBtnBar1 and s.mcBtnBar1.alive then
    s.mcBtnBar1.visible = false
  end
  if s.mcBtnBar2 and s.mcBtnBar2.alive then
    s.mcBtnBar2.visible = true
    local waitMC = s.mcBtnBar2:child("waitingMessageMC")
    if waitMC then
      waitMC.visible = false
    end
  end
  if s.mcBackground and s.mcBackground.alive then
    s.mcBackground:gotoAndPlay("_enable")
  end
  if s.dashBoardMC and s.dashBoardMC.alive then
    s.dashBoardMC:gotoAndPlay("_enable")
    applyDashboardTitle()
  end
  if s.mcTalkingHead and s.mcTalkingHead.alive then
    s.mcTalkingHead:gotoAndPlay("_enable")
  end

  if s.mcBGMovie and s.mcBGMovie.alive and not s.bgLoaded then
    local bgScreen = s.missionData and s.missionData.overviewBackground
    if bgScreen and bgScreen ~= "" then
      local ok = s.mcBGMovie:loadMovie(bgScreen)
      s.bgLoaded = ok and true or false
      s.bgScreen = bgScreen
      s.bgCues = (s.bgLoaded and s.mcBGMovie.cues and s.mcBGMovie:cues()) or {}
      s.lastBgCueFrame = 0
    end
  end

  game.music("BriefingTrack")
  playGlobalBriefing()
  return true
end

function missionbriefing.skipIntro()
  return stopIntroPlayback()
end

function missionbriefing.chooseSolo()
  return enterBriefingStage()
end

function missionbriefing.replayVideo()
  return startIntroPlayback()
end

function missionbriefing.replayBriefing()
  if not s or s.stage ~= "briefing" then
    return false
  end
  return playGlobalBriefing()
end

function missionbriefing.continueToObjectives()
  if not s then
    return false
  end
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  if s.introPlaying then
    stopIntroPlayback()
  end
  stopTalkingHead()
  if s.mcBGMovie and s.mcBGMovie.alive then
    s.mcBGMovie:stop()
  end
  s.continuingToObjectives = true
  return shell.go("objectivesbriefing", {
    faction = s.faction,
    mission = s.mission,
    difficulty = s.difficulty,
  })
end

function missionbriefing.mainMenu()
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  if s and s.introPlaying then
    stopIntroPlayback()
  end
  stopTalkingHead()
  game.music("MenuTrack")
  return shell.go("main")
end

function missionbriefing.onShow(screen, args)
  args = args or {}
  local progress = (game.campaignState and game.campaignState()) or {}
  local side = normalizeSide(args.faction or progress.faction or "Soviet")
  local mv, idx = findMissionData(side, args.mission or progress.mission or 1)

  s = {
    screen = screen,
    from = args.from or "main",
    faction = side,
    mission = idx,
    difficulty = args.difficulty or progress.difficulty or "medium",
    missionData = mv,
    stage = "chooser",
    bgLoaded = false,
    bgScreen = nil,
    bgCues = {},
    lastBgCueFrame = 0,
    talkingHeadPlaying = false,
    talkingHeadFile = nil,
    briefingFinished = false,
    skipLabel = "SKIP",
    introPlaying = false,
    introQueue = {},
    introPos = 0,
    introCurrentFile = nil,
    movieSubtitles = {},
    currentSubtitleText = nil,
    continuingToObjectives = false,
    mcBackground = screen:child("mcBackground"),
    mcBGMovie = screen:child("mcBGMovie"),
    mcTransmission = screen:child("mcTransmission"),
    dashBoardMC = screen:child("dashBoardMC"),
    mcBtnBar1 = screen:child("mcBtnBar1"),
    mcBtnBar2 = screen:child("mcBtnBar2"),
    mcTalkingHead = screen:child("mcTalkingHead"),
    btn1 = {},
    btn2 = {},
  }
  s.movTalkingHead = s.mcTalkingHead and s.mcTalkingHead:child("movTalkingHead")
  if s.movTalkingHead then
    s.movTalkingHead.visible = false
  end

  if s.dashBoardMC then
    s.dashBoardMC:on("frame", applyDashboardTitle)
  end
  applyDashboardTitle()

  -- Help listbox inside mcTransmission
  if s.mcTransmission then
    local helpClip = s.mcTransmission:child("helpTextScrollList")
    local helpBar = scrollbar.new(s.mcTransmission:child("helpTextScrollBar"))
    s.helpList = helpClip and listbox.new(helpClip, {
      columns = { { width = HELP_WIDTH, left = HELP_LEFT, right = HELP_RIGHT, fontSize = HELP_FONT } },
      width = HELP_RENDER_WIDTH,
      height = HELP_RENDER_HEIGHT,
      entryHeight = HELP_ENTRY_HEIGHT,
      entries = HELP_ENTRIES,
      padding = 0,
      margin = 3,
      background = true,
      alwaysShowScrollbar = true,
      highlights = false,
      selectable = false,
      scrollbar = helpBar,
    })
    if s.helpList then
      if helpBar then
        helpBar.clip.x = helpClip.x + s.helpList.width - helpBar:width()
        helpBar.clip.y = helpClip.y
        helpBar:setSize(s.helpList.height)
      end
      local helpStr = fetchText("CAMPAIGNMODESELECTIONHELPTEXT")
      local wrapped = wrapLines(helpStr, HELP_WIDTH, HELP_FONT)
      s.helpList:setColumn(1, wrapped)
      s.helpList:refresh()
    end
  end

  -- Stage 1 buttons (mcBtnBar1)
  if s.mcBtnBar1 then
    s.btn1.mainMenu = button.make(s.mcBtnBar1:child("btnMainMenu"), "$MAIN_MENU_BUTTON", missionbriefing.mainMenu)
    s.btn1.recruit = button.make(s.mcBtnBar1:child("btnRecruit"), "$RECRUIT_BUTTON", nil)
    if s.btn1.recruit then
      s.btn1.recruit:enable(false)
    end
    s.btn1.ai = button.make(s.mcBtnBar1:child("btnAI"), "$AI_BUTTON", missionbriefing.chooseSolo)
    s.btn1.replayVideo = button.make(s.mcBtnBar1:child("btnReplayVideo"), "$REPLAY_VIDEO_BUTTON", missionbriefing.replayVideo)
    if s.btn1.replayVideo then
      local hasIntro = mv ~= nil and mv.introMovieFiles ~= nil and #mv.introMovieFiles > 0
      s.btn1.replayVideo:enable(hasIntro)
    end
  end

  -- Stage 2 buttons (mcBtnBar2)
  if s.mcBtnBar2 then
    s.btn2.mainMenu = button.make(s.mcBtnBar2:child("btnMainMenu"), "$MAIN_MENU_BUTTON", missionbriefing.mainMenu)
    s.btn2.replay = button.make(s.mcBtnBar2:child("btnReplay"), "$REPLAY_BUTTON", missionbriefing.replayBriefing)
    s.btn2.skip = button.make(s.mcBtnBar2:child("btnSkip"), "$SKIP", missionbriefing.continueToObjectives)
    local waitMC = s.mcBtnBar2:child("waitingMessageMC")
    if waitMC then
      waitMC.visible = false
    end
  end

  -- Dynamic full-screen clip for IntroMovie playback
  s.introClip = screen:attach("fe_components:MovieComponentSymbol", "introMovieClip", 20000)
                or screen:attach("mcBGMovie", "introMovieClip", 20000)
  if s.introClip then
    s.introClip.visible = false
  end

  -- Dynamic movie subtitle overlay (talking head & intro FMVs)
  s.subBg = screen:attach("std_mousescrollinglistbox:ScrollingListboxSizer", "movieSubtitleBg", 25000)
  if s.subBg then
    s.subBg.image = "color:000000"
    s.subBg.imageFits = false
    s.subBg.alpha = 0.55
    s.subBg.visible = false
  end
  s.subClip = screen:attach("std_mousescrollinglistbox:std_mouseListboxEntryTextElementSymbol", "movieSubtitleClip", 25001)
  if s.subClip then
    local subHit = s.subClip:child("hitRegion")
    if subHit then
      subHit.enabled = false
      subHit.visible = false
    end
    s.subTF = s.subClip:child("textClip")
    if s.subTF and s.subTF.kind == "text" then
      s.subTF.font = "Lucida Sans"
      s.subTF.fontHeight = SUBTITLE_FONT
      s.subTF.textColor = 0xFFFFFF
      s.subTF.text = ""
    end
    s.subClip.visible = false
  end

  -- Preload overviewBackground into mcBGMovie (paused on _wait until Stage 2)
  if s.mcBGMovie and mv and mv.overviewBackground and mv.overviewBackground ~= "" then
    local ok = s.mcBGMovie:loadMovie(mv.overviewBackground)
    s.bgLoaded = ok and true or false
    s.bgScreen = mv.overviewBackground
    if s.bgLoaded then
      s.bgCues = (s.mcBGMovie.cues and s.mcBGMovie:cues()) or {}
      s.mcBGMovie:gotoAndStop("_wait")
      s.mcBGMovie.visible = false
    end
  end

  if args.stage == "briefing" then
    enterBriefingStage()
  else
    enterChooserStage()
    if args.playIntro then
      startIntroPlayback()
    end
  end

  s.watcher = ui.every(100, function()
    if not s then
      return
    end
    if s.introPlaying then
      local m = game.movie and game.movie()
      if not (m and m.playing) then
        advanceIntroQueue()
      end
      return
    end
    if s.stage == "briefing" and not s.briefingFinished then
      local m = game.movie and game.movie()
      local thDone = not (m and m.playing)
      local bgDone = not (s.mcBGMovie and s.mcBGMovie.alive and s.bgLoaded and s.mcBGMovie.playing)
      if thDone and s.talkingHeadPlaying then
        s.talkingHeadPlaying = false
      end
      if thDone and bgDone then
        s.briefingFinished = true
        if s.btn2.skip then
          s.btn2.skip:setLabel("$CONTINUE")
          s.skipLabel = "CONTINUE"
        end
      end
    end
  end)
end

function missionbriefing.onUpdate(screen, ms)
  if not s then
    return
  end
  processBgCues()
  updateMovieSubtitle()
end

function missionbriefing.onKey(screen, key, down, repeated)
  if not s then
    return false
  end
  if s.introPlaying then
    if (key == "ESC" or key == "SPACE" or key == "ENTER" or key == "NUMPADENTER") and down and not repeated then
      stopIntroPlayback()
    end
    return true
  end
  if key == "ESC" then
    if down and not repeated then
      if s.stage == "briefing" then
        missionbriefing.continueToObjectives()
      else
        missionbriefing.mainMenu()
      end
    end
    return true
  elseif key == "ENTER" or key == "NUMPADENTER" then
    if down and not repeated then
      if s.stage == "chooser" then
        missionbriefing.chooseSolo()
      else
        missionbriefing.continueToObjectives()
      end
    end
    return true
  end
  return false
end

function missionbriefing.onHide(screen)
  if s then
    if s.watcher then
      ui.cancel(s.watcher)
      s.watcher = nil
    end
    local keepBriefingMusic = s.continuingToObjectives
    if s.introPlaying then
      stopIntroPlayback()
    end
    stopTalkingHead()
    if not keepBriefingMusic then
      game.music("MenuTrack")
    end
  end
  s = nil
end

function missionbriefing.state()
  return s and {
    faction = s.faction,
    mission = s.mission,
    difficulty = s.difficulty,
    missionId = s.missionData and s.missionData.id or nil,
    missionTitle = s.missionData and s.missionData.displayName or nil,
    stage = s.stage,
    introPlaying = s.introPlaying,
    introFile = s.introCurrentFile,
    bgLoaded = s.bgLoaded,
    bgScreen = s.bgScreen,
    bgFrame = (s.mcBGMovie and s.mcBGMovie.alive and s.mcBGMovie.frame) or 0,
    talkingHeadPlaying = s.talkingHeadPlaying,
    talkingHeadFile = s.talkingHeadFile,
    briefingFinished = s.briefingFinished,
    skipLabel = s.skipLabel,
    subtitleText = s.currentSubtitleText,
    subtitleCount = (s.movieSubtitles and #s.movieSubtitles) or 0,
  }
end

function missionbriefing.ui()
  return s and {
    screen = s.screen,
    btn1 = s.btn1,
    btn2 = s.btn2,
    helpList = s.helpList,
    mcBGMovie = s.mcBGMovie,
    mcTransmission = s.mcTransmission,
    dashBoardMC = s.dashBoardMC,
    mcTalkingHead = s.mcTalkingHead,
    movTalkingHead = s.movTalkingHead,
    introClip = s.introClip,
    subBg = s.subBg,
    subClip = s.subClip,
    subTF = s.subTF,
  }
end

return missionbriefing
