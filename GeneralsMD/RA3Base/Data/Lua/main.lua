-- main.lua -- OpenCNC (R7.7): the game's interface in Red Alert 3 mode, run when the game starts (in a window, without
-- -ra3ui or -ra3apt; GameClient/RA3UI.cpp).
--
-- Out of a game (game.mode() "shell") the front end is shown (shell/shell.lua: the main menu first); while a game
-- loads its load screen (R7.7, shell/loading.lua); in a game the in-game interface (hud/tactical.lua). Once the game has ended for the local player and the end of the game
-- (hud/endgame.lua) has been shown, the game is left for the front end (game.exitGame(), as TacticalEndGameDialog's
-- OnClosed does). A scenario's run (its Lua shows what it tests) and a run without graphics are left alone.

local ui = require("ui")

local launch = game.launch()
if launch.scenario or launch.headless then
  return
end

local shell = require("shell.shell")
local endgame = require("hud.endgame")

local mode = nil
local left = false	-- the game left once its end was shown

local function check()
  local now = game.mode()
  if now == mode then
    if now == "game" and not left then
      local st = endgame.state()
      if st and st.closed then
        left = true
        game.exitGame()
      end
    end
    return
  end
  mode = now
  if now == "game" then
    left = false
    shell.stop()
    if not ui.screen("tacticalhud") then
      ui.show("tacticalhud", nil, require("hud.tactical"))
    end
  elseif now == "loading" then
    if not (shell.has("loading") and shell.start("loading")) then
      shell.stop()
    end
  else
    ui.hide("tacticalhud")
    shell.start("main")
  end
end

ui.every(100, check)
check()
