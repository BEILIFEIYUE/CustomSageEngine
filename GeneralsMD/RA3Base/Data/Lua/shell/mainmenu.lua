-- shell/mainmenu.lua -- OpenCNC (R7.7): the main menu (feg_m_mainMenu3D), the controller of the screen
-- "feg_m_mainmenu3d".
--
-- The screen, and what its class did (done here): a room seen in 3D (obj.xrotation, .yrotation, .z; Flash's
-- perspective): the city's wall (wallMC: x 1450, y 1040, z 60, turned 328 degrees about y), the floor (floorMC: x 900,
-- y 610, laid flat: 90 about x, 358 about y), the Statue of Liberty (libertyMC: 738, 90, z -230, 23 about y), the
-- hammer and sickle (hammerMC: 1050, 570, z 420, 352 about x, 37 about y); the menu (mainMenuUI, an accordion,
-- cafe/accordion.lua: x 280, y 160, turned 328 about y). Hidden: the campaign's menu (newLoadContinueMenuUI), the
-- credits (creditMC), the ComLink's prompt, the new profile's prompt, the button guard.
-- The menu: TUTORIAL; CAMPAIGN (New, Load, Continue, Chapters); VERSUS (Skirmish, Online, Network); PROFILES (Manage,
-- Stats, Transmission Log, Replay Theater); OPTIONS (Settings, Credits); EXIT. Here VERSUS > Skirmish goes to the
-- skirmish's setup (shell.go("skirmish")), VERSUS > Network (R9.2) to the network games' lobby (shell.go("lanlobby")),
-- OPTIONS > Settings to the options (shell.go("options")), PROFILES > Replay Theater (R7.8) to the replays on file
-- (shell.go("saveload", { mode = "load" })) and EXIT ends the game (as the original: no question); the campaign, the
-- tutorial, online games, profiles and credits are not there (their items disabled). The wall's bombs and airships move (shell/wall.lua); the music is MenuTrack
-- (game.music: the next of its four tracks each time it starts, nothing new while it plays).
--
-- For scripts (tests): mainmenu.menu() -> the accordion (cafe/accordion.lua); mainmenu.HEADINGS.

local ui = require("ui")
local accordion = require("cafe.accordion")
local button = require("cafe.button")
local wall = require("shell.wall")

local mainmenu = {}

local ROOM_RA3 = {
  -- name, x, y, z, xrotation, yrotation
  { "wallMC", 1450, 1040, 60, 0, 328 },
  { "floorMC", 900, 610, 0, 90, 358 },
  { "libertyMC", 738, 90, -230, 0, 23 },
  { "hammerMC", 1050, 570, 420, 352, 37 },
  { "mainMenuUI", 280, 160, 0, 0, 328 },
}
local ROOM_RAU = {
  -- Uprising feg_m_mainMenu3D 3D stage layout (replaces libertyMC with personalityImageMC, floorMC at z = 30)
  { "wallMC", 1450, 1040, 60, 0, 328 },
  { "floorMC", 900, 610, 30, 90, 358 },
  { "personalityImageMC", 600, 90, -230, 0, 23 },
  { "hammerMC", 1050, 570, 420, 352, 37 },
  { "mainMenuUI", 280, 160, 0, 0, 328 },
}
local HIDDEN = { "newLoadContinueMenuUI", "creditMC", "comLinkPrompt", "newProfileMC", "buttonGuard" }

