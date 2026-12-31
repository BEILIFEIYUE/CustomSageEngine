-- shell/shell.lua -- CustomSageEngine (R7.7): the front end's screens, one shown at a time (feg_m_main's shell screen).
--
-- shell.go(name [, args]) goes to a screen of the front end: the one shown fades out (its alpha down 25 every 30 ms, as
-- feg_m_main's screen transition), the next one is shown and fades in. The screens, by name: "main" (the main menu,
-- shell/mainmenu.lua), "skirmish" (the skirmish's setup, shell/skirmish.lua), "options" (shell/options.lua),
-- "postgame" (after a game, shell/postgame.lua), "loading" (R7.7: a game being loaded, shell/loading.lua), "saveload"
-- (R7.8: the replays, shell/saveload.lua), "lanlobby" and "lansetup" (R9.2: the network games' lobby and a game's setup,
-- shell/lanlobby.lua, shell/lansetup.lua). A screen whose script is not there yet cannot be gone to.
-- shell.start() shows the main menu at once; shell.stop() hides what is shown (a game starts); shell.current() -> its
-- name; shell.has(name) -> whether it can be gone to; shell.busy() -> whether a transition is going on.
-- shell.title(screen): the screen's title bar (ScreenTitleBarSymbol) shows the title its construct event names (m_title,
-- a string key), outlined, and its shadow.
-- (R10.7) Over the screens shown (not the load screen) the ComLink's button, as Red Alert 3's (shell/comlink.lua).

local ui = require("ui")

local shell = {}

local SCREENS = {
  main = { screen = "feg_m_mainmenu3d", module = "shell.mainmenu" },
  tutorial = { screen = "feg_m_tutorialmenu", module = "shell.tutorial" },
  factionmenu = { screen = "fes_m_factionmenu", module = "shell.factionmenu" },
  chapterselect = { screen = "fes_m_chapterselect", module = "shell.chapterselect" },
  missionbriefing = { screen = "fes_m_missionbriefing", module = "shell.missionbriefing" },
  objectivesbriefing = { screen = "fes_m_objectivesbriefing", module = "shell.objectivesbriefing" },
  scenariomap = { screen = "fes_m_scenariomap", module = "shell.scenariomap" },
  scenariosetup = { screen = "fes_m_scenariogamesetup", module = "shell.scenariosetup" },
  scenariounlocks = { screen = "fes_m_scenariounlocks", module = "shell.scenariounlocks" },
  scenariopostgame = { screen = "fes_m_scenariopostgame", module = "shell.scenariopostgame" },
  scenariocomplete = { screen = "fes_m_scenariocomplete", module = "shell.scenariocomplete" },
  skirmish = { screen = "fes_m_skirmishgamesetup", module = "shell.skirmish" },
  options = { screen = "feg_m_optionssettings", module = "shell.options" },
  profiles = { screen = "feg_m_profilemanager", module = "shell.profiles" },
  stats = { screen = "feg_m_profilestats", module = "shell.profilestats" },
  filmarchive = { screen = "feg_m_filmarchivetheatre", module = "shell.filmarchive" },
  postgame = { screen = "fem_m_postgameroundup", module = "shell.postgame" },
  loading = { screen = "fem_m_load", module = "shell.loading" },
  engagingload = { screen = "feg_m_load", module = "shell.engagingload" },
  saveload = { screen = "feg_m_saveloadmenu", module = "shell.saveload" },
  lanlobby = { screen = "fem_m_lanlobby", module = "shell.lanlobby" },
  lansetup = { screen = "fem_m_langamesetup", module = "shell.lansetup" },
}
local FADE_STEP, FADE_EVERY = 0.25, 30
-- (R10.7) over the front end's screens (not the load screen): the ComLink's button (shell/comlink.lua)
local OVERLAY = { screen = "feg_m_comlink", module = "shell.comlink", hiddenOn = { loading = true, engagingload = true } }

local s = { current = nil, args = nil, transition = nil }

local function pureUprising()
  return game.uprisingMode and game.uprisingMode() == "pure"
end

function shell.has(name)
  if pureUprising() and (name == "lanlobby" or name == "lansetup") then
    return false
  end
  local def = SCREENS[name]
  return def ~= nil and apt.hasScript((def.module:gsub("%.", "/")))
end

local function overlay(on)
  if pureUprising() then
    on = false
  end
  if on and apt.hasScript((OVERLAY.module:gsub("%.", "/"))) then
    -- (shown again: above the screen just shown)
    ui.show(OVERLAY.screen, nil, require(OVERLAY.module))
  elseif ui.screen(OVERLAY.screen) then
    ui.hide(OVERLAY.screen)
  end
end

local function show(name, args)
  local def = SCREENS[name]
  local controller = require(def.module)
  local screen, why = ui.show(def.screen, args, controller)
  if not screen then
    print("shell: cannot show " .. def.screen .. ": " .. tostring(why))
    return nil
  end
  s.current, s.args = name, args
  overlay(not OVERLAY.hiddenOn[name])
  return screen
end

local function hideCurrent()
  if s.current then
    ui.hide(SCREENS[s.current].screen)
    s.current = nil
  end
end

function shell.title(screen)
  for _, o in ipairs(screen:children()) do
    local p = o.kind == "movieclip" and o:params()
    if p and p.m_title then
      local title = ui.string((p.m_title:gsub("^%$", ""))) or p.m_title
      for _, name in ipairs({ "titleTF", "shadowTF" }) do
        local field = o:child(name)
        if field and field.kind == "text" then
          field.text = name == "titleTF" and (title .. "&Outline") or title
        end
      end
    end
  end
end

function shell.current()
  return s.current
end

function shell.busy()
  return s.transition ~= nil
end

function shell.start(name, args)
  shell.stop()
  return show(name or "main", args) ~= nil
end

function shell.stop()
  if s.transition then
    ui.cancel(s.transition)
    s.transition = nil
  end
  hideCurrent()
  overlay(false)
end

function shell.go(name, args)
  if not shell.has(name) or s.transition then
    return false
  end
  local from = s.current and ui.screen(SCREENS[s.current].screen)
  local alpha = 1
  local stage = from and "out" or "change"
  s.transition = ui.every(FADE_EVERY, function()
    if stage == "out" then
      alpha = alpha - FADE_STEP
      if from and from.alive then
        from.alpha = math.max(alpha, 0)
      end
      if alpha <= 0 then
        stage = "change"
      end
    elseif stage == "change" then
      hideCurrent()
      local to = show(name, args)
      if not to then
        ui.cancel(s.transition)
        s.transition = nil
        return
      end
      from, alpha, stage = to, 0, "in"
      to.alpha = 0
    else
      alpha = alpha + FADE_STEP
      if from and from.alive then
        from.alpha = math.min(alpha, 1)
      end
      if alpha >= 1 then
        ui.cancel(s.transition)
        s.transition = nil
      end
    end
  end)
  return true
end

return shell
