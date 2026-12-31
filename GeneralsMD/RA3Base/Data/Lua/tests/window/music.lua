-- tests/window/music.lua -- CustomSageEngine (R7.7): the front end's music, to listen to (-ra3ui tests/window/music): the main
-- menu with its music (MenuTrack) for SECONDS; then the Soviets' StatsWinTrack (game.musicEvent("SetPlayerSoviet"),
-- game.music("StatsWinTrack")) for 8 s, MenuTrack again (its next track) for 8 s, the music stopped; 2 s later the game
-- ends. The log has "[ra3lua] music: ..." lines each second: the event, the node and sample playing, the seconds of it.

local ui = require("ui")
require("main")
local shell = require("shell.shell")

local SECONDS = 12

local plan = {
  { at = SECONDS, fn = function()
      game.musicEvent("SetPlayerSoviet")
      print("music: StatsWinTrack " .. tostring(game.music("StatsWinTrack")))
    end },
  { at = SECONDS + 8, fn = function()
      print("music: MenuTrack " .. tostring(game.music("MenuTrack")))
    end },
  { at = SECONDS + 16, fn = function()
      game.music("")
      print("music: stopped")
    end },
  { at = SECONDS + 18, fn = function()
      ui.quit()
    end },
}

local started = nil
local seconds = 0
ui.every(1000, function()
  if not started then
    if shell.current() == "main" and not shell.busy() then
      started = 0
    else
      return
    end
  end
  local m = game.musicState()
  print(string.format("music: %2d s: %s node %d sample %d %.1f s, %d queued, %d played", seconds, m.event, m.node,
                      m.sample, m.seconds, m.queued, m.played))
  for _, p in ipairs(plan) do
    if p.at == seconds then
      p.fn()
    end
  end
  seconds = seconds + 1
end)
