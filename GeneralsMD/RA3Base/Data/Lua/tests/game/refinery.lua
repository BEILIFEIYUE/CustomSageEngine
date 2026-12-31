-- tests/game/refinery.lua -- CustomSageEngine (R10.11): a refinery's ore collector, as the scenario
-- tools/ra3/scenarios/refinery.txt sets it up (windowed): the local player's refinery, war factory and power plant.
--   the build bar's vehicles page has the war factory as a producer, not the refinery (KindOf REFINERY: the original
--   makes its ore collector from its own panel only);
--   the refinery selected (by the scenario): its panel's ability is the unit it makes (UNIT_BUILD), usable;
--   one ordered: the ability's button shows how far it is (its progress), the refinery still on no page of the bar;
--   it comes out (the local player has one more ore collector).

local ui = require("ui")
local bar = require("hud.commandbar")
local selection = require("hud.selection")

local me = game.localPlayer()
local memo = {}

local function expect(ok, text)
  return scenario.expect(ok, text)
end

local VEHICLES = 4

local function onPages(id)
  for k = 1, 6 do
    for _, p in ipairs(bar.producers(k)) do
      if p == id then
        return k
      end
    end
  end
  return nil
end

local function count(template)
  local n = 0
  for _, id in ipairs(game.objects { owner = me }) do
    local o = game.object(id)
    if o and o.template == template then
      n = n + 1
    end
  end
  return n
end

local steps = {
  { "the interface is shown", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      memo.rf, memo.wf = scenario.unit("rf"), scenario.unit("wf")
      return ui.screen("tacticalhud") ~= nil and memo.rf ~= nil and memo.wf ~= nil
    end, 300 },
  { "the refinery is a refinery (KindOf REFINERY), the war factory not", function()
      local r, w = game.object(memo.rf), game.object(memo.wf)
      return r and r.refinery == true and w and not w.refinery
    end, 10 },
  { "the vehicles page: the war factory, not the refinery", function()
      local list = bar.producers(VEHICLES)
      memo.log = #list .. " producers; the refinery on page " .. tostring(onPages(memo.rf))
      local wf = false
      for _, id in ipairs(list) do
        wf = wf or id == memo.wf
      end
      return wf and onPages(memo.rf) == nil
    end, 120 },
  { "the refinery selected: its panel's ability is its ore collector (UNIT_BUILD), usable", function()
      local a = selection.ability()    -- (the scenario selects it: 60: select rf)
      memo.log = (a and (tostring(a.type) .. " " .. tostring(a.object) .. " ready " .. tostring(a.ready)) or "none") ..
                 "; selected " .. #game.selection() .. ", panel " .. tostring(selection.state())
      if a and a.type == "UNIT_BUILD" and (a.ready or 0) >= 1 then
        memo.collector = a.object
        memo.before = count(a.object)
        return true
      end
      return false
    end, 60 },
  { "one ordered: the button shows its progress; the refinery still on no page", function()
      if not memo.ordered then
        memo.ordered = true
        game.produce(memo.rf, memo.collector)
        return false
      end
      local a = selection.ability()
      local timer = selection.abilityButton() and selection.abilityButton():child("timerOverlay0")
      memo.log = a and ("progress " .. tostring(a.progress) .. ", timer " .. tostring(timer and timer.visible)) or "none"
      return a and a.progress ~= nil and timer ~= nil and timer.visible and onPages(memo.rf) == nil
    end, 120 },
  { "it comes out: one more ore collector", function()
      memo.log = count(memo.collector) .. " (were " .. tostring(memo.before) .. ")"
      return count(memo.collector) > memo.before
    end, 1500 },
}

-- --- running them --------------------------------------------------------------------------------

local current, since = 1, 0
local EVERY = 3

local function tick(t)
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
for t = 30, 2370, EVERY do
  frames[t] = tick
end
return frames
