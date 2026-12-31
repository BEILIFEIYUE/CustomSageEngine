-- tests/game/water.lua -- CustomSageEngine (R7.8 (2)): buildings on water, as the scenario tools/ra3/scenarios/onwater.txt sets
-- it up (map_mp_2_feasel1: the Allies' start is on the sea by the shore):
--   the construction yard at the start, on the sea: it floats (OVER_WATER, over the sea bed, 5 over the sea: its StructureUnpackUpdate's
--   OffsetHeightAboveWater, 0x7411C0, and the original's test19; with CSE_RA3_WATER_BUILDING_HEIGHT_OLD=1 at the sea's height);
--   by it, a place on the sea where a power plant may go (BaseStructure: CAN_BUILD_ON_WATER, CAN_BUILD_ON_DEEP_WATER)
--   and a naval yard too (CAN_NOT_BUILD_ON_LAND), a war factory not (no water kinds);
--   a place on land where a war factory may go and a naval yard not;
--   the yard builds a power plant, put down on the sea: it floats there too, while it unpacks and once it is built.
-- The log says when it is put down ("water: ... at frame N").

local NAVAL, FACTORY, PLANT = "AlliedNavalYard", "AlliedWarFactory", "AlliedPowerPlant"

local me = game.localPlayer()
local cy = nil
local memo = {}

local function expect(ok, text)
  return scenario.expect(ok, text)
end

local function can(name, x, y)
  return game.canPlace(cy, name, x, y, 0) == true
end

-- around the yard, the first place where test(x, y) holds
local function around(test, rmin, rmax)
  local o = game.object(cy)
  for r = rmin, rmax, 40 do
    for a = 0, 350, 10 do
      local x = o.x + r * math.cos(math.rad(a))
      local y = o.y + r * math.sin(math.rad(a))
      if test(x, y) then
        return x, y
      end
    end
  end
end

local function swNew(name)
  return not game.ruleSwitch or game.ruleSwitch(name)
end

-- floating: on water, above the ground there, 5 over the sea (test19, E3; 0x7411C0) and nothing else; with CSE_RA3_WATER_BUILDING_HEIGHT_OLD=1
-- right on it and nothing else
local function floats(o)
  local ground, water = game.ground(o.x, o.y)
  memo.log = string.format("%s at %.0f,%.0f z %.1f, ground %.1f, sea %s, onWater %s", o.template, o.x, o.y, o.z, ground,
                           water and string.format("%.1f", water) or "-", tostring(o.onWater))
  return water ~= nil and o.onWater and math.abs(o.z - water - (swNew("CSE_RA3_WATER_BUILDING_HEIGHT_OLD") and 5 or 0)) < 0.5 and
    water > ground
end

local function entry()
  for _, q in ipairs(game.construction(cy) or {}) do
    if q.name == PLANT then
      return q
    end
  end
end

local function plant()
  for _, id in ipairs(game.objects { owner = me, template = PLANT }) do
    return game.object(id)
  end
end

local steps = {
  { "the construction yard at the start floats on the sea: OVER_WATER, at the sea's height", function()
      cy = scenario.unit("cy")
      local o = cy and game.object(cy)
      return o ~= nil and floats(o)
    end, 90 },
  { "a place on the sea: a power plant and a naval yard may go there, a war factory not", function()
      local x, y = around(function(x, y)
        local _, water = game.ground(x, y)
        return water ~= nil and can(PLANT, x, y) and can(NAVAL, x, y)		-- (the naval yard is the larger one)
      end, 260, 700)
      if not x then
        memo.log = "no place on the sea for a power plant"
        return false
      end
      memo.sea = { x = x, y = y }
      memo.log = string.format("at %.0f,%.0f: naval yard %s, war factory %s", x, y, tostring(can(NAVAL, x, y)),
                               tostring(can(FACTORY, x, y)))
      return can(NAVAL, x, y) and not can(FACTORY, x, y)
    end, 30 },
  { "a place on land: a war factory may go there, a naval yard not", function()
      local x, y = around(function(x, y)
        local _, water = game.ground(x, y)
        return water == nil and can(FACTORY, x, y)
      end, 260, 900)
      if not x then
        memo.log = "no place on land for a war factory"
        return false
      end
      memo.log = string.format("at %.0f,%.0f", x, y)
      return not can(NAVAL, x, y)
    end, 30 },
  { "the yard builds a power plant; put down on the sea, it floats there while it unpacks", function()
      local p = plant()
      if p then
        return floats(p)
      end
      local e = entry()
      if not e then
        game.build(cy, PLANT)
      elseif e.ready and not memo.placed then
        memo.placed = game.frame()
        scenario.log(string.format("water: the power plant put down at %.0f,%.0f at frame %d", memo.sea.x, memo.sea.y,
                                   memo.placed))
        game.place(cy, PLANT, memo.sea.x, memo.sea.y, 0)
      end
      return false
    end, 1500 },
  { "built, it still floats", function()
      local p = plant()
      if not (p and not p.underConstruction) then
        return false
      end
      if not memo.built then
        memo.built = game.frame()
        scenario.log("water: the power plant built at frame " .. memo.built)
      end
      -- (a while after: what is built is no longer held up by its unpacking)
      return floats(p) and game.frame() - memo.built >= 60
    end, 900 },
}

local current, since = 1, 0
local EVERY = 3

local function tick(t)
  if memo.quitAt and t >= memo.quitAt then
    memo.quitAt = nil
    scenario.quit()
  end
  local step = steps[current]
  if not step then
    return
  end
  since = since + EVERY
  local ok, done = pcall(step[2])
  if not ok then
    expect(false, step[1] .. ": " .. tostring(done))
    current, since, memo.log = current + 1, 0, nil
  elseif done then
    expect(true, step[1] .. (memo.log and (" (" .. memo.log .. ")") or ""))
    current, since, memo.log = current + 1, 0, nil
  elseif since > step[3] then
    expect(false, step[1] .. " (not after " .. step[3] .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log = current + 1, 0, nil
  end
  if current > #steps and not memo.reported then
    memo.reported = true
    scenario.log("all steps done at frame " .. t)
    memo.quitAt = t + 150
  end
end

local frames = {}
for t = 30, 3570, EVERY do
  frames[t] = tick
end
return frames