local TUTORIAL = 1
local CAMPAIGN_NEW, CAMPAIGN_LOAD, CAMPAIGN_CONTINUE, CAMPAIGN_CHAPTERS = { 2, 1 }, { 2, 2 }, { 2, 3 }, { 2, 4 }
local SKIRMISH, NETWORK = { 3, 1 }, { 3, 3 }
local PROFILES, STATS, FILMARCHIVE, REPLAYS = { 4, 1 }, { 4, 2 }, { 4, 3 }, { 4, 4 }
local SETTINGS, CREDITS = { 5, 1 }, { 5, 2 }
local HEADINGS_RA3 = {
  { label = "$Tutorial_MenuButton" },
  { label = "$Campaign_MenuButton", items = {
      { label = "$CampaignMenu_NewButton", enabled = false }, { label = "$CampaignMenu_LoadButton", enabled = false },
      { label = "$CampaignMenu_ContinueButton", enabled = false }, { label = "$CampaignMenu_ChaptersButton", enabled = false } } },
  { label = "$Versus_MenuButton", items = {
      { label = "$Skirmish_MenuButton" }, { label = "$Online_MenuButton", enabled = false },
      { label = "$Network_MenuButton", enabled = false } } },
  { label = "$Profiles_MenuButton", items = {
      { label = "$Manage_MenuButton", enabled = false }, { label = "$Stats_MenuButton", enabled = false },
      { label = "$TransmissionLog_MenuButton", enabled = false }, { label = "$ReplayTheater_MenuButton", enabled = false } } },
  { label = "$Options_MenuButton", items = {
      { label = "$Setting_MenuButton" }, { label = "$Credits_MenuButton" } } },
  { label = "$Exit_MenuButton" },
}
local HEADINGS_RAU = {
  { label = "$Tutorial_MenuButton" },
  { label = "$Campaign_MenuButton", items = {
      { label = "$APT:CAMPAIGNMENU_RECAPVIDEO", enabled = false },
      { label = "$CampaignMenu_NewButton", enabled = false }, { label = "$CampaignMenu_LoadButton", enabled = false },
      { label = "$CampaignMenu_ContinueButton", enabled = false }, { label = "$CampaignMenu_ChaptersButton", enabled = false } } },
  { label = "$Scenario_MenuButton", enabled = false },
  { label = "$Skirmish_MenuButton" },
  { label = "$Profiles_MenuButton", items = {
      { label = "$Manage_MenuButton", enabled = false },
      { label = "$TransmissionLog_MenuButton", enabled = false }, { label = "$ReplayTheater_MenuButton", enabled = false } } },
  { label = "$Options_MenuButton", items = {
      { label = "$Setting_MenuButton" }, { label = "$Credits_MenuButton" } } },
  { label = "$Exit_MenuButton" },
}
mainmenu.HEADINGS = HEADINGS_RA3
local EXIT = 6
local rauPersonalityIdx = 0

local function pureUprising()
  return game.uprisingMode and game.uprisingMode() == "pure"
end

local s = nil

local function clicked(heading, item)
  local shell = require("shell.shell")
  if pureUprising() then
    if heading == 7 and not item then
      ui.quit()
    elseif heading == 1 and not item then
      shell.go("tutorial")
    elseif heading == 2 and item == 1 then
      mainmenu.playRecap()
    elseif heading == 2 and item == 2 then
      shell.go("factionmenu")
    elseif heading == 2 and item == 3 then
      shell.go("saveload", { mode = "campaign_load" })
    elseif heading == 2 and item == 4 then
      local st = (game.campaignState and game.campaignState()) or {}
      shell.go("objectivesbriefing", {
        faction = st.faction or "Soviet",
        mission = st.mission or 1,
        difficulty = st.difficulty or "medium",
        playIntro = false,
        from = "main",
      })
    elseif heading == 2 and item == 5 then
      shell.go("chapterselect")
    elseif heading == 3 and not item then
      shell.go("scenariomap")
    elseif heading == 4 and not item then
      shell.go("skirmish")
    elseif heading == 5 and item == 1 then
      shell.go("profiles")
    elseif heading == 5 and item == 2 then
      shell.go("filmarchive")
    elseif heading == 5 and item == 3 then
      shell.go("saveload", { mode = "load" })
    elseif heading == 6 and item == 1 then
      shell.go("options")
    elseif heading == 6 and item == 2 then
      mainmenu.openCredits()
    end
    return
  end
  if heading == EXIT and not item then
    ui.quit()
  elseif heading == TUTORIAL and not item then
    shell.go("tutorial")
  elseif heading == CAMPAIGN_NEW[1] and item == CAMPAIGN_NEW[2] then
    shell.go("factionmenu")
  elseif heading == CAMPAIGN_LOAD[1] and item == CAMPAIGN_LOAD[2] then
    shell.go("saveload", { mode = "campaign_load" })
  elseif heading == CAMPAIGN_CONTINUE[1] and item == CAMPAIGN_CONTINUE[2] then
    local st = (game.campaignState and game.campaignState()) or {}
    shell.go("missionbriefing", {
      faction = st.faction or "Soviet",
      mission = st.mission or 1,
      difficulty = st.difficulty or "medium",
      playIntro = false,
      from = "main",
    })
  elseif heading == CAMPAIGN_CHAPTERS[1] and item == CAMPAIGN_CHAPTERS[2] then
    shell.go("chapterselect")
  elseif heading == SKIRMISH[1] and item == SKIRMISH[2] then
    shell.go("skirmish")
  elseif heading == NETWORK[1] and item == NETWORK[2] then
    shell.go("lanlobby")
  elseif heading == PROFILES[1] and item == PROFILES[2] then
    shell.go("profiles")
  elseif heading == STATS[1] and item == STATS[2] then
    shell.go("stats")
  elseif heading == FILMARCHIVE[1] and item == FILMARCHIVE[2] then
    shell.go("filmarchive")
  elseif heading == REPLAYS[1] and item == REPLAYS[2] then
    shell.go("saveload", { mode = "load" })
  elseif heading == SETTINGS[1] and item == SETTINGS[2] then
    shell.go("options")
  elseif heading == CREDITS[1] and item == CREDITS[2] then
    mainmenu.openCredits()
  end
