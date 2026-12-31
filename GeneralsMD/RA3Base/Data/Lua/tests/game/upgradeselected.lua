-- tests/game/upgradeselected.lua -- CustomSageEngine (2026-12-28, the user's crash of 12-27): a building at work on an upgrade is selected.
-- Zero Hour's control bar was still updated behind Red Alert 3's interface and read the entry's (empty) UpgradeTemplate for its
-- picture: a crash (ControlBar::populateBuildQueue). Each building that has an upgrade: researched, then selected; cancelled,
-- researched, held and let go while selected; the first one until it is done. The scenario: tools/ra3/scenarios/upgrade_selected.txt.

local names = { "u1", "u2", "u3" }
local frames = {}

local function upgrade(id)
  for _, c in ipairs(id and game.commands(id) or {}) do
    if c.kind == "upgrade" and c.available then
      return c.name
    end
  end
end

local function queued(name)
  return #(game.queue(scenario.unit(name)) or {})
end

local t = 60
for _, n in ipairs(names) do
  local what
  frames[t] = function()
    local id = scenario.unit(n)
    what = upgrade(id)
    scenario.expect(what ~= nil and game.research(id, what), n .. " researches " .. tostring(what))
  end
  frames[t + 6] = function()
    game.select({ scenario.unit(n) }, true)
  end
  frames[t + 16] = function()
    scenario.expect(queued(n) == 1 and #game.selection() == 1, n .. ": selected while it researches")
    game.cancelResearch(scenario.unit(n), what)
  end
  frames[t + 24] = function()
    scenario.expect(queued(n) == 0, n .. ": cancelled while selected")
    game.research(scenario.unit(n), what)
  end
  frames[t + 32] = function()
    scenario.expect(queued(n) == 1, n .. ": researched again while selected")
    game.hold(scenario.unit(n), what, true)
  end
  frames[t + 40] = function()
    local e = (game.queue(scenario.unit(n)) or {})[1]
    scenario.expect(e ~= nil and e.held == true, n .. ": held while selected")
    game.select({}, true)
    game.select({ scenario.unit(n) }, true)
  end
  frames[t + 48] = function()
    game.hold(scenario.unit(n), what, false)
  end
  frames[t + 54] = function()
    local e = (game.queue(scenario.unit(n)) or {})[1]
    scenario.expect(e ~= nil and not e.held, n .. ": goes on while selected")
  end
  t = t + 60
end
frames[t] = function()
  game.select({ scenario.unit("u1") }, true)
end
frames[t + 560] = function()
  scenario.expect(queued("u1") == 0 and #game.selection() == 1, "u1: done while selected")
end
return frames
