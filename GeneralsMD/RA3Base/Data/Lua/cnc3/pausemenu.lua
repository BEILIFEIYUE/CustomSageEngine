-- cnc3/pausemenu.lua -- C&C3: Tiberium Wars & Kane's Wrath in-game Pause Menu (tacticalpausedialog)
-- and Player Status Dialog (tacticalplayerstatusdialog).

local ui = require("ui")
local widgets = require("cnc3.widgets")
local dialogs = require("cnc3.dialogs")
local helpbox = require("cnc3.helpbox")

local pausemenu = {}

local PAUSE_SCREEN = "tacticalpausedialog"
local STATUS_SCREEN = "tacticalplayerstatusdialog"

-- Settled frame indices (1-indexed in RA3Apt) verified from TacticalPauseDialog.apt:
local ROOT_SETTLED_FRAME = 46
local FRAME_IN_SETTLED = 27
local BTN_UP_FRAME = 25
local BTN_OVER_FRAME = 49
local BTN_DOWN_FRAME = 50
local BTN_DISABLED_FRAME = 100

local s = nil
local statusState = nil

local function setAllDescendantText(clip, text)
  if not clip or not clip.alive then
    return
  end
  if clip.kind == "text" then
    clip.text = text
    return
  end
  if clip.kind == "movieclip" then
    for _, ch in ipairs(clip:children()) do
      setAllDescendantText(ch, text)
    end
  end
end

local function tr(candidates, fallback)
  for _, k in ipairs(candidates) do
    local clean = k:gsub("^%$", "")
    local got = ui.string(clean)
    if got and got ~= "" then
      return (got:gsub("[\r\n]+$", ""))
    end
  end
  return widgets.str(candidates[1], fallback)
end

local function subModalOpen()
  return ui.screen("options") ~= nil or ui.screen("saveload") ~= nil or dialogs.isOpen()
end

local function wirePauseButton(screen, name, labelText, enabled, onClick)
  local btn = screen:child(name)
  if not btn or not btn.alive then
    return nil
  end
  local entry = {
    name = name,
    clip = btn,
    label = labelText,
    enabled = enabled == true,
    over = false,
    down = false,
  }

  local function sync()
    if not btn.alive then
      return
    end
    if not entry.enabled then
      btn:gotoAndStop(BTN_DISABLED_FRAME)
      btn.enabled = false
      setAllDescendantText(btn, entry.label)
      return
    end
    btn.enabled = true
    if entry.down and entry.over then
      btn:gotoAndStop(BTN_DOWN_FRAME)
    elseif entry.over then
      btn:gotoAndStop(BTN_OVER_FRAME)
    else
      btn:gotoAndStop(BTN_UP_FRAME)
    end
    setAllDescendantText(btn, entry.label)
  end

  local hit = btn
  btn:on("enter", function()
    if not entry.enabled or subModalOpen() then
      return
    end
    entry.over = true
    widgets.playSound("Gui_ShellButtonHover", "GuiShellButtonHover")
    sync()
  end)
  btn:on("leave", function()
    if not entry.enabled then
      return
    end
    entry.over = false
    entry.down = false
    sync()
  end)
  btn:on("press", function()
    if not entry.enabled or subModalOpen() then
      return
    end
    entry.down = true
    sync()
  end)
  btn:on("releaseOutside", function()
    if not entry.enabled then
      return
    end
    entry.down = false
    entry.over = false
    sync()
  end)
  btn:on("click", function()
    if not entry.enabled or subModalOpen() then
      return
    end
    entry.down = false
    widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
    sync()
    if onClick then
      onClick()
    end
  end)

  entry.sync = sync
  sync()
  return entry
end

local function closeSubModals()
  if dialogs.isOpen() then
    dialogs.closeConfirm()
  end
  if ui.screen("options") then
    ui.hide("options")
  end
  if ui.screen("saveload") then
    ui.hide("saveload")
  end
end

local function openOptionsOverlay()
  if ui.screen("options") then
    return
  end
  local ok, optionsCtrl = pcall(require, "cnc3.options")
  if not ok or not optionsCtrl then
    return
  end
  ui.show("options", {
    inGame = true,
    onBack = function()
      if ui.screen("options") then
        ui.hide("options")
      end
      if s and s.buttons then
        for _, b in pairs(s.buttons) do
          b.over, b.down = false, false
          b.sync()
        end
      end
    end,
  }, optionsCtrl)
