-- tests/game/allies.lua -- CustomSageEngine (R7.5): the whole Allied game of tools/ra3/scenarios/game_allies.txt played as the
-- interface plays it: what the player sees through game.* (the state), what he does through game.* (GameMessages,
-- carried out on the next frame). The scenario lua_allies.txt sets up the enemy's base and tops the money up once, as
-- game_allies does; everything the player does and checks is here.
--
-- Its steps by scenario frame (scenario.time()); scenario.expect counts with the scenario's expectations.

local me = game.localPlayer()
local units = {}	-- what the player has found or built, by the scenario's names

local function expect(ok, text)
  return scenario.expect(ok, text)
end

-- the player's object of a kind nearest to a place (within radius), or nil
local function find(template, x, y, radius)
  local best, bestD
  for _, id in ipairs(game.objects { template = template, owner = me, x = x, y = y, radius = radius or 60 }) do
    local o = game.object(id)
    local d = (o.x - x) ^ 2 + (o.y - y) ^ 2
    if not bestD or d < bestD then
      best, bestD = id, d
    end
  end
  return best
end

local function count(template)
  return #game.objects { template = template, owner = me }
end

local function near(name, dx, dy)
  local o = game.object(scenario.unit(name))
  return o.x + dx, o.y + dy
end

-- builds it in the yard (it takes its time there), puts it down later
local function build(what)
  expect(game.build(units.cy, what), "build " .. what)
end

local function place(name, what, x, y, angle)
  expect(game.place(units.cy, what, x, y, angle), "place " .. what)
  units["placing " .. name] = { what = what, x = x, y = y }
end

-- a building put down a while ago: found where it was put, and named for the scenario
local function placed(name)
  local p = units["placing " .. name]
  local id = find(p.what, p.x, p.y, 40)
  if expect(id ~= nil, name .. " is there") then
    units[name] = id
    scenario.name(name, id)
  end
  return id
end

local function all(template)
  return game.objects { template = template, owner = me }
end

local steps = {}

steps[1] = function()
  local p = game.player()
  expect(p.money == 10000, "money " .. p.money .. " = 10000")
  expect(game.buyProtocol("PlayerTech_Allied_SatelliteSweep"), "buy the satellite sweep")
end

steps[2] = function()
  local bought = false
  for _, pr in ipairs(game.protocols()) do
    if pr.name == "PlayerTech_Allied_SatelliteSweep" then
      bought = pr.bought
    end
  end
  expect(bought, "the satellite sweep is bought")
end

-- up onto the grass: the yard packs up into its MCV, which drives up and unpacks
steps[5] = function()
  units.cy = scenario.unit("cy")
  local hasPack = false
  for _, pw in ipairs(game.object(units.cy).powers) do
    if pw.name == "RA3_SpecialPower_PackReplaceSelf" then
      hasPack = pw.ready >= 1
    end
  end
  expect(hasPack, "the yard can pack up")
  game.power(units.cy, "RA3_SpecialPower_PackReplaceSelf")
end

steps[80] = function()
  units.mcv = find("AlliedMCV", 1315, 1278)
  expect(units.mcv ~= nil, "the MCV")
end

steps[85] = function()
  game.select({ units.mcv })
  game.move(1515, 2080)
end

steps[700] = function()
  local o = game.object(units.mcv)
  expect(o and math.abs(o.x - 1515) < 20 and math.abs(o.y - 2080) < 20, "the MCV is up on the grass")
  game.power(units.mcv, "RA3_SpecialPower_UnpackReplaceSelf", o.x, o.y)
end

