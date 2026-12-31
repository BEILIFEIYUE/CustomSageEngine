-- tests/challenge/warriors.lua -- the second Commander's Challenge of Uprising: the two empires' warriors the map puts in its middle
-- (56 and 55, the teams Player_1/TEAM - Warriors and Player_2/TEAM - Warriors: one name, two sides) are both there and go for each
-- other after 17 seconds; both have their 6 archers.
--   customsageengine.exe ... -raugame <Uprising dir> -win -ra3ui tests/challenge/warriors

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local passed, failed = 0, 0
local function expect(ok, text)
  if ok then passed = passed + 1 else failed = failed + 1 end
  print("warriors: " .. (ok and "PASS " or "FAIL ") .. text)
end

local function count(template)
  local n, sides = {}, 0
  for _, id in ipairs(game.objects() or {}) do
    local o = game.object(id)
    if o and o.template == template and o.owner then
      if not n[o.owner] then sides = sides + 1 end
      n[o.owner] = (n[o.owner] or 0) + 1
    end
  end
  local list = {}
  for _, v in pairs(n) do list[#list + 1] = v end
  table.sort(list)
  return table.concat(list, " and "), sides, (list[1] or 0) + (list[2] or 0)
end

local phase, timer = "start", nil
timer = ui.every(50, function()
  if phase == "start" then
    if game.mode() ~= "shell" or shell.busy() then return end
    for _, sc in ipairs(game.scenarioCatalog().scenarios) do
      if sc.number == 2 then expect(game.startChallenge(sc.uiName, "Soviet") == true, "starts") end
    end
    phase = "placed"
  elseif game.mode() ~= "game" or game.frame() < 5 then
    return
  elseif phase == "placed" then
    local warriors, archers = count("JapanAntiInfantryInfantry"), count("JapanArcherInfantry")
    expect(warriors == "55 and 56", "warriors: " .. warriors)
    expect(archers == "6 and 6", "archers: " .. archers)
    if game.fastForward then game.fastForward(true) end
    phase = "fight"
  elseif game.frame() >= 540 then
    ui.cancel(timer)
    -- (by now a handful is left, of one side or of both: that differs from game to game)
    local text, _, all = count("JapanAntiInfantryInfantry")
    expect(all < 80, "they have fought, left: " .. text)
    print(string.format("warriors: DONE (%d passed, %d failed)", passed, failed))
    ui.quit()
  end
end)
