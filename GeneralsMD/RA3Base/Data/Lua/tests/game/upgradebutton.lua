-- tests/game/upgradebutton.lua -- CustomSageEngine (2026-10-30, the user's Advanced Clearance): the construction yard's upgrade
-- buttons (game.commands: available, why). Advanced Clearance needs a refinery (its GameDependency's RequiredObject):
-- grey before one is up ("no prerequisite"), then it can be researched; cancelled half-way, it can be researched again
-- (before, the player's mark of it stayed and the button was grey for the rest of the game). (Top Secret's button
-- comes with the Advanced: the yard's command set changes.) The scenario: build/v4/upgradebutton.txt spawns cy, then r1 (a refinery) at frame 90.

local memo = {}

local function upgrade(part)
  local cy = scenario.unit("cy")
  for _, c in ipairs(cy and game.commands(cy) or {}) do
    if c.kind == "upgrade" and c.name:find(part) then
      return c, cy
    end
  end
  return nil, cy
end

local function state(part)
  local c, cy = upgrade(part)
  memo.log = c and (c.name .. ": available " .. tostring(c.available) .. ", why " .. tostring(c.why)) or ("no button " .. part)
  return c, cy
end

-- an order, then (on a later tick) the button as it should be
local function order(what, want)
  return function()
    local c, cy = state("AlliedTech2")
    if not c then
      return false
    end
    if memo.sent ~= what then
      memo.sent = what
      local ok, err
      if what == "research" then
        ok, err = game.research(cy, c.name)
      else
        ok, err = game.cancelResearch(cy, c.name)
      end
      scenario.log(what .. " " .. c.name .. ": " .. tostring(ok) .. " " .. tostring(err))
      return false
    end
    local q = {}
    for _, e in ipairs(game.queue(cy)) do
      q[#q + 1] = tostring(e.name) .. "/" .. tostring(e.kind)
    end
    memo.log = memo.log .. ", queue " .. table.concat(q, " ")
    return want(c)
  end
end

local steps = {
  { "before a refinery: Advanced Clearance grey (no prerequisite)", function()
      local c = state("AlliedTech2")
      return c ~= nil and c.available == false and c.why == "no prerequisite"
    end, 60 },
  { "a refinery up: Advanced Clearance can be researched", function()
      local c = state("AlliedTech2")
      return c ~= nil and c.available == true
    end, 120 },
  { "researching it", order("research", function(c) return c.why == "being researched" end), 30 },
  { "cancelled half-way: it can be researched again", order("cancel", function(c) return c.available == true end), 30 },
  { "researched again", order("research", function(c) return c.why == "being researched" end), 30 },
}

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
    current, since, memo.log, memo.sent = current + 1, 0, nil, nil
  elseif done then
    scenario.expect(true, step[1] .. (memo.log and (" (" .. memo.log .. ")") or ""))
    current, since, memo.log, memo.sent = current + 1, 0, nil, nil
  elseif since > step[3] then
    scenario.expect(false, step[1] .. " (not after " .. step[3] .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log, memo.sent = current + 1, 0, nil, nil
  end
  if current > #steps and not memo.reported then
    memo.reported = true
    scenario.log("all steps done at frame " .. t)
  end
end

local frames = {}
for t = 30, 450, EVERY do
  frames[t] = tick
end
return frames