-- the base: one queue for the main buildings (and the yard's research), one at a time
steps[800] = function()
  units.cy = find("AlliedConstructionYard", 1515, 2080)
  expect(units.cy ~= nil, "the yard is up again")
end

local function canBuild(what)
  local ok, why = false, "not in its commands"
  for _, c in ipairs(game.commands(units.cy)) do
    if c.kind == "building" and c.name == what then
      ok, why = c.available, c.why
    end
  end
  return ok, why
end

steps[1100] = function()
  local ok, why = canBuild("AlliedPowerPlant")
  expect(ok, "the yard can build a power plant" .. (ok and "" or " (" .. tostring(why) .. ")"))
  build("AlliedPowerPlant")
end
steps[1200] = function()
  local q = game.construction(units.cy)
  expect(q[1] and q[1].name == "AlliedPowerPlant" and not q[1].ready and q[1].progress > 0, "the power plant is being built")
  local ok, why = canBuild("AlliedRefinery")
  expect(not ok and why == "its queue is busy", "nothing else in that queue meanwhile (" .. tostring(why) .. ")")
end
steps[1405] = function() place("pp1", "AlliedPowerPlant", 1215, 1934, 90) end
steps[1500] = function()
  local pp = placed("pp1")
  expect(pp and not game.object(pp).underConstruction, "pp1 is finished")
  build("AlliedRefinery")
end
steps[2105] = function() place("rf", "AlliedRefinery", 1515, 1634, 90) end
steps[2110] = function()
  placed("rf")
  build("AlliedPowerPlant")
end
steps[2415] = function() place("pp2", "AlliedPowerPlant", 1215, 2234, 90) end
steps[2420] = function()
  placed("pp2")
  build("AlliedBarracks")
end
steps[2725] = function() place("bk", "AlliedBarracks", 1215, 1634, 90) end
steps[2730] = function()
  placed("bk")
  expect(count("AlliedMiner") == 1, "the refinery's miner")
  expect(game.player().money >= 0, "money >= 0")
  expect(game.research(units.cy, "RA3_Upgrade_AlliedTech2"), "research the security clearance")
end
-- (2900: the scenario tops the money up)
steps[2900] = function()
  expect(game.produce(units.bk, "AlliedAntiInfantryInfantry", 4), "four peacekeepers")
end
steps[2902] = function()
  expect(#game.queue(units.bk) == 4, "four in the barracks' queue")
end
steps[3190] = function()
  expect(game.hasUpgrade(units.cy, "RA3_Upgrade_AlliedTech2"), "the security clearance")
  build("AlliedWarFactory")
end
steps[3795] = function() place("wf", "AlliedWarFactory", 1965, 2084, 0) end
steps[3800] = function()
  placed("wf")
  build("AlliedPowerPlant")
end
steps[3950] = function()
  expect(game.produce(units.wf, "AlliedAntiVehicleVehicleTech1", 6), "six Guardian tanks")
end
steps[4105] = function() place("pp3", "AlliedPowerPlant", 1065, 1784, 90) end
steps[4110] = function()
  placed("pp3")
  build("AlliedAirfield")
end
steps[4565] = function() place("af", "AlliedAirfield", 1475, 2374, 0) end
steps[4700] = function()
  placed("af")
  build("AlliedTechStructure")
  expect(game.produce(units.af, "AlliedAntiGroundAircraft", 2), "two Vindicators")
end
steps[5605] = function() place("ts", "AlliedTechStructure", 1665, 1934, 0) end
steps[5700] = function()
  placed("ts")
  build("AlliedSuperWeaponAdvanced")
end
-- (2026-11-02: 30 east: at 1215 the ground is not flat enough by the original's rule since 10-31)
steps[6605] = function() place("pc", "AlliedSuperWeaponAdvanced", 1255, 2534, 0) end
steps[6700] = function()
  local pc = placed("pc")
  expect(pc and not game.object(pc).underConstruction, "the proton collider is finished")
  local p = game.player()
  expect(p.powerProduced >= p.powerConsumed, "power enough: " .. p.powerProduced .. " >= " .. p.powerConsumed)
  expect(count("AlliedAntiVehicleVehicleTech1") == 6, "6 Guardians")
  expect(count("AlliedAntiInfantryInfantry") == 4, "4 peacekeepers")
  expect(count("AlliedAntiGroundAircraft") == 2, "2 Vindicators")
  expect(p.money >= 0, "money >= 0")
end
-- the attack: the satellite sweep flies over their base, the proton collider (its charge skipped by the scenario)
-- hits the yard, the army goes in. (2026-11-02) The collider leaves a construction yard at about half (five shots of
-- 400 EXPLOSIVE, 125% against its armor: 2500 at most of its 5000); the army finishes it.
steps[6710] = function()
  local x, y = near("ey", 0, 0)
  expect(game.power(game.player().spellBook, "RA3_SpecialPowerSatelliteSweep", x, y), "the satellite sweep")
  units.army = {}
  for _, t in ipairs({ "AlliedAntiVehicleVehicleTech1", "AlliedAntiInfantryInfantry" }) do
    for _, id in ipairs(all(t)) do
      units.army[#units.army + 1] = id
    end
  end
  units.air = all("AlliedAntiGroundAircraft")
end
steps[6711] = function()
  local x, y = near("ey", 0, 0)
  expect(game.power(units.pc, "RA3_SpecialPowerParticleCannon", x, y), "the proton collider")
  game.select(units.army)
  game.attackMove(near("ey", -200, 300))
  game.select(units.air)
  game.attack(scenario.unit("es"))
end
steps[7000] = function()
  local ey = scenario.unit("ey")
  local o = ey and game.object(ey)
  expect(o ~= nil and o.health < 3000, "their yard is hit: " .. (o and tostring(o.health) or "gone") .. " < 3000")
end
steps[9000] = function()
  game.select(units.army)
  game.attack(scenario.unit("eb"))
  game.select(units.air)
  game.attack(scenario.unit("ep"))
end
steps[10200] = function()
  game.select(units.army)
  game.attack(scenario.unit("ey"))
end
steps[11400] = function()
  game.select(units.army)
  game.attack(scenario.unit("ep"))
end
steps[13500] = function()
  expect(scenario.unit("ey") == nil and scenario.unit("eb") == nil and scenario.unit("ep") == nil,
         "their yard, barracks and power plant are gone")
  local enemyActive = false
  for _, p in ipairs(game.players()) do
    if p.index ~= me and p.active then
      enemyActive = true
    end
  end
  expect(not enemyActive, "the enemy is defeated")
  local p = game.player()
  expect(p.active, "we are not")
  expect(p.rank >= 2, "rank " .. p.rank .. " >= 2")
end

return steps
