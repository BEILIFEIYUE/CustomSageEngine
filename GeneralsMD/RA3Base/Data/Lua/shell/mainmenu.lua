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

local ROOM = {
  -- name, x, y, z, xrotation, yrotation
  { "wallMC", 1450, 1040, 60, 0, 328 },
  { "floorMC", 900, 610, 0, 90, 358 },
  { "libertyMC", 738, 90, -230, 0, 23 },
  { "hammerMC", 1050, 570, 420, 352, 37 },
  { "mainMenuUI", 280, 160, 0, 0, 328 },
}
local HIDDEN = { "newLoadContinueMenuUI", "creditMC", "comLinkPrompt", "newProfileMC", "buttonGuard" }

local TUTORIAL = 1
local CAMPAIGN_NEW, CAMPAIGN_LOAD, CAMPAIGN_CONTINUE, CAMPAIGN_CHAPTERS = { 2, 1 }, { 2, 2 }, { 2, 3 }, { 2, 4 }
local SKIRMISH, NETWORK = { 3, 1 }, { 3, 3 }
local PROFILES, STATS, FILMARCHIVE, REPLAYS = { 4, 1 }, { 4, 2 }, { 4, 3 }, { 4, 4 }
local SETTINGS, CREDITS = { 5, 1 }, { 5, 2 }
mainmenu.HEADINGS = {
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
local EXIT = 6

local s = nil

local function clicked(heading, item)
  local shell = require("shell.shell")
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
  game.music("MenuTrack")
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
  for _, r in ipairs(ROOM) do
    local o = screen:child(r[1])
    if o then
      o.visible = true
      o.x, o.y, o.z = r[2], r[3], r[4]
      o.xrotation, o.yrotation = r[5], r[6]
    end
  end
  -- (what is not there yet: disabled)
  local shell = require("shell.shell")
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
  -- the wall's bombs and airships; the music (_global.PlayShellMusic(SOUND.SHELL_MAIN))
  wall.start(screen)
  game.music("MenuTrack")
end

function mainmenu.onKey(screen, name, down)
  if name == "ESC" and down and s and s.creditsOpen then
    ui.sound("Gui_GlobalShell_BackButton")
    mainmenu.closeCredits()
    return true
  end
end

function mainmenu.onHide(screen)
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
