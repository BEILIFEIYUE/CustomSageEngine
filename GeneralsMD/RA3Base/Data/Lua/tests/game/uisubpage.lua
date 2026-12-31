-- tests/game/uisubpage.lua -- CustomSageEngine (E121 11-30, the interface package; r41_result_C-cont2 package D, R41C-3): the build
-- bar's sub-pages in the order their producers were registered, as the scenario tools/ra3/scenarios/ui_subpage.txt sets it up
-- (without graphics): the start yard "cy" and a second yard "cy2" (made after it: a higher number) on the main page, cy first;
-- the scenario packs cy (its MCV); 300 frames on the MCV unpacks where it stands (game.power, as the interface sends it): the
-- new yard (the highest object number) comes back first, where cy was (the original's ProductionUpdateInfo); by the object
-- numbers, as before, it would be last.

local ui = require("ui")
local bar = require("hud.commandbar")

local me = game.localPlayer()
-- (without graphics the engine does not drive the interface: RA3UI::update comes with the display) the test does: a tick's
-- worth of milliseconds each tick (ui.update: the screens' onUpdate, the bar, the selection panel, the power bar)
local HEADLESS = game.launch and game.launch().headless

local memo = {}

local function expect(ok, text)
  return scenario.expect(ok, text)
end

local function show(list)
  local out = {}
  for _, id in ipairs(list) do
    out[#out + 1] = tostring(id)
  end
  return table.concat(out, " ")
end

local steps = {
  { "the interface shown; the main page: cy, then cy2", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      memo.cy, memo.cy2 = scenario.unit("cy"), scenario.unit("cy2")
      local p = bar.producers(1)
      memo.log = "page 1: " .. show(p)
      return memo.cy ~= nil and memo.cy2 ~= nil and #p == 2 and p[1] == memo.cy and p[2] == memo.cy2
    end, 300 },
  { "cy packed: its MCV mine, the page cy2 alone", function()
      local mcv = game.objects { template = "AlliedMCV", owner = me }
      memo.mcv = mcv[1]
      local p = bar.producers(1)
      memo.log = "page 1: " .. show(p) .. ", MCV " .. tostring(memo.mcv)
      if memo.mcv and game.object(memo.cy) == nil and #p == 1 and p[1] == memo.cy2 then
        memo.packed = game.frame()
        return true
      end
      return false
    end, 600 },
  { "300 frames on: the MCV told to unpack where it stands", function()
      if game.frame() - memo.packed < 300 then
        return false
      end
      local o = game.object(memo.mcv)
      local t = game.template("AlliedConstructionYard")
      local gx, gy, ga = game.snap("AlliedConstructionYard", o.x, o.y, t and t.placementAngle or 0)
      local ok, why = game.power(memo.mcv, "RA3_SpecialPower_UnpackReplaceSelf", gx, gy, ga)
      memo.log = string.format("unpack at %.0f %.0f: %s (%s)", gx, gy, tostring(ok), tostring(why))
      scenario.log("ui_subpage: " .. memo.log)
      return ok == true
    end, 330 },
  { "the new yard first on the page again (cy's number), cy2 second", function()
      local p = bar.producers(1)
      memo.log = "page 1: " .. show(p)
      if #p == 2 and p[1] ~= memo.cy2 and p[2] == memo.cy2 and p[1] > memo.cy2 then
        scenario.log("ui_subpage: " .. memo.log .. " (by the object numbers: " .. memo.cy2 .. " " .. p[1] .. ")")
        return true
      end
      return false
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
