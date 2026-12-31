-- tests/game/aimcursor.lua -- CustomSageEngine (2026-10-29, the user's issue 2): the mouse cursor while a power is aimed: its
-- button's ValidTargetCursor over what it can be aimed at, its InvalidTargetCursor elsewhere (game.aimCursor,
-- RA3UIData::powerAimCursors). The engine's names of the cursors (game.cursor): Red Alert 3's TargetAbility is "Target",
-- Invalid (the stop sign) "GenericInvalid", Arrow "Arrow". With the window's mouse over no unit:
--   the Sickle's leap (a place; ButtonLeap: TargetAbility) -> Target;
--   Natasha's pilot snipe (an object, none under the mouse) -> GenericInvalid;
--   the Proton Collider (a place; its button: the default Arrow) -> Arrow;
--   nothing aimed -> game.aimCursor() is false again;
--   (the second batch, issue 2) the Cryocopter's shrink ray (its ability, game.abilities: an enemy or neutral object;
--   ButtonShrinkRay: TargetAbility), the game's mouse (apt.inject) over the enemy tank -> Target, over its own MCV ->
--   GenericInvalid (the scenario: build/v4/aimcursor.txt spawns cc, e1, m1).
--   (2026-10-30, test6) the shrink ray's ObjectFilter (NEEDS_OBJECT_FILTER: any vehicle, not aircraft) decides, as the
--   original's: over its own MCV -> Target too; over an enemy conscript (i1) -> GenericInvalid.
-- (The mouse over the interface would show the interface's pointer: the window may lie under the player's mouse.)

local aim = require("hud.aim")
local ui = require("ui")

local memo = {}

local function aimed(power, at, want)
  return function()
    if memo.started ~= power then
      aim.start(power, function() end, nil, nil, at)
      memo.started, memo.wait = power, 3
      return false
    end
    if memo.wait > 0 then
      memo.wait = memo.wait - 1
      return false
    end
    local c = game.cursor()
    memo.log = "the cursor " .. tostring(c)
    scenario.log(power .. ": " .. memo.log)
    return c == want
  end
end

-- the game's mouse over a unit of the scenario (its middle on the screen); true once it is there
local function hover(name)
  local o = game.object(scenario.unit(name))
  if not o then
    return false
  end
  local sx, sy = game.toScreen(o.x, o.y, o.z)
  if not sx then
    game.lookAt(o.x, o.y)
    return false
  end
  ui.input.game("move", sx, sy)
  return true
end

local function shrinkRay(name, want)
  return function()
    if memo.started ~= "shrink" then
      local a
      for _, x in ipairs(game.abilities(scenario.unit("cc"))) do
        if x.power and x.power:find("ShrinkRay") then
          a = x
        end
      end
      if not a then
        memo.log = "the Cryocopter has no shrink ray"
        return false
      end
      memo.log = "target " .. tostring(a.target) .. ", relations " .. tostring(a.relations)
      aim.start(a.power, function() end, nil, nil, a)
      memo.started = "shrink"
    end
    if memo.hovered ~= name then
      if hover(name) then
        memo.hovered, memo.wait = name, 4
      end
      return false
    end
    if memo.wait > 0 then
      memo.wait = memo.wait - 1
      return false
    end
    local c = game.cursor()
    memo.log = "the cursor " .. tostring(c) .. " over " .. name
    scenario.log("the shrink ray: " .. memo.log)
    return c == want
  end
end

local steps = {
  { "the Sickle's leap (a place): TargetAbility", aimed("RA3_SpecialPower_TriggerLeap", { target = "position" }, "Target"), 30 },
  { "Natasha's pilot snipe (an object, none under the mouse): Invalid", aimed("RA3_SpecialPower_PilotSnipe", { target = "object", relations = 1 }, "GenericInvalid"), 30 },
  { "the Proton Collider (a place): Arrow", aimed("RA3_SpecialPowerParticleCannon", nil, "Arrow"), 30 },
  { "aimed no more", function()
      aim.cancel()
      return game.aimCursor() == false
    end, 30 },
  { "the Cryocopter's shrink ray over the enemy tank: TargetAbility", shrinkRay("e1", "Target"), 60 },
  { "the shrink ray over its own MCV: TargetAbility (its filter: a vehicle)", shrinkRay("m1", "Target"), 60 },
  { "the shrink ray over an enemy conscript: Invalid (not a vehicle)", shrinkRay("i1", "GenericInvalid"), 60 },
  { "aimed no more (2)", function()
      aim.cancel()
      return game.aimCursor() == false
    end, 30 },
}

-- --- running them (as tests/game/aimfix.lua) ---------------------------------------------------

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
for t = 30, 600, EVERY do
  frames[t] = tick
end
return frames
