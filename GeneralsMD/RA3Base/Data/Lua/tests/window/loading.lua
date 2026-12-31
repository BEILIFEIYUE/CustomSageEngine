-- tests/window/loading.lua -- CustomSageEngine (R7.7): the load screen with twelve made-up players, to look at
-- (-ra3ui tests/window/loading): game.loadInfo() is replaced by one that gives twelve players of two teams, their
-- progress going up; the screen shows two boxes of six. Then the game ends.

local ui = require("ui")
local shell = require("shell.shell")

local started = ui.time()
local factions = { "Allies", "Soviets", "Rising Sun" }
game.loadInfo = function()
  local progress = math.min(100, math.floor((ui.time() - started) / 60))
  local players = {}
  for i = 1, 12 do
    players[i] = { slot = i, name = i == 1 and "Player" or ("Computer " .. i), team = i <= 6 and 1 or 2,
                   faction = factions[(i - 1) % 3 + 1], progress = progress, human = i == 1, ["local"] = i == 1 }
  end
  return { map = "Twelve", players = players }
end

print("loading view: shown " .. tostring(shell.start("loading")))
ui.after(4000, function()
  print("loading view: " .. #require("shell.loading").rows() .. " rows")
end)
ui.after(7000, function()
  ui.quit()
end)