end

local SUBTITLE_Y = 650
local SUBTITLE_FONT = 16
local STAGE_CENTER_X = 682.5

local function estimateSubWidth(str, fontSize)
  local w = 0
  local i, len = 1, #(str or "")
  while i <= len do
    local b = str:byte(i)
    local step = (b >= 0xF0 and 4) or (b >= 0xE0 and 3) or (b >= 0xC0 and 2) or 1
    w = w + ((step >= 3) and (fontSize * 1.015) or (fontSize * 0.58))
    i = i + step
  end
  return math.max(24, w)
end

local function hideRecapSubtitle()
  if not s then
    return
  end
  s.recapSubText = nil
  if s.recapSubBg and s.recapSubBg.alive then
    s.recapSubBg.visible = false
  end
  if s.recapSubClip and s.recapSubClip.alive then
    s.recapSubClip.visible = false
  end
end

local function updateRecapSubtitle()
  if not s or not s.recapPlaying or not s.recapSubClip or not s.recapSubTF then
    return
  end
  local m = game.movie and game.movie()
  if not (m and m.playing) then
    mainmenu.stopRecap()
    return
  end
  if m.showSubtitles == false or not s.recapSubs or #s.recapSubs == 0 then
    hideRecapSubtitle()
    return
  end
  local sec = tonumber(m.seconds) or 0
  local active = nil
  for _, sub in ipairs(s.recapSubs) do
    if sec >= sub.startTime and sec < sub.endTime then
      active = sub.text
    end
  end
  if not active or active == "" then
    hideRecapSubtitle()
    return
  end
  local changed = (s.recapSubText ~= active)
  if changed then
    s.recapSubText = active
    s.recapSubTF.text = active
    s.recapSubTF.font = "Lucida Sans"
    s.recapSubTF.fontHeight = SUBTITLE_FONT
    s.recapSubTF.textColor = 0xFFFFFF
  end
  local measured = (not changed and s.recapSubTF.textWidth and s.recapSubTF.textWidth > 4) and s.recapSubTF.textWidth or nil
  local tw = measured or estimateSubWidth(active, SUBTITLE_FONT)
  local boxW, boxH = tw + 16, 24
  if s.recapSubBg and s.recapSubBg.alive then
    s.recapSubBg.x = STAGE_CENTER_X - boxW * 0.5
    s.recapSubBg.y = SUBTITLE_Y
    s.recapSubBg.scaleX = boxW / 100
    s.recapSubBg.scaleY = boxH / 100
    s.recapSubBg.visible = true
  end
  s.recapSubClip.x = STAGE_CENTER_X - tw * 0.5 - 2
  s.recapSubClip.y = SUBTITLE_Y + 1
  s.recapSubClip.visible = true
