-- hud/pausemenu.lua -- CustomSageEngine (R7.6): the pause menu (igm_pauseMenu), over the in-game interface; Esc opens it
-- (hud/tactical.lua: when nothing else takes the key) and closes it again.
--
-- The screen, and what its class did (done here): its mode "Skirmish" (skirmishMC shown; campaignMC, the campaign's
-- objectives, hidden); the buttons (std_MouseButton, cafe/button.lua) RESUME, SETTINGS, LOAD, SAVE, QUIT; "missionMap"
-- the battlefield overview; skirmishMC.playerListMC's lines "0" .. "5", one for each player (not the observers): name
-- (nameMC.nameTF),
-- colour (colorMC.colorMC), faction (factionMC at "Allies", "Soviet", "Japan" or "Random"), status (statusMC.statusTF:
-- GUI:PlayerDead once defeated), mute button (muteButtonMC: "_disabled" for the computer's players); lines with no
-- player hidden.
-- Here: RESUME and Esc close it; QUIT leaves the game for the front end (game.exitGame, R7.7); SETTINGS, LOAD and SAVE
-- are disabled (the settings come with the front end; Red Alert 3's saved games are not supported). The battlefield
-- overview is the radar (obj.surface = "radar" on missionMap, sized to its frame). Against the computer the game
-- stops while the menu is open (game.pause).
--
-- pausemenu.open(); pausemenu.close(); pausemenu.isOpen(); pausemenu.button(name) -> the button (cafe/button.lua);
-- pausemenu.players() -> the players it lists (game.players() but the observers).

local ui = require("ui")
local cafe = require("cafe.button")
local messagebox = require("shell.messagebox")
local options = require("shell.options")
local scenariopause = require("hud.scenariopause")

local pausemenu = {}

local SCREEN = "igm_pausemenu"
local LINES = 6
local MAP = { x = 224, y = 154, width = 440, height = 456 }	-- (the overview's frame: 222 .. 666, 150 .. 614)
local FACTIONS = { Allies = "Allies", Soviet = "Soviet", Japan = "Japan", FactionAllies = "Allies",
                   FactionSoviet = "Soviet", FactionJapan = "Japan",
                   RAUAllies = "Allies", RAUSoviet = "Soviet", RAUJapan = "Japan",
                   FactionRAUAllies = "Allies", FactionRAUSoviet = "Soviet", FactionRAUJapan = "Japan" }

local s = nil	-- while it is open
-- (E263 12-14, the tester's report 9) Esc held: the key's auto-repeat does not shut the menu it opened
-- (CSE_RA3_ESC_PAUSE_OLD=1: any Esc down shuts it, as before)
local ESC_OLD = game.launch().escPauseOld == true
local PAUSE_PERSONALITY_OLD = game.launch().pausePersonalityOld == true

local function setText(field, text)
  if field and field.kind == "text" then
    field.text = text
  end
end

-- the players in the game (not its observers)
function pausemenu.players()
  local out = {}
  for _, p in ipairs(game.players()) do
    if not p.observer then
      out[#out + 1] = p
    end
  end
  return out
end

local function players(screen)
  local list = screen:find("skirmishMC.playerListMC")
  local ps = pausemenu.players()
  for i = 0, LINES - 1 do
    local line = list and list:child(tostring(i))
    local p = ps[i + 1]
    if line then
      line.visible = p ~= nil
      if p then
        local usePauseFields = not PAUSE_PERSONALITY_OLD and p.pauseName ~= nil
        setText(line:find("nameMC.nameTF"), usePauseFields and p.pauseName or p.name)
        local defeatedLabel = usePauseFields
          and (ui.string("APT:DEFEATED") or ui.string("GUI:PlayerDead") or "Defeated")
          or (ui.string("GUI:PlayerDead") or "Defeated")
        setText(line:find("statusMC.statusTF"), p.defeated and defeatedLabel or "")
        local color = line:find("colorMC.colorMC")
        if color then
          color.color = (p.color or 0xffffff) % 0x1000000
        end
        local faction = line:child("factionMC")
        if faction then
          local side = usePauseFields and p.pauseSide or p.side
          faction:gotoAndStop(FACTIONS[side] or (usePauseFields and side) or "Random")
        end
        local mute = line:child("muteButtonMC")
        if mute then
          mute:gotoAndStop(p.human and p.index ~= game.localPlayer() and "_up" or "_disabled")
          local muteCross = mute:child("muteMC")
          if muteCross then
            muteCross.visible = p.muted == true
          end
        end
      end
    end
  end
end

local LINE_HEIGHT = 28
local ORIG_TEXT_HEIGHT = 22.25
local COLOR_PRIMARY = 0x00FF00
local COLOR_BONUS = 0xFFCC00

local function atDepth(obj, depth)
  if not obj or not obj.alive then
    return nil
  end
  for _, c in ipairs(obj:children()) do
    if c.depth == depth then
      return c
    end
  end
  return nil
end

local function stretchDimBackdrop(screen)
  local dim = atDepth(screen, 1)
  if not dim or not dim.alive then
    return
  end
  local vw, vh = ui.viewport()
  if not vw or not vh or vw <= 0 or vh <= 0 then
    return
  end
  local stageW, stageH = 1365, 768
  local sc = math.min(vw / stageW, vh / stageH)
  if sc <= 0 then
    return
  end
  local ox = (vw - stageW * sc) * 0.5
  local oy = (vh - stageH * sc) * 0.5
  dim.x = -ox / sc
  dim.y = -oy / sc
  dim.scaleX = (vw / sc) / stageW
  dim.scaleY = (vh / sc) / stageH
end

local function colorizeCheckbox(cb, col)
  if not cb or not cb.alive then
    return
  end
  local frameMC = cb:child("frameMC")
  if frameMC then
    frameMC.rgbColor = col
  end
  local checkMC = cb:child("checkMC")
  if checkMC then
    checkMC.rgbColor = col
  end
end

local function resolveString(keyOrText)
  if not keyOrText or keyOrText == "" then
    return ""
  end
  local clean = keyOrText:gsub("^%$", "")
  local found = ui.string(clean)
  if found then
    return found
  end
  if clean:match("^[%w_]+:[%S]+$") then
    return ""
  end
  return keyOrText
end

local function objectiveLineColor(o)
  if o and o.bonus then
    return COLOR_BONUS
  end
  return COLOR_PRIMARY
end

local function selectObjective(index)
  if not s or not s.objectives then
    return
  end
  local obj = s.objectives[index]
  s.selectedObjective = index
  local descTF = s.screen and s.screen:find("campaignMC.objectiveDescTF")
  if descTF and descTF.kind == "text" then
    if obj then
      local body = obj.description ~= "" and obj.description or obj.title
      descTF.text = resolveString(body) .. "&Outline"
    else
      descTF.text = (ui.string("APT:OBJECTIVESNONE") or "") .. "&Outline"
    end
  end
  for i, line in ipairs(s.objectiveLines or {}) do
    local o = s.objectives[i]
    local col = objectiveLineColor(o)
    local tf = line:child("textTF")
    if tf and tf.kind == "text" then
      tf.textColor = col
    end
    local cb = line:child("checkboxMC")
    if cb then
      colorizeCheckbox(cb, col)
    end
  end
end

local function clearMapMarkers()
  if not s then
    return
  end
  for _, m in ipairs(s.mapMarkers or {}) do
    if m.alive then
      m:remove()
    end
  end
  s.mapMarkers = {}
end

local function populateMapMarkers(screen, tut)
  clearMapMarkers()
  local mapW = tut and tut.mapWidth
  local mapH = tut and tut.mapHeight
  if not mapW or not mapH or mapW <= 0 or mapH <= 0 then
    return
  end
  local minX = tut.mapMinX or 0
  local minY = tut.mapMinY or 0
  for i, obj in ipairs(require("hud.objectives").perPlace(s.objectives)) do
    if obj.status == "active" and obj.hasPos and obj.x and obj.y then
      local rx = math.max(0, math.min(1, (obj.x - minX) / mapW))
      local ry = math.max(0, math.min(1, 1 - (obj.y - minY) / mapH))
      local ind = screen:attach("tacticalhudobjectiveindicatorstage:OnScreenIndicator", "pmap_" .. tostring(i), 500 + i)
      if ind then
        ind.x = MAP.x + rx * MAP.width
        ind.y = MAP.y + ry * MAP.height
        ind.scaleX, ind.scaleY = 0.85, 0.85
        local cat = obj.category or "Attack"
        local prim = ind:child("primary")
        local bon = ind:child("bonus")
        if prim then
          prim.visible = not obj.bonus
          prim:gotoAndPlay(cat)
        end
        if bon then
          bon.visible = obj.bonus == true
          bon:gotoAndPlay(cat)
        end
        local ordHolder = atDepth(ind, 7)
        local ordTF = ordHolder and ordHolder:child("tf")
        if ordTF and ordTF.kind == "text" then
          ordTF.text = tostring(obj.ordinal or i) .. "&outline"
        end
        s.mapMarkers[#s.mapMarkers + 1] = ind
      end
    end
  end
end

local function populateObjectives(screen, tut)
  local linesHolder = screen:find("campaignMC.objectiveListMC.linesMC") or screen:find("campaignMC.objectiveListMC")
  if not linesHolder then
    return
  end
  for _, old in ipairs(s.objectiveLines or {}) do
    if old.alive then
      old:remove()
    end
  end
  s.objectiveLines = {}
  s.objectives = {}
  for _, obj in ipairs(tut and tut.objectives or {}) do
    if obj.status ~= "hidden" then
      s.objectives[#s.objectives + 1] = obj
    end
  end
  table.sort(s.objectives, function(a, b)
    return (a.ordinal or 999) < (b.ordinal or 999)
  end)

  local scrollBar = screen:find("campaignMC.objectiveListScrollBarMC")
  if scrollBar then
    scrollBar.visible = false
  end

  for i, obj in ipairs(s.objectives) do
    local line = linesHolder:attach("igm_pausemenu:ObjectiveLine", "objLine" .. i, 10 + i)
    if line then
      line.x = 0
      line.y = (i - 1) * LINE_HEIGHT
      local col = objectiveLineColor(obj)
      local tf = line:child("textTF")
      if tf and tf.kind == "text" then
        local num = obj.ordinal or i
        tf.textColor = col
        tf.text = string.format("%d. %s&Outline", num, resolveString(obj.title))
      end
      local cb = line:child("checkboxMC")
      if cb then
        local st = obj.status == "completed" and "Completed" or (obj.status == "failed" and "Failed" or "Active")
        cb:gotoAndStop(st)
        colorizeCheckbox(cb, col)
      end
      local hit = line:find("hitRegionMC.bttn") or line:child("hitRegionMC") or line
      hit:on("click", function()
        ui.sound("GuiShellMinorSelection")
        selectObjective(i)
      end)
      s.objectiveLines[#s.objectiveLines + 1] = line
    end
  end
  s.objectiveLayoutDone = false
  selectObjective(#s.objectives > 0 and 1 or 0)
  populateMapMarkers(screen, tut)
end

local function layoutObjectiveLines()
  if not s or s.objectiveLayoutDone or not s.objectiveLines or #s.objectiveLines == 0 then
    return
  end
  for _, line in ipairs(s.objectiveLines) do
    local tf = line.alive and line:child("textTF")
    if not tf or not tf.textHeight then
      return
    end
  end
  local curY = 0
  for _, line in ipairs(s.objectiveLines) do
    line.y = curY
    local tf = line:child("textTF")
    local th = (tf and tf.textHeight) or ORIG_TEXT_HEIGHT
    local rowH = LINE_HEIGHT
    if th <= LINE_HEIGHT then
      local glyphH = math.max(12, th - 4)
      tf.y = 14.5 - glyphH * 0.5
    else
      tf.y = 5
      rowH = LINE_HEIGHT + (th - ORIG_TEXT_HEIGHT)
    end
    curY = curY + rowH
  end
  s.objectiveLayoutDone = true
end

local controller = {}

function controller.onShow(screen)
  local tut = game.tutorial and game.tutorial() or nil
  local cm = game.campaignMission and game.campaignMission() or nil
  local inCampaign = cm ~= nil and cm.active == true
  local inTutorial = (tut ~= nil and tut.active == true) or inCampaign
  s = { screen = screen, buttons = {}, inTutorial = inTutorial, inCampaign = inCampaign, objectives = {}, objectiveLines = {}, selectedObjective = 0 }
  stretchDimBackdrop(screen)
  -- Uprising splits the top/bottom red bars and $APT:InGamePause title into igm_pausemenushared
  local bg = screen:child("backgroundMC")
  if bg and bg.loadMovie then
    bg:loadMovie("igm_pausemenushared")
  end
  -- Populate the map title text field ($MAP_NAME in RA3, $PauseMenu_mapName in Uprising, at y ~ 112.5)
  local info = game.loadInfo and game.loadInfo() or nil
  local mapName = (info and info.map and info.map ~= "" and info.map) or ""
  for _, o in ipairs(screen:children()) do
    if o.kind == "text" and ((o.y and o.y > 80) or o.text == "$PauseMenu_mapName" or o.text == "$MAP_NAME") then
      o.text = mapName
      break
    end
  end
  local campaign = screen:child("campaignMC")
  if campaign then
    campaign.visible = inTutorial
  end
  local skirmish = screen:child("skirmishMC")
  if skirmish then
    skirmish.visible = not inTutorial
  end
  local isNetwork = game.network and game.network() ~= nil
  local isReplay = game.replay and game.replay() ~= nil
  -- Retail 0x00AB5FE0 & 0x00AC0A40: RestartMission is offered in the Quit confirmation dialog for single-player
  -- Campaign & Tutorial missions (not on the Pause Menu's Load button, which stays GUI:TacticalPauseDialogLoadButton).
  local canRestart = inTutorial and not isNetwork and not isReplay

  local function openInGameOptions()
    if not s or not s.screen or not s.screen.alive then
      return
    end
    s.inOptions = true
    s.screen.visible = false
    local shown = ui.show(options.SCREEN, {
      onBack = function()
        ui.hide(options.SCREEN)
        if s and s.screen and s.screen.alive then
          s.inOptions = false
          s.screen.visible = true
        end
      end,
    }, options)
    if not shown and s and s.screen and s.screen.alive then
      s.inOptions = false
      s.screen.visible = true
    end
  end

  local function openExitConfirmation()
    local bodyKey = isNetwork and "GUI:AreYouSureYouWantToExitMessageMP" or "GUI:AreYouSureYouWantToExitMessage"
    local choices = {
      { "APT:Quit", function()
        pausemenu.close()
        game.exitGame()
      end },
    }
    if canRestart then
      choices[#choices + 1] = { "GUI:RestartMission", function()
        pausemenu.close()
        if inCampaign and game.restartCampaignMission then
          game.restartCampaignMission()
        elseif game.restartTutorial then
          game.restartTutorial()
        end
      end }
    end
    choices[#choices + 1] = { "GUI:Resume", function() end }
    messagebox.show {
      title = "GUI:ExitMission",
      text = bodyKey,
      buttons = choices,
    }
  end

  local buttons = {
    { "resumeButton", "GUI:TacticalPauseDialogResumeButton", function() pausemenu.close() end },
    { "settingsButton", "GUI:TacticalPauseDialogOptionsButton", openInGameOptions },
    { "loadButton", "GUI:TacticalPauseDialogLoadButton" },
    { "saveButton", "GUI:TacticalPauseDialogSaveButton" },
    { "exitButton", "GUI:TacticalPauseDialogExitMissionButton", openExitConfirmation },
  }
  for _, b in ipairs(buttons) do
    local made = cafe.make(screen:child(b[1]), b[2], b[3])
    if made then
      made:enable(b[3] ~= nil)
      s.buttons[b[1]] = made
    end
  end
  local map = screen:child("missionMap")
  if map then
    map.x, map.y = MAP.x, MAP.y
    map.scaleX, map.scaleY = MAP.width / 100, MAP.height / 100
    map.surface = "radar"
  end
  if inTutorial then
    populateObjectives(screen, tut)
  else
    players(screen)
  end
  s.paused = game.pause(true) == true
end

function controller.onUpdate(screen, ms)
  if s then
    stretchDimBackdrop(screen)
    if s.inTutorial then
      layoutObjectiveLines()
    else
      players(screen)
    end
  end
end

function controller.onKey(screen, key, down, repeated)
  if key == "ESC" then
    if down and (ESC_OLD or not repeated) then	-- (E263 12-14)
      pausemenu.close()
    end
    return true
  end
  return false
end

function controller.onHide(screen)
  if s then
    if s.inOptions then
      ui.hide(options.SCREEN)
    end
    if messagebox.isOpen() then
      messagebox.close()
    end
    clearMapMarkers()
    if s.paused then
      game.pause(false)
    end
  end
  s = nil
end

function pausemenu.open()
  if s then
    return true
  end
  if game.challenge().active then
    return scenariopause.open()
  end
  return ui.show(SCREEN, nil, controller) ~= nil
end

function pausemenu.close()
  scenariopause.close()
  if s then
    ui.hide(SCREEN)
  end
end

function pausemenu.isOpen()
  return s ~= nil or scenariopause.isOpen()
end

function pausemenu.button(name)
  return s and s.buttons[name] or scenariopause.button(name)
end

function pausemenu.objectiveLines()
  return s and s.objectiveLines or {}
end

function pausemenu.mapMarkers()
  return s and s.mapMarkers or {}
end

function pausemenu.objectiveDescription()
  local tf = s and s.screen and s.screen:find("campaignMC.objectiveDescTF")
  return tf and tf.kind == "text" and tf.text or nil
end

return pausemenu
