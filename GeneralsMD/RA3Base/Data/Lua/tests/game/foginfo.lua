-- tests/game/foginfo.lua -- CustomSageEngine (R11.4): what the interface tells of a building in the fog, as the scenario
-- tools/ra3/scenarios/foginfo.txt sets it up (windowed): the map's observation post, never seen (neutral), taken by an
-- enemy engineer at frame 10 or so; the local player's Guardian tank t1 and engineer g1 950 and 520 away; the map revealed at 600.
--   1. in the fog from the start: game.object(id).ghost has its player then (none: neutral), its health then (full);
--   2. taken by the enemy in the fog: the picture's player is still none, the object's own is the enemy;
--   3. the tank selected, the mouse over the post: the cursor is not an attack one (it looks neutral);
--   4. a left click on it does not select it;
--   5. the engineer selected, the mouse over it: the cursor for a neutral building (going in, to take it);
--   6. seen again: no picture, and the tank's cursor over it is an attack one.
-- What it checks goes to scenario.expect.

local ui = require("ui")

local frames = {}
local memo = {}
-- the cursors of an attack (OutRange: the target too far away to shoot at from where it stands)
local ATTACK = { AttackObj = true, OutRange = true }

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function describe(o)
  if not o then
    return "gone"
  end
  local g = o.ghost
  return string.format("owner %s, %s, health %.0f / %.0f, picture %s", tostring(o.owner), tostring(o.shroud), o.health,
    o.maxHealth, g and string.format("(owner %s, neutral %s, health %.0f / %.0f, built %.0f%%)", tostring(g.owner),
    tostring(g.neutral), g.health, g.maxHealth, g.constructed) or "none")
end

-- the post's place on the screen (its middle, a little above the ground)
local function postPoint()
  local op = unit("op")
  if not op then
    return nil
  end
  return game.toScreen(op.x, op.y, op.z + 30)
end

-- the mouse over the post with that unit selected (the scenario selects it just before frame t), the cursor read a few
-- frames later (t + 6)
local function hover(t, who, check)
  frames[t] = function()
    local x, y = postPoint()
    if x then
      ui.input.win32("move", x, y)
    end
  end
  frames[t + 3] = function()
    local x, y = postPoint()
    if x then
      ui.input.win32("move", x + 1, y)
    end
  end
  frames[t + 6] = function()
    local x, y = postPoint()
    local at = x and game.pick(x, y)
    local op = unit("op")
    local c = game.cursor()
    local sel = game.selection()
    local first = sel[1] and game.object(sel[1])
    scenario.log(string.format("%s selected (%d: %s), the mouse over the post (%s): cursor %s, under the mouse %s", who,
      #sel, first and first.template or "-", describe(op), tostring(c),
      tostring(at and at.object and game.object(at.object).template)))
    check(c, op, at)
  end
end

frames[1] = function()
  if not ui.screen("tacticalhud") then
    ui.show("tacticalhud", nil, require("hud.tactical"))
  end
  local op = unit("op")
  if op then
    game.lookAt(op.x - 120, op.y - 40)
  end
end

frames[30] = function()
  local op = unit("op")
  scenario.log("the post at frame 30: " .. describe(op))
  local g = op and op.ghost
  scenario.expect(g ~= nil and g.owner ~= nil and g.neutral and g.maxHealth > 0 and g.health == g.maxHealth and
                  not g.underConstruction and g.constructed == 100,
                  "in the fog from the start: the picture has its player, its full health, built")
  memo.seenOwner = g and g.owner
end

frames[380] = function()
  local op = unit("op")
  scenario.log("the post at frame 380: " .. describe(op))
  local g = op and op.ghost
  scenario.expect(op ~= nil and op.shroud == "fogged" and g ~= nil and g.owner == memo.seenOwner and g.neutral and
                  op.owner ~= memo.seenOwner,
                  "taken in the fog: the picture's player is the one seen, the object's is the enemy")
  game.lookAt(op.x - 120, op.y - 40)
end

hover(390, "t1", function(c, op, at)
  scenario.expect(at ~= nil and op ~= nil and at.object == op.id, "the mouse over the post in the fog finds it")
  scenario.expect(c ~= nil and not ATTACK[c], "the tank's cursor over it is not an attack one (it looks neutral)")
end)

frames[400] = function()
  local x, y = postPoint()
  if x then
    ui.input.win32("leftDown", x, y)
  end
end
frames[404] = function()
  local x, y = postPoint()
  if x then
    ui.input.win32("leftUp", x + 1, y)
  end
end
frames[412] = function()
  local op = unit("op")
  local picked = false
  for _, id in ipairs(game.selection()) do
    picked = picked or (op and id == op.id)
  end
  scenario.log(string.format("after a left click on the post: %d selected%s", #game.selection(), picked and " (the post)" or ""))
  scenario.expect(op ~= nil and not picked, "a left click on the post in the fog does not select it")
end

hover(420, "g1", function(c)
  scenario.expect(c == "EnterFriendly", "the engineer's cursor over it is the one for a neutral building (going in)")
end)

frames[610] = function()
  local op = unit("op")
  scenario.log("the post after the map is revealed: " .. describe(op))
  scenario.expect(op ~= nil and op.shroud == "clear" and op.ghost == nil, "seen again: no picture")
  if op then
    game.lookAt(op.x - 120, op.y - 40)
  end
end

hover(620, "t1", function(c)
  scenario.expect(ATTACK[c] == true, "seen again: the tank's cursor over it is an attack one")
end)

return frames
