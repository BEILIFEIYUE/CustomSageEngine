-- tests/game/uipowers.lua -- CustomSageEngine (E121 11-30, the interface package BTN-3 / BTN-2; r43_result_A-cont 8-2 / 8-3, R43A-13 /
-- R43A-14): the power bar (hud/powers.lua) aims by the power's TargetType and picks the Surveillance Sweep's two points, as the
-- scenario tools/ra3/scenarios/ui_powers.txt sets it up (without graphics; the picks given by aim.at as the clicks would give
-- them):
--   the Chrono Swap (two steps, both OBJECT): a pick on the ground sends nothing (still aimed, the first step); the Guardian
--   tank "s1" (game.powerTakes: yes) sends the first step at it; the ground again nothing; the Peacekeeper "s2" the second:
--   the scenario sees the two change places;
--   the Surveillance Sweep (TargetCount 2): the first pick sends nothing (still aimed, its marker drawn), the second one
--   command with both points (the scenario: the sweep used, its revealer on the map).

local ui = require("ui")
local aim = require("hud.aim")
local powers = require("hud.powers")

-- (without graphics the engine does not drive the interface: RA3UI::update comes with the display) the test does: a tick's
-- worth of milliseconds each tick (ui.update: the screens' onUpdate, the bar, the selection panel, the power bar)
local HEADLESS = game.launch and game.launch().headless

local memo = {}

local function expect(ok, text)
  return scenario.expect(ok, text)
end

local function entry(name)
  for _, p in ipairs(powers.list()) do
    if p.name == name then
      return p
    end
  end
end

local function at(name)
  local id = scenario.unit(name)
  local o = id and game.object(id)
  return o and { x = o.x, y = o.y, object = id }
end

local function anchor(dx, dy)
  local id = scenario.unit("s1")
  local o = game.object(id)
  return o.x + dx, o.y + dy
end

local steps = {
  { "the interface shown, the swap and the sweep on the bar", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      local swap, sweep = entry("RA3_SpecialPowerChronoSwapTeleport"), entry("RA3_SpecialPowerSatelliteSweep")
      memo.log = string.format("%d powers on the bar; swap %s, sweep %s", #powers.list(), tostring(swap ~= nil), tostring(sweep ~= nil))
      if swap and sweep and (swap.ready or 0) >= 1 and (sweep.ready or 0) >= 1 then
        scenario.log(string.format("ui_powers: swap targets %s, types %s %s; sweep targets %s, type %s", tostring(swap.button.targets),
          tostring(swap.button.stepTypes and swap.button.stepTypes[1]), tostring(swap.button.stepTypes and swap.button.stepTypes[2]),
          tostring(sweep.button.targets), tostring(sweep.button.targetType)))
        return true
      end
      return false
    end, 600 },
  { "the swap aimed; the ground picked: nothing sent, still its first step", function()
      powers.use(entry("RA3_SpecialPowerChronoSwapTeleport"))
      local x, y = anchor(150, -150)
      aim.at(x, y, { x = x, y = y })
      memo.log = "aiming " .. tostring(powers.aiming())
      return powers.aiming() == "RA3_SpecialPowerChronoSwapTeleport" and game.powerTakes("RA3_SpecialPowerChronoSwapSelect", scenario.unit("s1")) == true
    end, 9 },
  { "the tank picked: its first step sent at it, the second aimed", function()
      local t = at("s1")
      aim.at(t.x, t.y, t)
      memo.log = "aiming " .. tostring(powers.aiming())
      return powers.aiming() == "RA3_SpecialPowerChronoSwapTeleport"
    end, 9 },
  { "the ground again: nothing sent, still aimed", function()
      local x, y = anchor(150, -150)
      aim.at(x, y, { x = x, y = y })
      return powers.aiming() == "RA3_SpecialPowerChronoSwapTeleport"
    end, 9 },
  { "the Peacekeeper picked: the second step sent, the aim over", function()
      local t = at("s2")
      aim.at(t.x, t.y, t)
      scenario.log("ui_powers: the swap sent at frame " .. game.frame())
      return powers.aiming() == nil
    end, 9 },
  { "the sweep aimed; its first point: nothing sent, still aimed", function()
      powers.use(entry("RA3_SpecialPowerSatelliteSweep"))
      local x, y = anchor(-600, 600)
      memo.p1 = { x = x, y = y }
      aim.at(x, y, { x = x, y = y })
      memo.log = "aiming " .. tostring(powers.aiming())
      return powers.aiming() == "RA3_SpecialPowerSatelliteSweep"
    end, 9 },
  { "its second point: one command, the aim over", function()
      local x, y = anchor(900, -300)
      aim.at(x, y, { x = x, y = y })
      scenario.log(string.format("ui_powers: the sweep sent at frame %d: %.0f %.0f to %.0f %.0f", game.frame(), memo.p1.x, memo.p1.y, x, y))
      return powers.aiming() == nil
    end, 9 },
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
  end
end

local frames = {}
for t = 30, 2970, EVERY do
  frames[t] = tick
end
return frames
