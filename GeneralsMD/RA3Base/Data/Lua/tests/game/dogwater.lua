-- tests/game/dogwater.lua -- CustomSageEngine (R10.14): the attack dog into the water and back (the user's issue 17), as the
-- scenario tools/ra3/scenarios/dogwater.txt sets it up: at frame 20 it is sent to the water nearest it (a place with
-- water all around it), at frame 700 back to where it stood. The scenario checks OVER_WATER on the way.

local frames = {}
local home, sea = nil, nil

local function wet(x, y)
  local _, water = game.ground(x, y)
  return water ~= nil
end

-- the water nearest a place: water there and 60 around it
local function nearestWater(x0, y0)
  for r = 80, 900, 40 do
    for a = 0, 350, 10 do
      local x, y = x0 + r * math.cos(math.rad(a)), y0 + r * math.sin(math.rad(a))
      if wet(x, y) and wet(x + 60, y) and wet(x - 60, y) and wet(x, y + 60) and wet(x, y - 60) then
        return x, y
      end
    end
  end
  return nil
end

local function send(x, y, what)
  local id = scenario.unit("dg")
  if not id then
    scenario.expect(false, "no dog")
    return
  end
  game.select({ id })
  local ok, why = game.move(x, y)
  scenario.log(string.format("the dog sent %s: %.0f, %.0f (%s)", what, x, y, ok and "ordered" or tostring(why)))
end

frames[20] = function()
  local d = game.object(scenario.unit("dg"))
  home = { x = d.x, y = d.y }
  sea = nil
  local x, y = nearestWater(d.x, d.y)
  if not x then
    scenario.expect(false, "no water near the dog")
    return
  end
  sea = { x = x, y = y }
  send(x, y, "into the water")
end

frames[700] = function()
  if home then
    send(home.x, home.y, "back to land")
  end
end

return frames
