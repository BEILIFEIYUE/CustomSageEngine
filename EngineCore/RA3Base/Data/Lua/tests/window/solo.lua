-- tests/window/solo.lua -- CustomSageEngine (2026-10-28): a skirmish of one player (-ra3ui tests/window/solo [-noFPSLimit]): from
-- the main menu game.startSkirmish starts Rock Ridge with the local player alone (the other slots closed: it took two
-- players before); the game must go on (game.result() nil: no victory at the start), then a computer on his team too
-- (the second game: one side, Zero Hour's sandbox; on the same map in the same run, which crashed before the map's
-- assets were let go of: RA3Render::whenMapAssetsGo). Pictures solo_alone, solo_team (game.snapshot); the log has
-- "[ra3lua] solo: ..." lines.

local ui = require("ui")
require("main")
local shell = require("shell.shell")

local MAP = "map_mp_4_feasel2"
local SECONDS = 40

local function template(side)
  for _, f in ipairs(game.factions()) do
    if f.side == side then
      return f.template
    end
  end
end

local games = {
  { name = "alone", slots = {
    { state = "player", faction = template("Allies"), color = 0, team = -1, position = -1 },
  } },
  { name = "team", slots = {
    { state = "player", faction = template("Allies"), color = 0, team = 0, position = -1 },
    { state = "hard", faction = template("Soviet"), color = 1, team = 0, position = -1 },
  } },
}
local n = 1
local stage = "menu"
local id
id = ui.every(250, function()
  local g = games[n]
  if stage == "menu" then
    if shell.current() == "main" and not shell.busy() then
      local ok, why = game.startSkirmish{ map = MAP, money = 10000, slots = g.slots }
      print("solo: " .. g.name .. ": started " .. tostring(ok) .. " " .. tostring(why or ""))
      if not ok then
        ui.cancel(id)
        ui.quit()
        return
      end
      stage = "playing"
    end
  elseif stage == "playing" then
    if game.mode() == "game" then
      local f = game.frame()
      if f % 150 < 8 then
        print("solo: " .. g.name .. ": frame " .. f .. ", result " .. tostring(game.result()))
      end
      if f >= SECONDS * 15 then
        print("solo: " .. g.name .. ": after " .. SECONDS .. " s the result is " .. tostring(game.result()))
        game.snapshot("solo_" .. g.name)
        stage = "shot"
        ui.after(1500, function()
          game.exitGame()
          stage = "left"
        end)
      end
    end
  elseif stage == "left" then
    if shell.current() == "postgame" or shell.current() == "main" then
      n = n + 1
      if n > #games then
        ui.cancel(id)
        ui.after(1000, function() ui.quit() end)
        stage = "done"
      else
        shell.go("main")
        stage = "menu"
      end
    end
  end
end)
