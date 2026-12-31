-- tests/game/v1look.lua -- CustomSageEngine (E243 12-13, the third cycle's group 2 no. 16 V1 "the look and the front end's small items":
-- diag/e243; the playtest 12-09 issues 43 and 1): as the scenario tools/ra3/scenarios/v1_look.txt sets it up (without graphics; read back
-- by game.object(id).createFx: 0 its drawable not updated yet, 1 nothing played, 2 its onCreate effects played):
--   (43) the time bomb's seed "s1" (AlliedTimeBombLvl1Seed: BaseTimeBombSeed's FX_TimeBombChrono), the Final Squadron's seed "s2"
--   (FX_JAP_FinalSquadron_FlareAudio), the vacuum implosion bomb's seed "s3" (FX_SOV_VacuumImploder_FlareAudio), the satellite sweep's
--   reveal object "s4" (FX_SurvGrid): 2 (CSE_RA3_CREATE_FX_OLD=1: 1); an engineer "en" (no onCreate event): 1;
--   (1) the skirmish's setup kept: game.saveSkirmish(setup, true) writes the tests' own file (the user's data folder,
--   RA3SkirmishTest.ini), game.skirmishSaved(true) reads it back as written (CSE_RA3_SKIRMISH_REMEMBER_OLD=1: false and nil).
-- With the switches =1 (o: tests/game/v1lookold.lua sets V1LOOK_OLD): every createFx 1; the setup not kept.

local OLD = rawget(_G, "V1LOOK_OLD") == true
local memo = {}

local function expect(ok, text)
  return scenario.expect(ok, text)
end

local function field(name, key)
  local id = scenario.unit(name)
  local o = id and game.object(id)
  return o and o[key]
end

local SEEDS = { "s1", "s2", "s3", "s4" }

local SETUP = {
  map = "map_mp_4_feasel2", money = 20000,
  slots = {
    { state = "player", faction = -1, color = 0, team = 1, position = 0, personality = "" },
    { state = "hard", faction = -1, color = 2, team = 2, position = 1, personality = "E243Test" },
    { state = "closed", faction = -1, color = -1, team = 0, position = -1, personality = "" },
  },
}

local function sameSlot(a, b)
  return a and b and a.state == b.state and a.faction == b.faction and a.color == b.color and a.team == b.team
    and a.position == b.position and a.personality == b.personality
end

local steps = {
  { "the objects are there", function()
      for _, n in ipairs({ "s1", "s2", "s3", "s4", "en" }) do
        if not scenario.unit(n) then
          memo.log = "no " .. n
          return false
        end
      end
      return true
    end, 30 },
  { "(43) the seeds' onCreate effects " .. (OLD and "not played (o)" or "played") .. ", the engineer's none", function()
      local row = {}
      for _, n in ipairs(SEEDS) do
        row[#row + 1] = n .. "=" .. tostring(field(n, "createFx"))
      end
      row[#row + 1] = "en=" .. tostring(field("en", "createFx"))
      memo.log = table.concat(row, " ")
      scenario.log("v1_look: createFx " .. memo.log)
      for _, n in ipairs(SEEDS) do
        if field(n, "createFx") ~= (OLD and 1 or 2) then
          return false
        end
      end
      return field("en", "createFx") == 1
    end, 30 },
  { "(1) the skirmish's setup " .. (OLD and "not kept (o)" or "kept and read back"), function()
      local wrote = game.saveSkirmish(SETUP, true)
      local back = game.skirmishSaved(true)
      memo.log = "wrote " .. tostring(wrote) .. " back " .. tostring(back and back.map)
      scenario.log("v1_look: skirmish " .. memo.log)
      if OLD then
        return wrote == false and back == nil
      end
      if wrote ~= true or type(back) ~= "table" or back.map ~= SETUP.map or back.money ~= SETUP.money then
        return false
      end
      for i, s in ipairs(SETUP.slots) do
        if not sameSlot(back.slots[i], s) then
          memo.log = memo.log .. " slot " .. i .. " differs"
          return false
        end
      end
      return true
    end, 30 },
}

local current, since = 1, 0
local EVERY = 3

local function step(t)
  local s = steps[current]
  if not s then
    return
  end
  since = since + EVERY
  local ok, done = pcall(s[2])
  if not ok then
    expect(false, s[1] .. ": " .. tostring(done))
    current, since, memo.log = current + 1, 0, nil
  elseif done then
    expect(true, s[1])
    current, since, memo.log = current + 1, 0, nil
  elseif since > s[3] then
    expect(false, s[1] .. " (not after " .. s[3] .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log = current + 1, 0, nil
  end
  if current > #steps and not memo.reported then
    memo.reported = true
    scenario.log("all steps done at frame " .. t)
  end
end

local frames = {}
for t = 3, 200 do
  frames[t] = function(f)
    if (f - 3) % EVERY == 0 then
      step(f)
    end
  end
end
return frames
