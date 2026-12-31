-- tests/game/uilook4.lua -- CustomSageEngine (E231 12-12, the third round's UI-4 "outlines, the selection flash, health bars": diag/e231; the
-- playtest 12-09 issues 3, 4, 36, 10): as the scenario tools/ra3/scenarios/ui_look4.txt sets it up (without graphics; what the drawing
-- takes, read back by game.object(id): healthBar, hoverWhite, flash, ore):
--   (3) hovered with no order's cursor: white for one's own yard (as before), the neutral hotel "h1", oil derrick "od", the map's
--   observation post "tp" (never seen: in the fog), the ore node "ne" (Q3) and the enemy's power plant "ep" (test29-1-p40: an enemy's
--   vehicle white too, what can be attacked red: r52_result_C, R52-52; not so with CSE_RA3_HOVER_ENEMY_OLD=1);
--   (36) the health bars' HealthBarTemplate Lengths: the yard and the prospector's outpost "op" the same (both structures: Q36-1), the
--   engineer's shorter than the miner's, the miner's shorter than the yard's, the MCV's longer than the miner's;
--   (4) the hotel selected by the scenario (its "select h1" line at 600): its flash at its peak 0.5 (52E80B, 52E8BA, E2: the
--   colour times 1 + SelectionFlashSaturationFactor = 1.5, on the screen 1.5 ^ (1 / 2.2) = 1.2: the 21 to 24 % of Q4) within a few frames,
--   gone again within 12 (Q4: about 0.13 s at the peak, 0.13 s back; the frames logged);
--   (10) the Allied miner "m2" loading at the ore node "ne": the ore left goes down in many small steps (250 / 30 = 8 a frame), not at
--   once by 250 at the delivery's end; then 250 less than it started.
-- With the switches =1 (o: tests/game/uilook4old.lua sets UILOOK4_OLD): only one's own yard white; every healthBar 0 (the old
-- widths); no flash; the ore left down by 250 at once.

local OLD = rawget(_G, "UILOOK4_OLD") == true
local memo = { flash = {}, ore = {} }

local function expect(ok, text)
  return scenario.expect(ok, text)
end

local function obj(name)
  local id = scenario.unit(name)
  return id and game.object(id), id
end

local function field(name, key)
  local o = obj(name)
  return o and o[key]
end

local function hoverRow()
  local t = {}
  for _, n in ipairs({ "cy", "h1", "od", "tp", "ne", "ep" }) do
    t[#t + 1] = n .. "=" .. tostring(field(n, "hoverWhite"))
  end
  return table.concat(t, " ")
end

local SELECT_AT = 600

local steps = {
  { "the units are there", function()
      for _, n in ipairs({ "cy", "op", "en", "mcv", "h1", "od", "tp", "ne", "ep" }) do
        if not scenario.unit(n) then
          memo.log = "no " .. n
          return false
        end
      end
      return scenario.unit("m2") ~= nil
    end, 120 },
  { "(3) hovered: one's own, the neutral ones and the enemy's white" .. (OLD and " (o: one's own only)" or ""), function()
      memo.log = hoverRow()
      scenario.log("ui_look4: hover " .. memo.log)
      local own, enemy = field("cy", "hoverWhite"), field("ep", "hoverWhite")
      local neutral = { field("h1", "hoverWhite"), field("od", "hoverWhite"), field("tp", "hoverWhite"), field("ne", "hoverWhite") }
      if own ~= true or enemy ~= (not OLD) then
        return false
      end
      for _, v in ipairs(neutral) do
        if v ~= (not OLD) then
          return false
        end
      end
      return true
    end, 30 },
  { "(36) the health bars' lengths: the outpost as the yard, engineer < miner < yard, MCV > miner" .. (OLD and " (o: all 0)" or ""), function()
      local cy, op, en, m2, mcv = field("cy", "healthBar"), field("op", "healthBar"), field("en", "healthBar"), field("m2", "healthBar"),
        field("mcv", "healthBar")
      memo.log = string.format("yard %s, outpost %s, engineer %s, miner %s, MCV %s", tostring(cy), tostring(op), tostring(en), tostring(m2),
        tostring(mcv))
      scenario.log("ui_look4: health bars " .. memo.log)
      if OLD then
        return cy == 0 and op == 0 and en == 0 and m2 == 0 and mcv == 0
      end
      return (cy or 0) > 0 and op == cy and (en or 0) > 0 and en < m2 and m2 < cy and mcv > m2
    end, 30 },
  { "(4) the hotel selected: its flash at its peak, then gone" .. (OLD and " (o: none)" or ""), function()
      if game.frame() < SELECT_AT + 24 then
        return false
      end
      local peak, at, last, list = 0, 0, nil, {}
      for t = SELECT_AT - 2, SELECT_AT + 22 do
        local v = memo.flash[t]
        if v then
          list[#list + 1] = string.format("%d:%.3f", t - SELECT_AT, v)
          if v > 0.49 then
            at = at + 1
          end
          if v > peak then
            peak = v
          end
          if v > 0 then
            last = t - SELECT_AT
          end
        end
      end
      memo.log = string.format("peak %.3f, %d frames at it, the last lit %s; %s", peak, at, tostring(last), table.concat(list, " "))
      scenario.log("ui_look4: flash " .. memo.log)
      if OLD then
        return peak == 0
      end
      return math.abs(peak - 0.5) < 0.01 and at >= 1 and at <= 6 and last ~= nil and last <= 12
    end, 700 },   -- (it waits for frame SELECT_AT + 24)
  { "(10) the ore node's ore left down step by step while the miner loads, then 250 less" .. (OLD and " (o: 250 at once)" or ""), function()
      local o = obj("ne")
      local first = memo.ore.first
      if not first or not o or not o.ore or o.ore.left > first - 250 then
        memo.log = "ore " .. tostring(o and o.ore and o.ore.left) .. " of " .. tostring(first)
        return false
      end
      local drops, big = 0, 0
      for _, d in ipairs(memo.ore.drops) do
        drops = drops + 1
        if d > 30 then
          big = big + 1
        end
      end
      -- (e231sk1: by the time this step runs the miner has made more trips; the first trip's drops and its end are what count)
      memo.log = string.format("from %d to %d (now %d): %d drops, %d over 30; %s", first, memo.ore.last, o.ore.left, drops, big, table.concat(memo.ore.drops, " ", 1,
        math.min(#memo.ore.drops, 40)))
      scenario.log("ui_look4: ore " .. memo.log)
      if OLD then
        return drops == 1 and big == 1 and memo.ore.last == first - 250
      end
      return drops >= 10 and big == 0 and memo.ore.last == first - 250
    end, 1500 },
}

-- each frame: the hotel's flash round its selection, the ore node's ore left
local function sample(t)
  if t >= SELECT_AT - 2 and t <= SELECT_AT + 22 then
    memo.flash[t] = field("h1", "flash") or -1
  end
  local o = obj("ne")
  local left = o and o.ore and o.ore.left
  if left then
    if not memo.ore.first then
      memo.ore.first, memo.ore.last, memo.ore.drops = left, left, {}
    elseif left < memo.ore.last and memo.ore.last > memo.ore.first - 250 then
      memo.ore.drops[#memo.ore.drops + 1] = memo.ore.last - left
      memo.ore.last = left
    end
  end
end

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
for t = 30, 2370 do
  frames[t] = function(f)
    sample(f)
    if (f - 30) % EVERY == 0 then
      step(f)
    end
  end
end
return frames
