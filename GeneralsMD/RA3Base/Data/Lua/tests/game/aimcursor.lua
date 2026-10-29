-- tests/game/aimcursor.lua -- OpenCNC (2026-10-29, the user's issue 2): the mouse cursor while a power is aimed: its
-- button's ValidTargetCursor over what it can be aimed at, its InvalidTargetCursor elsewhere (game.aimCursor,
-- RA3UIData::powerAimCursors). The engine's names of the cursors (game.cursor): Red Alert 3's TargetAbility is "Target",
-- Invalid (the stop sign) "GenericInvalid", Arrow "Arrow". With the window's mouse over no unit:
--   the Sickle's leap (a place; ButtonLeap: TargetAbility) -> Target;
--   Natasha's pilot snipe (an object, none under the mouse) -> GenericInvalid;
--   the Proton Collider (a place; its button: the default Arrow) -> Arrow;
--   nothing aimed -> game.aimCursor() is false again.
-- (The mouse over the interface would show the interface's pointer: the window may lie under the player's mouse.)

local aim = require("hud.aim")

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

local steps = {
  { "the Sickle's leap (a place): TargetAbility", aimed("RA3_SpecialPower_TriggerLeap", { target = "position" }, "Target"), 30 },
  { "Natasha's pilot snipe (an object, none under the mouse): Invalid", aimed("RA3_SpecialPower_PilotSnipe", { target = "object", relations = 1 }, "GenericInvalid"), 30 },
  { "the Proton Collider (a place): Arrow", aimed("RA3_SpecialPowerParticleCannon", nil, "Arrow"), 30 },
  { "aimed no more", function()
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
