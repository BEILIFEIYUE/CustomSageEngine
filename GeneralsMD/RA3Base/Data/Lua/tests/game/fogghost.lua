-- tests/game/fogghost.lua -- CustomSageEngine (R11.4): what the player last saw in the fog, as the scenario
-- tools/ra3/scenarios/fogghost.txt sets it up (windowed): the map's observation post, in the fog and never seen, taken by
-- an enemy engineer at frame 10 or so; the map revealed at frame 700.
--   1. from the start the post is in the fog with a picture of it (game.object(id).ghost), neutral;
--   2. taken by the enemy, the picture is still the neutral one (the radar and the model as before);
--   3. the mouse over it picks it (through the picture: the drawable itself is not drawn);
--   4. seen again (the map revealed): no picture, it is the enemy's.
-- What it checks goes to scenario.expect.

local frames = {}

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function describe(o)
  if not o then
    return "gone"
  end
  return string.format("owner %s, %s, picture %s", tostring(o.owner), tostring(o.shroud),
    o.ghost and string.format("(neutral %s, colour %06X)", tostring(o.ghost.neutral), o.ghost.color) or "none")
end

frames[30] = function()
  local op = unit("op")
  scenario.log("the post at frame 30: " .. describe(op))
  scenario.expect(op ~= nil and op.shroud == "fogged" and op.ghost ~= nil and op.ghost.neutral,
                  "the post in the fog from the start: a picture of it, neutral")
end

frames[390] = function()
  local op = unit("op")
  scenario.log("the post at frame 390: " .. describe(op))
  scenario.expect(op ~= nil and op.shroud == "fogged" and op.ghost ~= nil and op.ghost.neutral,
                  "taken in the fog: still the neutral picture")
  if op then
    local x, y = game.toScreen(op.x, op.y, op.z + 20)
    local at = x and game.pick(x, y)
    scenario.log(string.format("the pick at the post (%s, %s): %s", tostring(x), tostring(y),
      at and at.object and game.object(at.object).template or "nothing"))
    scenario.expect(at ~= nil and at.object == op.id, "the mouse over the post in the fog picks it")
  end
end

frames[715] = function()
  local op = unit("op")
  scenario.log("the post after the map is revealed: " .. describe(op))
  scenario.expect(op ~= nil and op.shroud == "clear" and op.ghost == nil, "seen again: no picture")
end

return frames
