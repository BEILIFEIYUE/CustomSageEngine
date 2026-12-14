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
local SKIRMISH, NETWORK, SETTINGS, REPLAYS = { 3, 1 }, { 3, 3 }, { 5, 1 }, { 4, 4 }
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
      { label = "$Setting_MenuButton" }, { label = "$Credits_MenuButton", enabled = false } } },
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
  elseif heading == SKIRMISH[1] and item == SKIRMISH[2] then
    shell.go("skirmish")
  elseif heading == NETWORK[1] and item == NETWORK[2] then
    shell.go("lanlobby")
  elseif heading == SETTINGS[1] and item == SETTINGS[2] then
    shell.go("options")
  elseif heading == REPLAYS[1] and item == REPLAYS[2] then
    shell.go("saveload", { mode = "load" })
  end
end

function mainmenu.onShow(screen)
  s = { screen = screen }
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
  mainmenu.HEADINGS[TUTORIAL].enabled = shell.has("tutorial")
  mainmenu.HEADINGS[SKIRMISH[1]].items[SKIRMISH[2]].enabled = shell.has("skirmish")
  mainmenu.HEADINGS[NETWORK[1]].items[NETWORK[2]].enabled = shell.has("lanlobby")
  mainmenu.HEADINGS[SETTINGS[1]].items[SETTINGS[2]].enabled = shell.has("options")
  mainmenu.HEADINGS[REPLAYS[1]].items[REPLAYS[2]].enabled = shell.has("saveload")
  local holder = screen:child("mainMenuUI")
  if holder then
    s.menu = accordion.new(holder, mainmenu.HEADINGS, clicked)
  end
  -- the wall's bombs and airships; the music (_global.PlayShellMusic(SOUND.SHELL_MAIN))
  wall.start(screen)
  game.music("MenuTrack")
end

function mainmenu.onHide(screen)
  wall.stop()
  s = nil
end

function mainmenu.menu()
  return s and s.menu
end

return mainmenu
