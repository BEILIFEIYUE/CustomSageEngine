-- tests/game/lookguardian.lua -- CustomSageEngine (R10.16, the user's issue 20): the Guardian tanks of
-- tools/ra3/scenarios/lookguardian.txt as they fire: the weapon each uses and its turret's angle to the hull, against
-- the angle to its target (the turret turned to it, the hull not); and whether g1's turret is turned to h1 while it
-- paints it.

local frames = {}

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function describe(name, target)
  local o, t = unit(name), unit(target)
  if not (o and t) then
    return name .. ": gone"
  end
  local want = math.deg(math.atan(t.y - o.y, t.x - o.x)) - o.angle
  want = (want + 540) % 360 - 180
  return string.format("%s: weapon %s (slot %s), turret %s, to its target %.0f", name, tostring(o.weapon),
    tostring(o.weaponSlot), o.turretAngle and string.format("%.0f", o.turretAngle) or "none", want), o, want
end

for f = 40, 160, 4 do
  frames[f] = function()
    local h2 = unit("h2")
    scenario.log(describe("g2", "h2") .. string.format(", h2 health %.0f", h2 and h2.health or -1))
  end
end

frames[90] = function()
  local text, o, want = describe("g1", "h1")
  scenario.log(text)
  local off = o and o.turretAngle and math.abs((o.turretAngle - want + 540) % 360 - 180)
  scenario.expect(off ~= nil and off < 25, "painting, the Guardian's turret is turned to its target")
end

return frames
