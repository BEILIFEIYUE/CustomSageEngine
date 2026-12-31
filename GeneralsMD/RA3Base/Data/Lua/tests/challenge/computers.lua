-- tests/challenge/computers.lua -- two computers of Uprising (or Red Alert 3) against each other, the player looks on: both must
-- begin to build, make units and spend. The players' names are not "player<slot>" in Uprising (Player_<start position>), and a
-- computer that does not find its slot by its name does nothing.
--   customsageengine.exe ... -raugame <Uprising dir> -win -ra3ui tests/challenge/computers

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local MAP = game.uprisingMode() == "pure" and "map_mp_2_feasel1_ep1" or "map_mp_2_feasel1"
local passed, failed = 0, 0
local function expect(ok, text)
  if ok then passed = passed + 1 else failed = failed + 1 end
  print("computers: " .. (ok and "PASS " or "FAIL ") .. text)
end

local started = false
local timer
timer = ui.every(60, function()
  if not started then
    if game.mode() ~= "shell" or shell.current() ~= "main" or shell.busy() then return end
    local side = {}
    for _, f in ipairs(game.factions()) do if f.side then side[f.side] = f.template end end
    started = game.startSkirmish{ map = MAP, money = 10000, slots = {
      { state = "player", faction = -2, team = -1, position = -1 },
      { state = "medium", faction = side.Allies, team = 0, position = 0 },
      { state = "medium", faction = side.Soviet, team = 1, position = 1 } } }
    expect(started == true, "starts")
    return
  end
  if game.mode() ~= "game" then return end
  if game.fastForward then game.fastForward(true) end
  if game.frame() < 2500 and not game.result() then return end
  ui.cancel(timer)
  local units, buildings, count = {}, {}, 0
  for _, id in ipairs(game.objects()) do
    local o = game.object(id)
    if o and o.owner then
      if o.structure then buildings[o.owner] = (buildings[o.owner] or 0) + 1
      elseif o.infantry or o.vehicle or o.aircraft or o.ship then units[o.owner] = (units[o.owner] or 0) + 1 end
    end
  end
  for _, p in ipairs(game.players()) do
    if not p.human then
      count = count + 1
      local u, b = units[p.index] or 0, buildings[p.index] or 0
      expect(b > 1 and u > 0 and p.money ~= 10000, string.format("%s has %d buildings, %d units, $%d", p.side, b, u, p.money))
    end
  end
  expect(count == 2, count .. " computers")
  print(string.format("computers: DONE (%d passed, %d failed)", passed, failed))
  ui.quit()
end)
