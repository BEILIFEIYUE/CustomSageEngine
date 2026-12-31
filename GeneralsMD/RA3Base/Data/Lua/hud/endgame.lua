-- hud/endgame.lua -- CustomSageEngine (R7.6): the end of the game (TacticalEndGameDialog), shown over the in-game interface
-- once the game has ended for the local player (game.result()): his alliance won, he is out, or (an observer's) one
-- alliance is left.
--
-- The screen, and what its script did (done here): "panel" at "Victory", "Defeat" or "GameOver" (SetEndGameType); in
-- it "imageMC" at the player's faction (SetFaction: "Allies", "Soviet", "Japan"), the text clip at its depth 5 (two
-- fields, a shadow and the text: "VICTORIOUS" APT:Victorious, "DEFEATED" APT:Defeat, "GAME OVER" APT:EndGameOver),
-- and "background" (half black) stretched over the whole window. Its timeline fades it in, loops "_loop" (frames 6 ..
-- 37) seven times, fades it out and stops at its last frame ("OnClosed"): the screen goes.
-- The game goes on behind it (the score screen comes with the front end, R7.7).
--
-- endgame.update(ms) (hud/tactical.lua); endgame.state() -> nil, or { result, shown, closed, loops }.

local ui = require("ui")

local endgame = {}

local SCREEN = "tacticalendgamedialog"
local LOOPS = 7
local LOOP_END = 37		-- (the timeline's frame that went back to "_loop": its 36th, counted from 1 37th)
local TYPES = { victory = { "Victory", "APT:Victorious" }, defeat = { "Defeat", "APT:Defeat" },
                gameover = { "GameOver", "APT:EndGameOver" } }

local s = nil	-- once the game has ended

local function atDepth(obj, depth)
  for _, c in ipairs(obj:children()) do
    if c.depth == depth then
      return c
    end
  end
  return nil
end

-- the background over the whole window (the movie, 1024 x 768, is fitted in the window and centred)
local function stretch(screen, panel)
  local background = panel:child("background")
  if not background then
    return
  end
  local w, h = ui.viewport()
  local scale = math.min(w / 1024, h / 768)
  background.x = -(w - 1024 * scale) / 2 / scale
  background.y = -(h - 768 * scale) / 2 / scale
  background.scaleX = w / scale / 99.5
  background.scaleY = h / scale / 99.5
end

local controller = {}

function controller.onShow(screen, args)
  local t = TYPES[args.result] or TYPES.gameover
  local panel = screen:child("panel")
  if panel then
    panel:gotoAndPlay(t[1])
    local image = panel:child("imageMC")
    if image then
      image:gotoAndPlay(args.faction)
    end
    local text = atDepth(panel, 5)
    for _, field in ipairs(text and text:children() or {}) do
      if field.kind == "text" then
        field.text = ui.string(t[2]) or t[1]
      end
    end
    stretch(screen, panel)
  end
  -- its loops, then its end
  screen:on("frame", function(obj, frame)
    if frame == LOOP_END and s.loops < LOOPS - 1 then
      s.loops = s.loops + 1
      screen:gotoAndPlay("_loop")
    elseif frame >= screen.frames then
      s.closed = true
      ui.after(0, function()
        ui.hide(SCREEN)
      end)
    end
  end)
  s.shown = true
end

function controller.onHide(screen)
  if s then
    s.shown = false
  end
end

function endgame.update(ms, faction)
  local result = game.inGame() and game.result()
  if not result then
    if s then
      s = nil
      ui.hide(SCREEN)
    end
    return
  end
  if s or (game.endScreenWaits and game.endScreenWaits()) then
    return
  end
  s = { result = result, loops = 0, shown = false, closed = false }
  ui.show(SCREEN, { result = result, faction = faction or "Allies" }, controller)
end

function endgame.state()
  if not game.inGame() or not game.result() then
    return nil
  end
  return s
end

return endgame
