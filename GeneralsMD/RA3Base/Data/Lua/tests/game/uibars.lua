-- tests/game/uibars.lua -- CustomSageEngine (E182 12-07, the interface package no. 6: claude_docs/pkg_ui_1206.md; R47D-8 / -10 / -11): the
-- rows Red Alert 3 draws under a health bar (game.object(id).bars: RA3UIData::overheadRows, what Drawable.cpp draws), as the
-- scenario tools/ra3/scenarios/ui_bars.txt sets them up (r47_result_D-cont 1, E2):
--   the yard building a power plant: two production rows, MAIN_STRUCTURE under way, OTHER_STRUCTURE idle (5282A0: every queue
--   it has, idle ones empty); the war factory: one VEHICLE row; the enemy's yard: none (only the local player's);
--   the miner with a load of 250: a cargo row, full (528500: of its DeliveryCapacity 250); 60: 0.24; the enemy's miner too
--   (anyone's); the ore node: its ore left, full; emptied: 0.05 (never less);
--   the Vindicator: ammo pips, its clip 2 (528680: RETURN_TO_BASE, the clip <= AmmoPipRange 10); the Apollo: an ammo bar, its
--   clip 90; the enemy's Apollo: none (only the local player's).
-- With graphics (the windowed pictures) it turns every health bar on (ShowAllHealthBars: SHIFT with SPACE) and takes a picture
-- at the end of each step (game.snapshot).

local ui = require("ui")

local HEADLESS = game.launch and game.launch().headless

local memo = {}

local function expect(ok, text)
  return scenario.expect(ok, text)
end

local function bars(name)
  local id = scenario.unit(name)
  local o = id and game.object(id)
  return o and o.bars or {}
end

local function describe(list)
  local parts = {}
  for _, r in ipairs(list) do
    parts[#parts + 1] = string.format("%s%s %.2f%s", r.kind, r.queue and ("/" .. r.queue) or "", r.ratio,
      r.clip and string.format(" %d/%d", r.left, r.clip) or "")
  end
  return table.concat(parts, ", ")
end

local function rows(name, kind)
  local out = {}
  for _, r in ipairs(bars(name)) do
    if r.kind == kind then
      out[#out + 1] = r
    end
  end
  return out
end

local function shot(name)
  if not HEADLESS and game.snapshot then
    game.snapshot(name)
  end
end

local function check(name, fn)
  return function()
    local ok = fn()
    memo.log = name .. ": " .. describe(bars(name))
    if ok then
      scenario.log("ui_bars: " .. memo.log)
    end
    return ok
  end
end

local steps = {
  { "every health bar on (pictures)", function()
      if not HEADLESS and not memo.all then
        memo.all = true
        ui.input.gameKey("SPACE", true, false, false, true)
        ui.input.gameKey("SPACE", false, false, false, true)
      end
      return true
    end, 30 },
  { "the yard: MAIN under way, OTHER idle", check("cy", function()
      local p = rows("cy", "production")
      return #p == 2 and p[1].queue == "MAIN_STRUCTURE" and p[1].ratio > 0 and p[1].ratio < 1 and
             p[2].queue == "OTHER_STRUCTURE" and p[2].ratio == 0
    end), 600 },
  { "the war factory: one VEHICLE row", check("wf", function()
      local p = rows("wf", "production")
      return #p == 1 and p[1].queue == "VEHICLE"
    end), 60 },
  { "the enemy's yard: no production row", check("ecy", function()
      return #rows("ecy", "production") == 0 and #bars("ecy") == 0
    end), 60 },
  { "the miner with 250: cargo full; the enemy's miner: a cargo row", check("m1", function()
      local c, e = rows("m1", "cargo"), rows("em", "cargo")
      return #c == 1 and math.abs(c[1].ratio - 1) < 1e-4 and #e == 1
    end), 300 },
  { "the ore node: full", check("node", function()
      local c = rows("node", "cargo")
      return #c == 1 and math.abs(c[1].ratio - 1) < 1e-4
    end), 60 },
  { "the Vindicator: pips 2; the Apollo: a bar of 90; the enemy's Apollo: none", check("vd", function()
      local v, a, e = rows("vd", "ammoPips"), rows("ap", "ammoBar"), bars("eap")
      local enemyAmmo = 0
      for _, r in ipairs(e) do
        if r.kind == "ammoPips" or r.kind == "ammoBar" then
          enemyAmmo = enemyAmmo + 1
        end
      end
      return #v == 1 and v[1].clip == 2 and #a == 1 and a[1].clip == 90 and enemyAmmo == 0
    end), 60 },
  { "pictures: the health bars' three colours, the production rows, the cargo, the ammo", function()
      if not memo.shots then
        memo.shots = true
        shot("bars_all")
      end
      return true
    end, 30 },
  { "the miner with 60: 0.24", check("m1", function()
      local c = rows("m1", "cargo")
      return #c == 1 and math.abs(c[1].ratio - 60 / 250) < 1e-3
    end), 600 },
  { "the ore node emptied: 0.05", check("node", function()
      local c = rows("node", "cargo")
      if #c == 1 and math.abs(c[1].ratio - 0.05) < 1e-3 then
        shot("bars_ore_empty")
        return true
      end
      return false
    end), 600 },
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
