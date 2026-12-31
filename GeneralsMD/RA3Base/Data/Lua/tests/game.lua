-- tests/game.lua -- CustomSageEngine (R7.5): the native module `game` (GameClient/RA3GameAPI.h) outside a game. In a game it is
-- tested by tools/ra3/scenarios/lua_allies.txt, a whole game played through it (Data/Lua/tests/game/allies.lua).

local test = require("test")

test.case("the module is there", function()
  test.eq(type(game), "table")
  for _, name in ipairs({ "inGame", "frame", "localPlayer", "player", "players", "object", "objects", "selection",
                          "commands", "queue", "construction", "protocols", "hasUpgrade", "pick", "template",
                          "toScreen", "canPlace", "lookAt", "build", "cancelBuild",
                          "place", "placeWall", "hold", "produce", "cancelProduce", "research", "cancelResearch",
                          "sell", "repair", "stance", "power", "rally", "buyProtocol", "select", "move", "attackMove",
                          "attack", "stop", "enter", "evacuate" }) do
    test.eq(type(game[name]), "function", "game." .. name)
  end
end)

test.case("(R10.13) the debug mode outside a game", function()
  test.eq(game.debugMode(), false)
  local ok, why = game.debugPause(true)
  test.eq(ok, false)
  test.eq(why, "not in a game")
  test.eq(game.debugStep(1), false)
  test.eq(game.debugText():find("不在游戏中", 1, true) ~= nil, true)
  local o = game.debugOptions { buildings = true }
  test.eq(o.buildings, true)
  test.eq(o.cells, true)
  test.eq(game.debugOptions { buildings = false }.buildings, false)
  test.eq(game.debugDrawn().objects, 0)
end)

test.case("no game: nothing to see", function()
  test.eq(game.inGame(), false)
  test.eq(game.object(1), nil)
  test.eq(game.object(nil), nil)
  test.eq(#game.objects {}, 0)
  test.eq(#game.selection(), 0)
  test.eq(#game.commands(1), 0)
  test.eq(#game.queue(1), 0)
  test.eq(#game.construction(1), 0)
  test.eq(game.hasUpgrade(1, "RA3_Upgrade_AlliedTech2"), false)
  test.eq(game.template("No_Such_Thing"), nil)
end)

test.case("commands need what they name", function()
  local function refused(why, ok, got)
    test.eq(ok, false)
    test.eq(got, why)
  end
  refused("no such object", game.build(123456, "AlliedPowerPlant"))
  refused("no such object", game.place(123456, "AlliedPowerPlant", 0, 0))
  refused("no such object", game.produce(123456, "AlliedAntiInfantryInfantry"))
  refused("no such object", game.sell(123456))
  refused("no such object", game.stance({}, "GUARD"))
  refused("no such object", game.power(123456, "RA3_SpecialPowerSatelliteSweep", 0, 0))
  refused("no such object", game.attack(123456))
  refused("no such object", game.canPlace(123456, "AlliedPowerPlant", 0, 0))
  refused("no such protocol", game.buyProtocol("PlayerTech_No_Such_Protocol"))
end)