end

function mainmenu.stopRecap()
  if not s or not s.recapPlaying then
    return false
  end
  s.recapPlaying = false
  if s.recapWatcher then
    ui.cancel(s.recapWatcher)
    s.recapWatcher = nil
  end
  if game.stopMovie then
    game.stopMovie()
  end
  if s.recapClip and s.recapClip.alive then
    s.recapClip.surface = nil
    s.recapClip.visible = false
  end
  hideRecapSubtitle()
  if s.recapSavedVis and s.screen and s.screen.alive then
    for _, child in ipairs(s.screen:children()) do
      local was = s.recapSavedVis[child.id]
      if was ~= nil then
        child.visible = was
      end
    end
  end
  s.recapSavedVis = nil
  game.music((s and s.menuMusic) or "MenuTrack")
  return true
end

function mainmenu.playRecap()
  if not s or s.recapPlaying or not s.recapClip or not game.playMovie then
    return false
  end
  if not game.playMovie("recapfs") then
    return false
  end
  s.recapSavedVis = {}
  for _, child in ipairs(s.screen:children()) do
    if child.id ~= s.recapClip.id
       and (not s.recapSubBg or child.id ~= s.recapSubBg.id)
       and (not s.recapSubClip or child.id ~= s.recapSubClip.id) then
      s.recapSavedVis[child.id] = child.visible
      child.visible = false
    end
  end
  game.music("")
  s.recapClip.x, s.recapClip.y = 0, 0
  s.recapClip.scaleX, s.recapClip.scaleY = 13.65, 7.68
  s.recapClip.alpha = 1
  s.recapClip.color = 0xFFFFFF
  s.recapClip.imageFits = false
  s.recapClip.visible = true
  s.recapClip.surface = "movie"
  s.recapPlaying = true
  s.recapSubs = (game.movieSubtitles and game.movieSubtitles("RECAPFS")) or {}
  s.recapWatcher = ui.every(80, updateRecapSubtitle)
  return true
end

function mainmenu.recapPlaying()
  return s ~= nil and s.recapPlaying == true
end

function mainmenu.openCredits()
  if not s or s.creditsOpen or not s.creditMC then
    return false
  end
  s.creditsOpen = true
  local menuHolder = s.screen:child("mainMenuUI")
  if menuHolder then
    menuHolder.visible = false
  end
  s.creditMC.x, s.creditMC.y, s.creditMC.z = 350, 200, 0
  s.creditMC.xrotation, s.creditMC.yrotation = 0, 0
  s.creditMC.visible = true
  if game.startCredits then
    game.startCredits()
  end
  game.music("CreditsTrack")
  return true
end

function mainmenu.closeCredits()
  if not s or not s.creditsOpen then
    return false
  end
  s.creditsOpen = false
  if game.stopCredits then
    game.stopCredits()
  end
  if s.creditMC and s.creditMC.alive then
    s.creditMC.visible = false
  end
  local menuHolder = s.screen and s.screen.alive and s.screen:child("mainMenuUI")
  if menuHolder then
    menuHolder.visible = true
  end
  game.music((s and s.menuMusic) or "MenuTrack")
  return true
end

