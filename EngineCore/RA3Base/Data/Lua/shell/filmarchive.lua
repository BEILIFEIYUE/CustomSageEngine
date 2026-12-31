-- shell/filmarchive.lua -- CustomSageEngine: Video Archive / 电影档案 (feg_m_filmArchiveTheatre), controller of
-- "feg_m_filmarchivetheatre".
--
-- Screen structure & behaviour (matching feg_m_filmArchiveTheatre):
--   - Three faction tabs (controller "rctrlTop"; duplicate leftover "rctlTopTabs" clips hidden):
--       "radTopLeft"   -> Soviet (default), highlights "mcSelectedLeft",   "tfTopLeft"
--       "radTopCenter" -> Allies,           highlights "mcSelectedCenter", "tfTopCenter"
--       "radTopRight"  -> Japan (Empire),   highlights "mcSelectedRight",  "tfTopRight"
--   - "lbMovieList" + "movieListScrollBar" (11 visible rows x 29px, column 627 + left 5 + right 10)
--   - "filmImageIcon": selected movie's OnDemandTextureImage preview
--   - "tfDescription": selected movie's localized description, outlined
--   - "btnBack" ($BACK), "btnPlay" ($PLAYVIDEO), "btnPlayAll" ($PLAY_ALL)
--   - "movie" (1365 x 768 stage surface): full-screen VP6 + audio playback; ESC stops playback and restores archive UI,
--     or returns to main menu when not playing.
--
-- For scripts (tests): filmarchive.state(), filmarchive.ui(), filmarchive.selectFaction(side),
-- filmarchive.selectMovie(index), filmarchive.play(), filmarchive.playAll(), filmarchive.stopPlayback().

local ui = require("ui")
local button = require("cafe.button")
local listbox = require("cafe.listbox")
local radio = require("cafe.radio")
local scrollbar = require("cafe.scrollbar")

local filmarchive = {}

local COLOR_TAB_ACTIVE = 0xFFFFFF
local COLOR_TAB_IDLE = 0xFFCC00
local LIST_ENTRIES = 11
local ENTRY_HEIGHT = 29
local STAGE_CENTER_X = 682.5
local SUBTITLE_Y = 650
local SUBTITLE_FONT = 16

local TABS = {
  { side = "Soviet", radio = "radTopLeft", indicator = "mcSelectedLeft", label = "tfTopLeft" },
  { side = "Allies", radio = "radTopCenter", indicator = "mcSelectedCenter", label = "tfTopCenter" },
  { side = "Japan", radio = "radTopRight", indicator = "mcSelectedRight", label = "tfTopRight" },
}

local s = nil

local function goBack()
  local shell = require("shell.shell")
  if not shell.busy() then
    shell.go("main")
  end
end

local function estimateSubtitleWidth(str, fontSize)
  local w = 0
  local i, len = 1, #(str or "")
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
    w = w + ((step >= 3) and (fontSize * 1.015) or (fontSize * 0.58))
    i = i + step
  end
  return math.max(24, w)
end

local function hideSubtitle()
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

local function updateSubtitle(mv)
  if not s or not s.subClip or not s.subClip.alive or not s.subTF or not s.subTF.alive then
    return
  end
  if not (mv and mv.playing) or mv.showSubtitles == false or not s.movieSubtitles or #s.movieSubtitles == 0 then
    hideSubtitle()
    return
  end
  local sec = tonumber(mv.seconds) or 0
  local active = nil
  for _, sub in ipairs(s.movieSubtitles) do
    if sec >= sub.startTime and sec < sub.endTime then
      active = sub.text
    end
  end
  if not active or active == "" then
    hideSubtitle()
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

local function restoreAfterPlayback()
  if not s or not s.playing then
    return false
  end
  s.playing = false
  s.playAllMode = false
  s.queue = {}
  s.queuePos = 0
  if game.stopMovie then
    game.stopMovie()
  end
  if s.movieClip and s.movieClip.alive then
    s.movieClip.surface = nil
    s.movieClip.visible = false
  end
  s.movieSubtitles = {}
  hideSubtitle()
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
  game.music("MenuTrack")
  return true
end

local function advancePlaybackQueue()
  if not s or not s.playing then
    return false
  end
  while s.queuePos < #s.queue do
    s.queuePos = s.queuePos + 1
    local entry = s.queue[s.queuePos]
    if entry.movieIndex and s.movies[entry.movieIndex] and s.list then
      s.selected = entry.movieIndex
      s.list:select(entry.movieIndex)
      s.list:show(entry.movieIndex)
      local mv = s.movies[entry.movieIndex]
      if s.preview and s.preview.alive then
        s.preview.imageFits = true
        s.preview.image = mv.image
      end
      if s.tfDescription and s.tfDescription.kind == "text" then
        s.tfDescription.text = (mv.description or "") .. "&Outline"
      end
    end
    if game.playMovie and game.playMovie(entry.file) then
      s.playingFile = entry.file
      hideSubtitle()
      s.movieSubtitles = (game.movieSubtitles and game.movieSubtitles(entry.file)) or {}
      return true
    end
  end
  s.playingFile = nil
  restoreAfterPlayback()
  return false
