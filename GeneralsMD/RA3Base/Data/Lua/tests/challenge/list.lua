-- tests/challenge/list.lua -- the 50 Commander's Challenges of Uprising as its data has them, one line each (then quits):
--   customsageengine.exe ... -raugame <Uprising dir> -headless -ra3ui tests/challenge/list

local ui = require("ui")
require("main")

local catalog = game.scenarioCatalog() or {}
for _, sc in ipairs(catalog.scenarios or {}) do
  local enemies = {}
  for _, e in ipairs(sc.enemies) do
    enemies[#enemies + 1] = string.format("%s/%s/%s/t%d/s%d", e.faction, e.personality, e.difficulty, e.team, e.startPosition)
  end
  print(string.format("challenge_list: %02d|%s|%s|start %d|team %d|crates %s|%s", sc.number, sc.title, sc.mapName,
    sc.playerStartPosition, sc.playerTeam, tostring(sc.useRandomCrates), table.concat(enemies, " ")))
end
for i, f in ipairs(game.factions() or {}) do
  print("challenge_list: faction " .. i .. " " .. tostring(f.index) .. " " .. tostring(f.name) .. " " .. tostring(f.side))
end
print("challenge_list: DONE")
ui.quit()
