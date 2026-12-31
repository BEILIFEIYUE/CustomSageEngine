-- tests/window/postgame.lua -- CustomSageEngine (R7.7): the statistics after a game with twelve made-up players, to look at
-- (-ra3ui tests/window/postgame): game.postgame() is replaced by one that gives twelve players of three factions and a
-- 25-minute game (their units, structures and money over it); the screen shows the graph of the units, after 5 s the
-- money, after 7.5 s the table. Then the game ends. The log has "[ra3lua] postgame view: ..." lines.

local ui = require("ui")
local shell = require("shell.shell")
local postgame = require("shell.postgame")

local sides = { { "Allies", "Allies", "FactionAllies" }, { "Soviet", "Soviets", "FactionSoviet" },
                { "Japan", "Rising Sun", "FactionJapan" } }
local images = {}
for _, f in ipairs(game.factions()) do
  if f.side then
    images[f.side] = f.image
  end
end
local colors = game.colors()
local LENGTH, EVERY = 1500, 15
game.postgame = function()
  local players, times = {}, {}
  for t = 0, LENGTH, EVERY do
    times[#times + 1] = t
  end
  for i = 1, 12 do
    local side = sides[(i - 1) % 3 + 1]
    local units, structures, money = {}, {}, {}
    local out = i > 6 and (LENGTH * (i - 4) / 10) or nil	-- (the second half out one after the other)
    for k, t in ipairs(times) do
      local alive = not out or t < out
      units[k] = alive and math.floor(5 + i + 20 * math.sin(t / 300 + i) ^ 2 + t / 60) or 0
      structures[k] = alive and math.floor(3 + math.min(t / 90, 12 + i % 4)) or 0
      money[k] = math.floor((t / 60) * (900 + 60 * i))
    end
    players[i] = { slot = i, name = i == 1 and "Player" or ("Computer " .. i), faction = side[2], side = side[1],
                   template = side[3], image = images[side[1]], color = colors[i] and colors[i].color or 0xFFFFFF,
                   team = i <= 6 and 1 or 2, ["local"] = i == 1, human = i == 1, won = i <= 6, defeated = out ~= nil,
                   stats = { unitsBuilt = 40 + i, unitsLost = 10 + i, unitsKilled = 30 + 2 * i, structuresBuilt = 12 + i,
                             structuresLost = i % 5, structuresKilled = i % 7, structuresCaptured = i % 3,
                             moneyEarned = money[#money], moneySpent = money[#money] - 1000 },
                   units = units, structures = structures, money = money }
  end
  return { over = true, map = "Twelve", length = LENGTH, every = EVERY, times = times, players = players }
end

local function report(what)
  local st = postgame.state()
  if not st then
    print("postgame view: " .. what .. ": not shown")
    return
  end
  local visible = 0
  for _, c in ipairs(st.circles) do
    if c.visible then
      visible = visible + 1
    end
  end
  print(string.format("postgame view: %s: tab %s, %d players, %d columns, %d circles, %d lines, x %s, y %s", what,
                      tostring(st.tab), #st.players, st.columns or 0, visible, st.lines or 0,
                      table.concat(st.xticks or {}, " "), table.concat(st.yticks or {}, " ")))
end

print("postgame view: shown " .. tostring(shell.start("postgame")))
ui.after(2000, function()
  report("units")
end)
ui.after(5000, function()
  postgame.tab("money")
  report("money")
end)
ui.after(7500, function()
  postgame.tab("stats")
  report("stats")
end)
ui.after(10500, function()
  ui.quit()
end)