end

local function startPlaybackQueue(queue, isPlayAll)
  if not s or #queue == 0 or not s.movieClip then
    return false
  end
  if s.playing then
    restoreAfterPlayback()
  end
  s.savedVis = {}
  for _, child in ipairs(s.screen:children()) do
    if (not s.movieClip or child.id ~= s.movieClip.id) and (not s.subBg or child.id ~= s.subBg.id) and (not s.subClip or child.id ~= s.subClip.id) then
      s.savedVis[child.id] = child.visible
      child.visible = false
    end
  end
  s.hadComlink = ui.screen("feg_m_comlink") ~= nil
  if s.hadComlink then
    ui.hide("feg_m_comlink")
  end
  game.music("")
  s.movieClip.x, s.movieClip.y = 0, 0
  s.movieClip.scaleX, s.movieClip.scaleY = 13.65, 7.68
  s.movieClip.alpha = 1
  s.movieClip.color = 0xFFFFFF
  s.movieClip.imageFits = false
  s.movieClip.visible = true
  s.movieClip.surface = "movie"
  s.playing = true
  s.playAllMode = isPlayAll and true or false
  s.queue = queue
  s.queuePos = 0
  return advancePlaybackQueue()
end

local function applyMovieSelection(index)
  if not s then
    return false
  end
  local mv = s.movies[index]
  if not mv then
    s.selected = nil
    if s.preview and s.preview.alive then
      s.preview.image = nil
    end
    if s.tfDescription and s.tfDescription.kind == "text" then
      s.tfDescription.text = ""
    end
    if s.btnPlay then
      s.btnPlay:enable(false)
    end
    return false
  end
  s.selected = index
  if s.list and s.list:selected() ~= index then
    s.list:select(index)
  end
  if s.preview and s.preview.alive then
    s.preview.imageFits = true
    s.preview.image = mv.image
  end
  if s.tfDescription and s.tfDescription.kind == "text" then
    s.tfDescription.text = (mv.description or "") .. "&Outline"
  end
  if s.btnPlay then
    s.btnPlay:enable(mv.unlocked ~= false)
  end
  return true
end

