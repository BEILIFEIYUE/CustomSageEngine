-- tests/window/aftergame.lua -- CustomSageEngine (R7.7): a skirmish played for a while and left, its statistics to look at
-- (-ra3ui tests/window/aftergame [-noFPSLimit]): from the main menu a skirmish on Rock Ridge starts (game.startSkirmish:
-- the player, Allies, and three Hard computers, $10,000); after SECONDS of the game's time it is left (game.exitGame);
-- the statistics show its graph of the units, after 3 s the money, after 6 s the table; then the game ends. The log has
-- "[ra3lua] aftergame: ..." lines: the players' statistics, the graph's ticks.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local postgame = require("shell.postgame")

local SECONDS = 150
local MAP = "map_mp_4_feasel2"

local function template(side)
  for _, f in ipairs(game.factions()) do
    if f.side == side then
      return f.template
    end
  end
end

local stage = "menu"
local id
id = ui.every(200, function()
  if stage == "menu" then
    if shell.current() == "main" and not shell.busy() then
      local ok, why = game.startSkirmish{ map = MAP, money = 10000, slots = {
        { state = "player", faction = template("Allies"), color = 0, team = -1, position = -1 },
        { state = "hard", faction = template("Soviet"), color = 1, team = -1, position = -1 },
        { state = "hard", faction = template("Japan"), color = 2, team = -1, position = -1 },
        { state = "hard", faction = template("Allies"), color = 3, team = -1, position = -1 },
      } }
      print("aftergame: started " .. tostring(ok) .. " " .. tostring(why or ""))
      stage = "playing"
    end
  elseif stage == "playing" then
    if game.mode() == "game" and game.frame() >= SECONDS * 30 then
      game.exitGame()
      stage = "left"
    end
  elseif stage == "left" then
    local st = postgame.state()
    if shell.current() == "postgame" and st then
      for _, r in ipairs(st.rows) do
        print("aftergame: " .. r.label .. ": " .. table.concat(r.values, " / "))
      end
      print("aftergame: units " .. table.concat(st.xticks, " ") .. " | " .. table.concat(st.yticks, " "))
      stage = "shown"
      ui.after(3000, function()
        postgame.tab("money")
        local m = postgame.state()
        print("aftergame: money " .. table.concat(m.xticks, " ") .. " | " .. table.concat(m.yticks, " "))
      end)
      ui.after(6000, function()
        postgame.tab("stats")
      end)
      ui.after(9000, function()
        ui.cancel(id)
        ui.quit()
      end)
    end
  end
end)