end

local function confirmExitMission()
  dialogs.confirm({
    title = tr({ "GUI:TacticalPauseDialogExitMissionButton", "TacticalPauseDialog:ExitMission", "GUI:ExitMission", "APT:Warning" }, "Exit Mission"),
    message = tr({ "GUI:QuitConfirmation", "APT:ExitMissionPrompt", "GUI:ConfirmQuit" },
      "Are you sure you want to exit the current mission?"),
    onYes = function()
      pausemenu.quitNow()
    end,
  })
end

local function confirmRestartMission()
  dialogs.confirm({
    title = tr({ "GUI:TacticalPauseDialogRestartButton", "TacticalPauseDialog:Restart", "GUI:RestartMission", "APT:Restart" }, "Restart"),
    message = tr({ "GUI:RestartConfirmation", "APT:RestartMissionPrompt", "GUI:ConfirmRestart" },
      "Are you sure you want to restart the current mission?"),
    onYes = function()
      closeSubModals()
      pausemenu.close()
      local cm = game.campaignMission and game.campaignMission() or nil
      if cm and cm.active and game.restartCampaignMission then
        game.restartCampaignMission()
      elseif game.restartTutorial then
        game.restartTutorial()
      end
    end,
  })
end

function pausemenu.quitNow()
  closeSubModals()
  pausemenu.close()
  if game.network and game.network() and game.networkQuit then
    game.networkQuit()
  else
    game.exitGame()
  end
end

local pauseController = {
  onShow = function(screen)
    helpbox.hide()
    screen:gotoAndStop(ROOT_SETTLED_FRAME)

    -- Hide dialogStage & its dim overlay backdrop (depth 83/86 sits above buttons depths 5..73)
    local dStage = screen:child("dialogStage")
    if dStage then
      dStage.visible = false
    end
    local backdrop = screen:child("backdrop")
    if backdrop then
      backdrop:gotoAndStop(1)
      backdrop.visible = false
    end

    local frame = screen:child("Frame")
    if frame then
      frame:gotoAndStop(FRAME_IN_SETTLED)
      setAllDescendantText(frame, tr({ "GUI:TacticalPauseDialogTitle", "TacticalPauseDialog:Title", "APT:Pause", "GUI:Paused" }, "PAUSED"))
    end

    local pausedGame = false
    if not (game.network and game.network()) then
      game.pause(true)
      pausedGame = true
    end

    s = {
      screen = screen,
      paused = pausedGame,
      buttons = {},
    }

    s.buttons.Options = wirePauseButton(
      screen,
      "Options",
      tr({ "GUI:TacticalPauseDialogOptionsButton", "TacticalPauseDialog:Settings", "APT:Settings", "APT:Options" }, "Settings"),
      true,
      openOptionsOverlay
    )
    s.buttons.Save = wirePauseButton(
      screen,
      "Save",
      tr({ "GUI:TacticalPauseDialogSaveButton", "TacticalPauseDialog:SaveGame", "GUI:SaveGame", "APT:Save" }, "Save Game"),
      false,
      nil
    )
    s.buttons.Load = wirePauseButton(
      screen,
      "Load",
      tr({ "GUI:TacticalPauseDialogLoadButton", "TacticalPauseDialog:LoadGame", "GUI:LoadGame", "APT:Load" }, "Load Game"),
      false,
      nil
    )
    local cm = game.campaignMission and game.campaignMission() or nil
    local tut = game.tutorial and game.tutorial() or nil
    local canRestart = (cm ~= nil and cm.active == true)
      or (tut ~= nil and tut.active == true and (tonumber(tut.lesson) or 0) >= 1)

    s.buttons.Restart = wirePauseButton(
      screen,
      "Restart",
      tr({ "GUI:TacticalPauseDialogRestartButton", "TacticalPauseDialog:Restart", "GUI:RestartMission", "APT:Restart" }, "Restart"),
      canRestart,
      canRestart and confirmRestartMission or nil
    )
    s.buttons.ExitMission = wirePauseButton(
      screen,
      "ExitMission",
      tr({ "GUI:TacticalPauseDialogExitMissionButton", "TacticalPauseDialog:ExitMission", "GUI:ExitMission", "GUI:QuitMission" }, "Exit Mission"),
      true,
      confirmExitMission
    )
    s.buttons.Resume = wirePauseButton(
      screen,
      "Resume",
      tr({ "GUI:TacticalPauseDialogResumeButton", "TacticalPauseDialog:ResumeGame", "GUI:ResumeGame", "APT:Resume" }, "Resume Game"),
      true,
      function()
        pausemenu.close()
      end
    )
  end,

  onHide = function()
    local wasPaused = s and s.paused
    s = nil
    if wasPaused and game.inGame and game.inGame() then
      game.pause(false)
    end
  end,

  onKey = function(_, key, down, repeated)
    if subModalOpen() then
      return false
    end
    if key == "ESC" or key == "ESCAPE" then
      if down and not repeated then
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        pausemenu.close()
      end
      return true
    end
    return true
  end,
}

