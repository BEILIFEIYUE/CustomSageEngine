-- tests/game/uiunpack.lua -- CustomSageEngine (E121 11-30, the interface package BTN-1; r43_result_A-cont 8-1, R43A-12): an Unpack /
-- AssembleStructure button places its building, as the scenario tools/ra3/scenarios/ui_unpack.txt sets it up (without
-- graphics): the tactical interface shown; the Allied MCV "mc" alone selected (the scenario), its ability clicked
-- (selection.useAbility): the build bar places its construction yard (bar.placing: the unit, the building); put down on the
-- start yard (game.canUnpack refuses: in the way): nothing sent, still placing, the MCV there 60 frames on; put down on the
-- grass by it (bar.putDownAt: game.snap's point and angle, then game.power with the angle): a yard stands on that point,
-- turned so (45 + 90 n degrees). The Soviet engineer "en" the same with its bunker (AssembleStructure): it stands within 20
-- of the point.

local ui = require("ui")
local bar = require("hud.commandbar")
local selection = require("hud.selection")

local me = game.localPlayer()
-- (without graphics the engine does not drive the interface: RA3UI::update comes with the display) the test does: a tick's
-- worth of milliseconds each tick (ui.update: the screens' onUpdate, the bar, the selection panel, the power bar)
local HEADLESS = game.launch and game.launch().headless

local memo = {}

local function expect(ok, text)
  return scenario.expect(ok, text)
end

-- 45 + 90 n degrees
local function quarter(a)
  local m = (a - 45) % 90
  return m < 0.05 or m > 89.95
end

local function sameAngle(a, b)
  return math.abs((a - b + 180) % 360 - 180) < 0.1
end

-- a place near the unit where its building may stand (game.snap, then game.canUnpack): the map's x, y before the snap
local function findSpot(id, name, angle)
  local o = game.object(id)
  for r = 200, 800, 50 do
    for a = 0, 345, 15 do
      local x = o.x + r * math.cos(math.rad(a))
      local y = o.y + r * math.sin(math.rad(a))
      local gx, gy, ga = game.snap(name, x, y, angle)
      if gx and game.canUnpack(id, name, gx, gy, ga) then
        return x, y
      end
    end
  end
end

-- the unit selected alone (the scenario's "select": the interface's selection), its ability the panel's (selection.ability:
-- kind, place)
local function selectAlone(name, kind)
  local id = scenario.unit(name)
  if not id then
    memo.log = "no " .. name
    return false
  end
  local a = selection.ability()
  memo.log = a and string.format("ability %s, kind %s, place %s", tostring(a.power), tostring(a.kind), tostring(a.place)) or "no ability shown"
  if a and a.kind == kind and a.place then
    memo.place, memo.power, memo.id = a.place, a.power, id
    scenario.log(string.format("ui_unpack: %s: %s", name, memo.log))
    return true
  end
  return false
end

local function clicked()
  if not memo.clicked then
    memo.clicked = true
    selection.useAbility()
  end
  local p = bar.placing()
  memo.log = p and string.format("placing %s for %s", tostring(p.name), tostring(p.unit)) or "not placing"
  if p and p.unit == memo.id and p.name == memo.place then
    memo.clicked = nil
    return true
  end
  return false
end

local function putDown()
  local x, y = findSpot(memo.id, memo.place, bar.placing().angle)
  if not x then
    memo.log = "no place found"
    return false
  end
  local ok, why, gx, gy, ga = bar.putDownAt(x, y)
  memo.log = string.format("put down %s (%s) at %.1f %.1f, %.2f degrees", tostring(ok), tostring(why), gx or -1, gy or -1, ga or -1)
  scenario.log("ui_unpack: " .. memo.log)
  memo.spot = { x = gx, y = gy, angle = ga, from = game.frame() }
  return ok == true and quarter(ga) and bar.placing() == nil
end

local function standsThere(within, angleToo)
  local s = memo.spot
  local list = game.objects { template = memo.place, owner = me, x = s.x, y = s.y, radius = within }
  local o = list[1] and game.object(list[1])
  memo.log = o and string.format("%s at %.1f %.1f, %.2f degrees", o.template, o.x, o.y, o.angle) or "none there yet"
  if o and (not angleToo or sameAngle(o.angle, s.angle)) then
    scenario.log("ui_unpack: stands: " .. memo.log)
    return true
  end
  return false
end

local steps = {
  { "the interface shown", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      return ui.screen("tacticalhud") ~= nil and scenario.unit("mc") ~= nil
    end, 300 },
  { "the MCV alone selected (the scenario's frame 40): its ability an Unpack placing a building", function()
      return selectAlone("mc", "Unpack")
    end, 300 },
  { "its ability clicked: the bar places the yard for it", clicked, 30 },
  { "put down on the start yard: refused (in the way), nothing sent", function()
      local cy = game.objects { template = memo.place, owner = me }
      local o = cy[1] and game.object(cy[1])
      if not o then
        memo.log = "no start yard"
        return false
      end
      local ok, why = bar.putDownAt(o.x, o.y)
      memo.log = string.format("put down %s (%s)", tostring(ok), tostring(why))
      scenario.log("ui_unpack: on the start yard: " .. memo.log)
      memo.from = game.frame()
      return not ok and bar.placing() ~= nil
    end, 9 },
  { "60 frames on: the MCV still there, still placing", function()
      return game.frame() - memo.from >= 60 and game.object(memo.id) ~= nil and bar.placing() ~= nil
    end, 90 },
  { "put down on the grass by it: on the grid, 45 + 90 n degrees", putDown, 9 },
  { "the yard stands on that point, turned so", function()
      return standsThere(1, true)
    end, 900 },
  { "the engineer alone selected (the scenario's frame 1500): its ability an AssembleStructure placing a building", function()
      return selectAlone("en", "AssembleStructure")
    end, 2000 },
  { "its ability clicked: the bar places the bunker for it", clicked, 30 },
  { "put down by it", putDown, 9 },
  { "the bunker stands within 20 of the point", function()
      return standsThere(20, false)
    end, 900 },
}

local current, since = 1, 0
local EVERY = 3

local function tick(t)
  if HEADLESS then
    ui.update(EVERY * 1000 / 15)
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
    expect(true, step[1])
    current, since, memo.log = current + 1, 0, nil
  elseif since > step[3] then
    expect(false, step[1] .. " (not after " .. step[3] .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log = current + 1, 0, nil
  end
  if current > #steps and not memo.reported then
    memo.reported = true
    scenario.log("all steps done at frame " .. t)
    scenario.quit()
  end
end

local frames = {}
for t = 30, 2970, EVERY do
  frames[t] = tick
end
return frames