local function applyFaction(side)
  if not s then
    return false
  end
  local tabDef = nil
  for _, t in ipairs(TABS) do
    if t.side:lower() == tostring(side or ""):lower() then
      tabDef = t
      break
    end
  end
  if not tabDef then
    return false
  end
  s.faction = tabDef.side
  if s.tabGroup and s.tabRadios[tabDef.side] then
    s.tabGroup:check(s.tabRadios[tabDef.side])
  end
  for _, t in ipairs(TABS) do
    local active = t.side == tabDef.side
    local ind = s.screen:child(t.indicator)
    if ind then
      ind.visible = active
    end
    local tf = s.screen:child(t.label)
    if tf and tf.kind == "text" then
      tf.textColor = active and COLOR_TAB_ACTIVE or COLOR_TAB_IDLE
    end
  end

  s.movies = game.movieArchive(tabDef.side)
  local titles = {}
  for i, m in ipairs(s.movies) do
    titles[i] = (m.title or m.fileName or "") .. "&Outline"
  end
  if s.list then
    s.list:setColumn(1, titles)
    s.list:scroll(0)
    s.list:select(#s.movies > 0 and 1 or nil)
  end
  if s.btnPlayAll then
    s.btnPlayAll:enable(#s.movies > 0)
  end
  applyMovieSelection(1)
  return true
end

local function playSelected()
  if not s or not s.selected or not s.movies[s.selected] then
    return false
  end
  local mv = s.movies[s.selected]
  local queue = {}
  local files = (mv.files and #mv.files > 0) and mv.files or { mv.file or mv.fileName }
  for _, f in ipairs(files) do
    if f and f ~= "" then
      queue[#queue + 1] = { file = f, movieIndex = s.selected }
    end
  end
  return startPlaybackQueue(queue, false)
end

local function playAll()
  if not s or #s.movies == 0 then
    return false
  end
  local queue = {}
  for idx, mv in ipairs(s.movies) do
    if mv.unlocked ~= false then
      local files = (mv.files and #mv.files > 0) and mv.files or { mv.file or mv.fileName }
      for _, f in ipairs(files) do
        if f and f ~= "" then
          queue[#queue + 1] = { file = f, movieIndex = idx }
        end
      end
    end
  end
  return startPlaybackQueue(queue, true)
end

function filmarchive.onShow(screen)
  s = {
    screen = screen,
    faction = "Soviet",
    movies = {},
    selected = nil,
    tabRadios = {},
    playing = false,
    playAllMode = false,
    playingFile = nil,
    queue = {},
    queuePos = 0,
  }
  local shell = require("shell.shell")
  shell.title(screen)

  s.movieClip = screen:child("movie")
  if s.movieClip then
    s.movieClip.surface = nil
    s.movieClip.visible = false
  end

  -- Hide leftover duplicate radio clips on rctlTopTabs and collect the real rctrlTop tabs
  local topHolders = {}
  for _, child in ipairs(screen:children()) do
    if child.kind == "movieclip" then
      local p = child:params()
      if p and p.m_controller == "rctlTopTabs" then
        child.visible = false
      elseif p and p.m_controller == "rctrlTop" then
        topHolders[child.name] = child
      end
    end
  end

  s.tabGroup = radio.group(function(_, checked)
    if not s then
      return
    end
    for side, btn in pairs(s.tabRadios) do
      if btn == checked then
        applyFaction(side)
        break
      end
    end
  end)
  for _, t in ipairs(TABS) do
    local holder = topHolders[t.radio] or screen:child(t.radio)
    local btn = holder and s.tabGroup:add(holder)
    if btn then
      s.tabRadios[t.side] = btn
    end
  end

  s.preview = screen:child("filmImageIcon")
  s.tfDescription = screen:child("tfDescription")

  local listClip = screen:child("lbMovieList")
  local barClip = screen:child("movieListScrollBar")
  local p = listClip and listClip:params() or {}
  local bar = barClip and scrollbar.new(barClip)
  s.list = listClip and listbox.new(listClip, {
    columns = { { width = 612, left = 5, right = 25 } },
    entryHeight = ENTRY_HEIGHT,
    entries = LIST_ENTRIES,
    width = tonumber(p.m_renderWidth),
    height = tonumber(p.m_renderHeight),
    padding = 0,
    margin = tonumber(p.m_backgroundMargin) or 2,
    background = p.m_BgVisible ~= "false",
    alternate = { tonumber(p.m_backgroundColor1) or 0, tonumber(p.m_backgroundColor2) or 0x280507 },
    scrollbar = bar,
    onSelect = function(_, index)
      applyMovieSelection(index)
    end,
  })
  if s.list and bar then
    bar.clip.x = listClip.x + s.list.width - bar:width()
    bar.clip.y = listClip.y
    bar:setSize(s.list.height)
  end

  local backHolder = screen:child("btnBack")
  local playHolder = screen:child("btnPlay")
  local playAllHolder = screen:child("btnPlayAll")
  if backHolder then
    backHolder.visible = true
  end
  if playHolder then
    playHolder.visible = true
  end
  if playAllHolder then
    playAllHolder.visible = true
  end
  s.btnBack = button.make(backHolder, "$BACK", goBack)
  s.btnPlay = button.make(playHolder, "$PLAYVIDEO", function()
    playSelected()
  end)
  s.btnPlayAll = button.make(playAllHolder, "$PLAY_ALL", function()
    playAll()
  end)

  s.movieSubtitles = {}
  s.currentSubtitleText = nil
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

  applyFaction("Soviet")
end

function filmarchive.onUpdate(screen, dt)
  if s and s.playing then
    local mv = game.movie and game.movie()
    if not mv or mv.ended then
      advancePlaybackQueue()
    else
      updateSubtitle(mv)
    end
  end
end

function filmarchive.onKey(screen, name, down)
  if name == "ESC" and down then
    if s and s.playing then
      restoreAfterPlayback()
      return true
    end
    ui.sound("Gui_GlobalShell_BackButton")
    goBack()
    return true
  end
  return false
end

function filmarchive.onHide(screen)
  if s and s.playing then
    if game.stopMovie then
      game.stopMovie()
    end
    s.playing = false
  end
  s = nil
end

function filmarchive.state()
  return s and {
    faction = s.faction,
    movies = s.movies,
    selected = s.selected,
    selectedMovie = s.selected and s.movies[s.selected] or nil,
    playing = s.playing,
    playAllMode = s.playAllMode,
    playingFile = s.playingFile,
    queueLength = #s.queue,
    queuePos = s.queuePos,
  }
end

function filmarchive.ui()
  return s and {
    tabs = s.tabRadios,
    list = s.list,
    preview = s.preview,
    description = s.tfDescription,
    back = s.btnBack,
    play = s.btnPlay,
    playAll = s.btnPlayAll,
    movie = s.movieClip,
  }
end

function filmarchive.selectFaction(side)
  return applyFaction(side)
end

function filmarchive.selectMovie(index)
  if not s or not s.movies[index] then
    return false
  end
  if s.list then
    s.list:select(index)
    s.list:show(index)
  end
  return applyMovieSelection(index)
end

function filmarchive.play()
  return playSelected()
end

function filmarchive.playAll()
  return playAll()
end

function filmarchive.stopPlayback()
  return restoreAfterPlayback()
end

return filmarchive
