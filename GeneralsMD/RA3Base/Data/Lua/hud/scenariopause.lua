-- hud/scenariopause.lua -- the pause menu of Uprising's Commander's Challenges (igm_scenarioPauseMenu; the game's side 0xAE3B10,
-- 0xAD7270): the challenge's name and description, the battlefield, the unit it unlocks, the time played, the par time, the best
-- time and the emergency fund; RESUME, SETTINGS, QUIT. Nothing is loaded or saved here (0xA90E60, 0xA90ED0).
--
-- hud/pausemenu.lua opens it. scenariopause.open(); scenariopause.close(); scenariopause.isOpen(); scenariopause.button(name);
-- scenariopause.texts() -> what it shows, by the movie's names ("PauseMenu_parTime") (tests).

local ui = require("ui")
local cafe = require("cafe.button")
local listbox = require("cafe.listbox")
local scrollbar = require("cafe.scrollbar")
local messagebox = require("shell.messagebox")
local options = require("shell.options")

local scenariopause = {}

local SCREEN = "igm_scenariopausemenu"
local MOST = 99 * 60 + 59
local MAP_SIZE = 384	-- the frame round missionMapMC: 425 x 306 at (232, 157)
local LINE_CHARS = 95

local s = nil

local function clock(seconds)
  local t = math.floor(math.max(0, math.min(MOST, seconds)))
  return string.format("%02d:%02d", t // 60, t % 60)
end

local function find(list, uiName)
  for _, e in ipairs(list or {}) do
    if e.uiName == uiName then
      return e
    end
  end
  return nil
end

local function shown(challenge)
  local sc = find((game.scenarioCatalog() or {}).scenarios, challenge.uiName) or {}
  local progress = game.scenarioState() or {}
  local record = find(progress.records, challenge.uiName) or {}
  return sc, {
    PauseMenu_scenarioName = sc.title or "",
    PauseMenu_unitUnlock = sc.unitUnlockTitle or "",
    PauseMenu_elapsedTime = clock(challenge.elapsed or 0),
    PauseMenu_parTime = sc.parTimeFormatted or "",
    PauseMenu_recordTime = record.completed and record.bestTimeFormatted or "--:--",
    PauseMenu_money = "$" .. tostring(progress.emergencyFund or 0),
  }
end

-- each "$<name>" of the movie's texts by its value
local function fill(clip, texts)
  for _, o in ipairs(clip:children()) do
    if o.kind == "text" then
      local name, rest = tostring(o.text or ""):match("^%$([%w_]+)(.*)")
      if name and texts[name] then
        o.text = texts[name] .. rest
      end
    elseif o.kind == "movieclip" then
      fill(o, texts)
    end
  end
end

-- the picture of the unit: the only 100 x 100 clip of the panel of numbers (the one that holds "statsPanelTitle"), at its depth 4
local function picture(screen, image)
  for _, panel in ipairs(screen:children()) do
    if panel.kind == "movieclip" and panel:child("statsPanelTitle") then
      for _, o in ipairs(panel:children()) do
        if o.depth == 4 and image and image ~= "" then
          o.imageFits = true
          o.image = image
        end
      end
    end
  end
end

local function lines(text)
  local out = {}
  for para in (tostring(text or ""):gsub("\r", "") .. "\n"):gmatch("([^\n]*)\n") do
    local line, width = "", 0
    for ch in para:gmatch("[%z\1-\127\194-\244][\128-\191]*") do
      local w = #ch > 1 and 1.65 or 1
      if width + w > LINE_CHARS and (#ch > 1 or ch == " ") then
        out[#out + 1] = line
        line, width = "", 0
      end
      if line ~= "" or ch ~= " " then
        line, width = line .. ch, width + w
      end
    end
    if line ~= "" or #out > 0 then
      out[#out + 1] = line ~= "" and line or " "
    end
  end
  return out
end

local function describe(screen, text)
  local clip = screen:child("descriptionTextListBox")
  if not clip then
    return
  end
  local p = clip:params() or {}
  local width, height = tonumber(p.m_renderWidth) or 936, tonumber(p.m_renderHeight) or 162
  local entries = tonumber(p.m_numEntries) or 8
  local bar = scrollbar.new(screen:child("scrollBar"))
  local list = listbox.new(clip, {
    columns = { { width = width - 78, left = 4, right = 60, fontSize = 16 } }, width = width, height = height,
    entryHeight = math.max(18, height // entries), entries = entries, padding = 0,
    margin = tonumber(p.m_backgroundMargin) or 2, background = p.m_BgVisible ~= "false",
    alwaysShowScrollbar = true, highlights = false, selectable = false, scrollbar = bar,
  })
  if not list then
    return
  end
  if bar then
    bar.clip.x, bar.clip.y = clip.x + list.width - bar:width(), clip.y
    bar:setSize(list.height)
  end
  list:setColumn(1, lines(text))
  list:refresh()
end

local function openOptions()
  local screen = s.screen
  s.inOptions = true
  screen.visible = false
  local function back()
    if s and s.screen.alive then
      s.inOptions = false
      s.screen.visible = true
    end
  end
  if not ui.show(options.SCREEN, { onBack = function() ui.hide(options.SCREEN) back() end }, options) then
    back()
  end
end

local function askToLeave()
  messagebox.show {
    title = "GUI:ExitMission",
    text = "GUI:AreYouSureYouWantToExitMessageScenario",
    buttons = {
      { "APT:Quit", function() scenariopause.close() game.exitGame() end },
      { "GUI:RestartMission", function() scenariopause.close() game.restartChallenge() end },
      { "GUI:Resume", function() end },
    },
  }
end

local controller = {}

function controller.onShow(screen)
  local sc, texts = shown(game.challenge())
  s = { screen = screen, buttons = {}, texts = texts }
  local back = screen:child("backgroundMC")
  if back and back.loadMovie then
    back:loadMovie("igm_pausemenushared")
  end
  fill(screen, texts)
  picture(screen, sc.unitUnlockImage)
  describe(screen, sc.description)
  local map = screen:child("missionMapMC")
  if map then
    map.scaleX, map.scaleY = MAP_SIZE / 100, 288 / 100
    map.surface = "radar"
  end
  for _, b in ipairs { { "resumeButton", "GUI:TacticalPauseDialogResumeButton", function() scenariopause.close() end },
                       { "settingsButton", "GUI:TacticalPauseDialogOptionsButton", openOptions },
                       { "exitButton", "GUI:TacticalPauseDialogExitMissionButton", askToLeave } } do
    s.buttons[b[1]] = cafe.make(screen:child(b[1]), b[2], b[3])
  end
  s.paused = game.pause(true) == true
end

function controller.onKey(screen, key, down, repeated)
  if key == "ESC" then
    if down and not repeated then
      scenariopause.close()
    end
    return true
  end
  return false
end

function controller.onHide(screen)
  if not s then
    return
  end
  if s.inOptions then
    ui.hide(options.SCREEN)
  end
  if messagebox.isOpen() then
    messagebox.close()
  end
  if s.paused then
    game.pause(false)
  end
  s = nil
end

function scenariopause.open()
  return s ~= nil or ui.show(SCREEN, nil, controller) ~= nil
end

function scenariopause.close()
  if s then
    ui.hide(SCREEN)
  end
end

function scenariopause.isOpen()
  return s ~= nil
end

function scenariopause.button(name)
  return s and s.buttons[name]
end

function scenariopause.texts()
  return s and s.texts
end

return scenariopause