function pausemenu.isOpen()
  return s ~= nil and ui.screen(PAUSE_SCREEN) ~= nil
end

function pausemenu.open()
  if pausemenu.isOpen() then
    return true
  end
  if pausemenu.isStatusOpen() then
    pausemenu.closeStatus()
  end
  local okObj, objCtrl = pcall(require, "cnc3.objectives")
  if okObj and objCtrl and objCtrl.isModalOpen and objCtrl.isModalOpen() then
    objCtrl.closeModals()
  end
  return ui.show(PAUSE_SCREEN, nil, pauseController) ~= nil
end

function pausemenu.close()
  closeSubModals()
  if ui.screen(PAUSE_SCREEN) then
    ui.hide(PAUSE_SCREEN)
  end
end

function pausemenu.button(name)
  local b = s and s.buttons and s.buttons[name]
  return b and b.clip or nil
end

-- --- Player Status Dialog (TacticalPlayerStatusDialog, opened by playerStatusButton in Skirmish/MP) ---

local FACTION_DISPLAY = {
  GDI          = "INI:FactionGDI",
  SteelTalons  = "INI:FactionSteelTalons",
  ZOCOM        = "INI:FactionZOCOM",
  NOD          = "INI:FactionNOD",
  Nod          = "INI:FactionNOD",
  BlackHand    = "INI:FactionBlackHand",
  MarkedOfKane = "INI:FactionMarkedOfKane",
  Alien        = "INI:FactionAlien",
  Reaper17     = "INI:FactionReaper17",
  Traveler59   = "INI:FactionTraveler59",
}

local function stretchStatusDim(dialog)
  if not dialog or not dialog.alive then
    return
  end
  local vw, vh = ui.viewport()
  if not vw or not vh or vw <= 0 or vh <= 0 then
    return
  end
  local sc = math.min(vw / 1024, vh / 768)
  if sc <= 0 then
    return
  end
  local displayW = vw / sc
  local displayH = vh / sc
  local displayL = (1024 - displayW) * 0.5
  local displayT = (768 - displayH) * 0.5
  for _, ch in ipairs(dialog:children()) do
    if ch.depth == 1 and ch.kind == "movieclip" then
      ch.x = displayL - dialog.x
      ch.y = displayT - dialog.y
      ch.scaleX = displayW / 100
      ch.scaleY = displayH / 100
      break
    end
  end
end