function mainmenu.onShow(screen)
  s = { screen = screen, creditsOpen = false }
  for _, name in ipairs(HIDDEN) do
    local o = screen:child(name)
    if o then
      o.visible = false
    end
  end
  local isPureRau = pureUprising()
  local room = isPureRau and ROOM_RAU or ROOM_RA3
  for _, r in ipairs(room) do
    local o = screen:child(r[1])
    if o then
      o.visible = true
      o.x, o.y, o.z = r[2], r[3], r[4]
      o.xrotation, o.yrotation = r[5], r[6]
    end
  end
  local menuMusic = "MenuTrack"
  local shell = require("shell.shell")
  if isPureRau then
    mainmenu.HEADINGS = HEADINGS_RAU
    local campState = (game.campaignState and game.campaignState()) or {}
    -- Pure RAU: Campaign (Recap Video + 4-faction New/Load/Continue/Chapters) and Commander's Challenge enabled;
    -- Tutorial remains disabled; Skirmish is top-level (no Versus / LAN / Online)
    HEADINGS_RAU[1].enabled = false
    HEADINGS_RAU[2].items[1].enabled = game.playMovie ~= nil
    HEADINGS_RAU[2].items[2].enabled = shell.has("factionmenu")
    HEADINGS_RAU[2].items[3].enabled = shell.has("saveload")
    HEADINGS_RAU[2].items[4].enabled = shell.has("objectivesbriefing") and campState.hasContinue == true
    HEADINGS_RAU[2].items[5].enabled = shell.has("chapterselect")
    HEADINGS_RAU[3].enabled = shell.has("scenariomap")
    HEADINGS_RAU[4].enabled = shell.has("skirmish")
    HEADINGS_RAU[5].items[1].enabled = shell.has("profiles")
    HEADINGS_RAU[5].items[2].enabled = false
    HEADINGS_RAU[5].items[3].enabled = shell.has("saveload")
    HEADINGS_RAU[6].items[1].enabled = shell.has("options")
    HEADINGS_RAU[6].items[2].enabled = game.startCredits ~= nil
    local pClip = screen:child("personalityImageMC")
    local pGroup = game.mainMenuPersonalities and game.mainMenuPersonalities()
    if pGroup then
      local items = pGroup.items or {}
      local chosenImg, chosenMus = pGroup.defaultImage, pGroup.defaultMusic
      if #items > 0 then
        rauPersonalityIdx = (rauPersonalityIdx % #items) + 1
        if rauPersonalityIdx > 1 or not chosenImg then
          chosenImg = items[rauPersonalityIdx].image or chosenImg
          chosenMus = items[rauPersonalityIdx].music or chosenMus
        end
      end
      if pClip and chosenImg and chosenImg ~= "" then
        pClip.imageFits = true
        pClip.image = chosenImg
      end
      if chosenMus and chosenMus ~= "" then
        menuMusic = chosenMus
      end
    end
  else
    mainmenu.HEADINGS = HEADINGS_RA3
    -- (what is not there yet: disabled)
    local campState = (game.campaignState and game.campaignState()) or {}
    mainmenu.HEADINGS[TUTORIAL].enabled = shell.has("tutorial")
    mainmenu.HEADINGS[CAMPAIGN_NEW[1]].items[CAMPAIGN_NEW[2]].enabled = shell.has("factionmenu")
    mainmenu.HEADINGS[CAMPAIGN_LOAD[1]].items[CAMPAIGN_LOAD[2]].enabled = shell.has("saveload")
    mainmenu.HEADINGS[CAMPAIGN_CONTINUE[1]].items[CAMPAIGN_CONTINUE[2]].enabled = shell.has("missionbriefing")
                                                                                   and campState.hasContinue == true
    mainmenu.HEADINGS[CAMPAIGN_CHAPTERS[1]].items[CAMPAIGN_CHAPTERS[2]].enabled = shell.has("chapterselect")
    mainmenu.HEADINGS[SKIRMISH[1]].items[SKIRMISH[2]].enabled = shell.has("skirmish")
    mainmenu.HEADINGS[NETWORK[1]].items[NETWORK[2]].enabled = shell.has("lanlobby")
    mainmenu.HEADINGS[PROFILES[1]].items[PROFILES[2]].enabled = shell.has("profiles")
    mainmenu.HEADINGS[STATS[1]].items[STATS[2]].enabled = shell.has("stats")
    mainmenu.HEADINGS[FILMARCHIVE[1]].items[FILMARCHIVE[2]].enabled = shell.has("filmarchive")
    mainmenu.HEADINGS[REPLAYS[1]].items[REPLAYS[2]].enabled = shell.has("saveload")
    mainmenu.HEADINGS[SETTINGS[1]].items[SETTINGS[2]].enabled = shell.has("options")
    mainmenu.HEADINGS[CREDITS[1]].items[CREDITS[2]].enabled = game.startCredits ~= nil
  end
  local holder = screen:child("mainMenuUI")
  if holder then
    s.menu = accordion.new(holder, mainmenu.HEADINGS, clicked)
  end
  s.creditMC = screen:child("creditMC")
  if s.creditMC then
    s.creditMC.x, s.creditMC.y, s.creditMC.z = 350, 200, 0
    s.creditMC.xrotation, s.creditMC.yrotation = 0, 0
    s.creditsSurface = s.creditMC:child("creditsMC")
    if s.creditsSurface then
      s.creditsSurface.surface = "credits"
    end
    s.creditMC:on("wheel", function(_, notches)
      if s and s.creditsOpen and game.scrollCredits then
        game.scrollCredits((notches > 0 and -1 or 1) * 36)
      end
    end)
    local backHolder = s.creditMC:child("backButton")
    s.creditsBack = backHolder and button.make(backHolder, "$Back", function()
      mainmenu.closeCredits()
    end)
  end
  if isPureRau then
    s.recapClip = screen:attach("fe_components:MovieComponentSymbol", "recapMovieClip", 20000)
                  or screen:attach("std_mousescrollinglistbox:ScrollingListboxSizer", "recapMovieClip", 20000)
    if s.recapClip then
      s.recapClip.visible = false
      s.recapClip:on("press", function()
        if s and s.recapPlaying then
          mainmenu.stopRecap()
        end
      end)
    end
    s.recapSubBg = screen:attach("std_mousescrollinglistbox:ScrollingListboxSizer", "recapSubtitleBg", 25000)
    if s.recapSubBg then
      s.recapSubBg.image = "color:000000"
      s.recapSubBg.imageFits = false
      s.recapSubBg.alpha = 0.55
      s.recapSubBg.visible = false
    end
    s.recapSubClip = screen:attach("std_mousescrollinglistbox:std_mouseListboxEntryTextElementSymbol", "recapSubtitleClip", 25001)
    if s.recapSubClip then
      local subHit = s.recapSubClip:child("hitRegion")
      if subHit then
        subHit.enabled = false
        subHit.visible = false
      end
      s.recapSubTF = s.recapSubClip:child("textClip")
      if s.recapSubTF and s.recapSubTF.kind == "text" then
        s.recapSubTF.font = "Lucida Sans"
        s.recapSubTF.fontHeight = SUBTITLE_FONT
        s.recapSubTF.textColor = 0xFFFFFF
        s.recapSubTF.text = ""
      end
      s.recapSubClip.visible = false
    end
  end
  -- the wall's bombs and airships; the music (_global.PlayShellMusic(SOUND.SHELL_MAIN))
  wall.start(screen)
  s.menuMusic = menuMusic
  game.music(menuMusic)
end

function mainmenu.onKey(screen, name, down)
  if down and s and s.recapPlaying and (name == "ESC" or name == "SPACE" or name == "ENTER" or name == "NUMPADENTER") then
    mainmenu.stopRecap()
    return true
  end
  if name == "ESC" and down and s and s.creditsOpen then
    ui.sound("Gui_GlobalShell_BackButton")
    mainmenu.closeCredits()
    return true
  end
end

function mainmenu.onHide(screen)
  if s and s.recapPlaying then
    if s.recapWatcher then
      ui.cancel(s.recapWatcher)
      s.recapWatcher = nil
    end
    if game.stopMovie then
      game.stopMovie()
    end
  end
  if s and s.creditsOpen and game.stopCredits then
    game.stopCredits()
  end
  wall.stop()
  s = nil
end

function mainmenu.menu()
  return s and s.menu
end

function mainmenu.creditsOpen()
  return s ~= nil and s.creditsOpen == true
end

function mainmenu.creditsUI()
  return s and { panel = s.creditMC, surface = s.creditsSurface, back = s.creditsBack }
end

return mainmenu
