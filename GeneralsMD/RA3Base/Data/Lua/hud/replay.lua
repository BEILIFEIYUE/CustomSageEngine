-- hud/replay.lua -- CustomSageEngine (R7.8 (3)): the replay control panel (igm_replayControlPanel) while a replay is played back,
-- which hud/tactical.lua loads into "main.replayControl" (TacticalHUD hides that stage otherwise).
--
-- The movie: one button, "ffButtonMC" ("up", "over", "down"; "hitAreaButton" where it takes the mouse; its picture
-- "imageMC": "normal", "selected" while the playback is fast). Its class (not run here) sent the game OnClicked; here a
-- click makes the playback as fast as the machine can (game.fastForward: Zero Hour's TiVO mode) and, again, as the game
-- goes. The sound of a button (GuiShellStandardButtonClick).
--
-- replay.attach(stage) when the panel is loaded; replay.update() each frame; replay.detach(); replay.button() -> the
-- button's hit area (where to click: tests); replay.fast() -> whether the playback is fast.

local ui = require("ui")

local replay = {}

local s = nil

local function show()
  if not (s and s.button and s.button.alive) then
    return
  end
  s.button:gotoAndStop(s.down and "down" or (s.over and "over" or "up"))
  local image = s.button:child("imageMC")
  if image then
    image:gotoAndStop(replay.fast() and "selected" or "normal")
  end
end

function replay.attach(stage)
  replay.detach()
  if not stage then
    return
  end
  stage.visible = true
  s = { stage = stage, button = stage:find("ffButtonMC") }
  local hit = s.button and s.button:child("hitAreaButton")
  s.hit = hit
  if hit then
    hit:on("enter", function()
      s.over = true
      show()
    end)
    hit:on("leave", function()
      s.over, s.down = false, false
      show()
    end)
    hit:on("press", function()
      s.down = true
      show()
    end)
    hit:on("click", function()
      s.down = false
      ui.sound("GuiShellStandardButtonClick")
      game.fastForward(not replay.fast())
      show()
    end)
  end
  show()
end

function replay.update()
  if s then
    local fast = replay.fast()
    if fast ~= s.shownFast then
      s.shownFast = fast
      show()
    end
  end
end

function replay.detach()
  s = nil
end

function replay.button()
  return s and s.hit
end

function replay.fast()
  local r = game.replay()
  return r ~= nil and r.fastForward == true
end

return replay