local function localizeStatusHeaders(dialog)
  if not dialog or not dialog.alive then
    return
  end
  local titleText  = tr({ "GUI:TacticalPlayerStatusDialogTitle", "TacticalPlayerStatusDialog:Title", "APT:PlayerStatus" }, "Player Status")
  local playerText = tr({ "GUI:TacticalPlayerStatusDialogPlayerName", "TacticalPlayerStatusDialog:PlayerName", "GUI:PlayerName" }, "Player Name")
  local facText    = tr({ "GUI:TacticalPlayerStatusDialogFaction", "TacticalPlayerStatusDialog:Faction", "GUI:Faction" }, "Faction")
  local teamText   = tr({ "GUI:TacticalPlayerStatusDialogTeam", "TacticalPlayerStatusDialog:Team", "GUI:Team" }, "Team")
  local statText   = tr({ "GUI:TacticalPlayerStatusDialogStatus", "TacticalPlayerStatusDialog:Status", "GUI:Status" }, "Status")
  local rules = {
    { match = { ":Title", "PLAYER STATUS" },      val = titleText },
    { match = { ":PlayerName", "Player Name" },   val = playerText },
    { match = { ":Faction", "Faction" },          val = facText },
    { match = { ":Team", "Team" },                val = teamText },
    { match = { ":Status", "Status" },            val = statText },
    { match = { ":Mute", "Mute" },                val = "" },
  }
  local function walk(clip, depth)
    if not clip or not clip.alive or depth > 6 then
      return
    end
    if clip.kind == "text" then
      local raw = clip.text or ""
      for _, r in ipairs(rules) do
        for _, pat in ipairs(r.match) do
          if raw == pat or (pat:sub(1, 1) == ":" and raw:find(pat, 1, true)) then
            clip.text = r.val
            return
          end
        end
      end
      return
    end
    if clip.kind == "movieclip" then
      for _, ch in ipairs(clip:children()) do
        walk(ch, depth + 1)
      end
    end
  end
  walk(dialog, 0)
end

local function populateStatusRows(dialog)
  local items = dialog and dialog:find("table.items")
  if not items or not items.alive then
    return
  end
  local rowIdx = 0
  for _, p in ipairs(game.players() or {}) do
    if not p.observer then
      rowIdx = rowIdx + 1
      local item = items:attach("tacticalplayerstatusdialog:StatusItem", "row" .. tostring(rowIdx), rowIdx * 2)
      if item then
        item.x = 0
        item.y = (rowIdx - 1) * 28
        local mute = item:child("muteCheckbox")
        if mute then
          mute.visible = false
        end
        local col = (p.color or 0xFFFFFF) % 0x1000000
        local sideKey = FACTION_DISPLAY[p.side or ""]
        local sideText = (sideKey and ui.string(sideKey)) or widgets.str(p.side or "", p.side or "")
        local teamText = (p.team and p.team > 0) and tostring(p.team) or "-"
        local statusText = p.defeated
          and tr({ "GUI:PlayerDead", "APT:Defeated", "TacticalPlayerStatusDialog:Defeated" }, "Defeated")
          or  tr({ "GUI:PlayerAlive", "TacticalPlayerStatusDialog:Playing", "GUI:Playing" }, "Playing")

        local fields = {
          { path = "clanText.field",    text = "" },
          { path = "nameText.field",    text = p.name or "" },
          { path = "factionText.field", text = sideText },
          { path = "teamText.field",    text = teamText },
          { path = "statusText.field",  text = statusText },
        }
        for _, f in ipairs(fields) do
          local tf = item:find(f.path)
          if tf and tf.kind == "text" then
            tf.textColor = col
            tf.text = f.text
          end
        end
      end
    end
  end
end

local statusController = {
  onShow = function(screen)
    helpbox.hide()
    screen:gotoAndStop(12)
    local dialog = screen:child("dialog")
    statusState = { screen = screen, dialog = dialog }
    if dialog then
      dialog.alpha = 1
      stretchStatusDim(dialog)
      localizeStatusHeaders(dialog)
      populateStatusRows(dialog)
      local closeBtn = dialog:child("closeButton")
      if closeBtn then
        widgets.button(closeBtn, tr({ "GUI:TacticalPlayerStatusDialogClose", "APT:Close", "GUI:Close" }, "Close"), function()
          pausemenu.closeStatus()
        end)
      end
    end
  end,
  onHide = function()
    statusState = nil
  end,
  onKey = function(_, key, down, repeated)
    if key == "ESC" or key == "ESCAPE" then
      if down and not repeated then
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        pausemenu.closeStatus()
      end
      return true
    end
    return false
  end,
}

function pausemenu.isStatusOpen()
  return statusState ~= nil and ui.screen(STATUS_SCREEN) ~= nil
end

function pausemenu.toggleStatus()
  if pausemenu.isStatusOpen() then
    pausemenu.closeStatus()
    return false
  end
  if pausemenu.isOpen() then
    return false
  end
  return ui.show(STATUS_SCREEN, nil, statusController) ~= nil
end

function pausemenu.closeStatus()
  if ui.screen(STATUS_SCREEN) then
    ui.hide(STATUS_SCREEN)
  end
end

return pausemenu
