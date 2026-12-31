-- tests/game/evacuate.lua -- CustomSageEngine (R11.1): a transport's evacuate button and its name (the user's issue 30), as the
-- scenario tools/ra3/scenarios/evacuate.txt sets it up (windowed): the war factory's Riptide ACV
-- (AlliedAntiInfantryVehicle_Ground) on land with two peacekeepers in it, selected with the real mouse.
--   its panel's name is its DisplayName's text (Name:AlliedAntiInfantryVehicle), not MISSING;
--   its panel's ability is its evacuate (EVACUATE), usable while it carries someone;
--   the button clicked (the interface's mouse): they get out; then it is not usable.

local ui = require("ui")
local selection = require("hud.selection")

local memo = {}

local function center(obj)
  local x0, y0, x1, y1 = obj:bounds()
  return math.floor((x0 + x1) / 2), math.floor((y0 + y1) / 2)
end

local steps = {
  { "the interface is shown, the Riptide carries two", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      memo.rt = scenario.unit("rt")
      local o = memo.rt and game.object(memo.rt)
      memo.log = o and ("contained " .. tostring(o.contained)) or "no Riptide"
      return ui.screen("tacticalhud") ~= nil and o ~= nil and o.contained == 2
    end, 400 },
  { "selected with the mouse (a left click on it, ui.input.win32: the game's own selection, for its orders)", function()
      local o = game.object(memo.rt)
      if not memo.looked then
        game.lookAt(o.x, o.y)
        memo.looked, memo.wait = true, 6
        return false
      end
      if memo.wait > 0 then
        memo.wait = memo.wait - 1
        if memo.wait == 3 then
          memo.x, memo.y = game.toScreen(o.x, o.y, o.z + 10)
          ui.input.win32("move", memo.x, memo.y)
          ui.input.win32("leftDown", memo.x, memo.y)
        elseif memo.wait == 1 then
          ui.input.win32("move", memo.x, memo.y)
          ui.input.win32("leftUp", memo.x, memo.y)
        end
        return false
      end
      local sel = game.selection()
      memo.log = #sel .. " selected"
      return #sel == 1 and sel[1] == memo.rt
    end, 120 },
  { "selected: its name has text (not MISSING)", function()
      local name = selection.name()
      memo.log = tostring(name) .. "; selected " .. #game.selection()
      return name ~= nil and name ~= "" and not name:find("MISSING")
    end, 120 },
  { "its ability is the evacuate, usable", function()
      local a = selection.ability()
      memo.log = a and (tostring(a.type) .. " ready " .. tostring(a.ready)) or "none"
      return a ~= nil and a.type == "EVACUATE" and (a.ready or 0) >= 1 and selection.abilityButton() ~= nil
    end, 60 },
  { "the button clicked: they get out", function()
      if not memo.clicked then
        local b = selection.abilityButton()
        local x, y = center(b)
        ui.input.move(x, y)
        ui.input.click(x, y)
        memo.clicked = true
        return false
      end
      local o = game.object(memo.rt)
      memo.log = o and ("contained " .. tostring(o.contained)) or "no Riptide"
      return o ~= nil and o.contained == 0
    end, 200 },
  { "empty: the button is not usable", function()
      local a = selection.ability()
      memo.log = a and (tostring(a.type) .. " ready " .. tostring(a.ready)) or "none"
      return a ~= nil and a.type == "EVACUATE" and (a.ready or 0) < 1
    end, 60 },
}

-- --- running them (as tests/game/refinery.lua) ---------------------------------------------------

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
    scenario.expect(false, step[1] .. ": " .. tostring(done))
    current, since, memo.log = current + 1, 0, nil
  elseif done then
    scenario.expect(true, step[1])
    current, since, memo.log = current + 1, 0, nil
  elseif since > step[3] then
    scenario.expect(false, step[1] .. " (not after " .. step[3] .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log = current + 1, 0, nil
  end
  if current > #steps and not memo.reported then
    memo.reported = true
    scenario.log("all steps done at frame " .. t)
  end
end

local frames = {}
for t = 30, 870, EVERY do
  frames[t] = tick
end
return frames
