-- tests/game/barfollow2.lua -- CustomSageEngine (E262 12-14: the tester's report 1): the build bar follows a selected construction yard to
-- the main structures page whatever its command set begins with, as tools/ra3/scenarios/barfollow2.txt sets it up (the player's
-- Allied yard; a Soviet yard sy, a Japanese yard jy, a Soviet crane sc, all the player's). Each is selected with the real mouse
-- (ui.input.win32, as tests/game/barfollow.lua; windowed), the infantry page shown before each click:
--   1. the Soviet yard: the main structures page (o, CSE_RA3_BAR_FOLLOW_MAIN_OLD=1: the other structures', its wall first);
--   2. the Japanese yard: the same;
--   3. the Soviet crane: the same (STAND-IN: the original's E0);
--   4. the Allied yard: the main structures page (d and o).
-- With BARFOLLOW2_OLD (tests/game/barfollow2old.lua, the o runs): 1-3 the other structures' page.
-- What it checks goes to scenario.expect.

local ui = require("ui")
local bar = require("hud.commandbar")

local INFANTRY, MAIN, OTHER = 3, 1, 2
local HOLD = 4
local OLD = rawget(_G, "BARFOLLOW2_OLD") == true
local HEADLESS = game.launch and game.launch().headless

local frames = {}
local ids = {}

local function page(want, text)
  scenario.expect(bar.selected() == want, string.format("%s (page %s, want %d)", text, tostring(bar.selected()), want))
end

local function selected(id)
  local sel = game.selection()
  return #sel == 1 and sel[1] == id
end

-- at frame f: the view on the object; f + 20: a left click on it (held HOLD frames)
local function clickAt(f, key)
  local x, y
  frames[f] = function()
    local o = ids[key] and game.object(ids[key])
    if o then
      game.lookAt(o.x, o.y)
    end
    bar.select(INFANTRY)
  end
  frames[f + 20] = function()
    local o = ids[key] and game.object(ids[key])
    if o then
      x, y = game.toScreen(o.x, o.y, o.z + 15)
    end
    if not x then
      scenario.expect(false, key .. " is not in the view")
      return
    end
    local at = game.pick(x, y)
    scenario.log(string.format("%s: a left click at %d, %d (picked there: %s)", key, x, y,
      at.object and game.object(at.object).template or "nothing"))
    ui.input.win32("move", x, y)
    ui.input.win32("leftDown", x, y)
  end
  frames[f + 20 + HOLD] = function()
    if x then
      ui.input.win32("move", x, y)
      ui.input.win32("leftUp", x, y)
    end
  end
end

frames[1] = function()
  if not ui.screen("tacticalhud") then
    ui.show("tacticalhud", nil, require("hud.tactical"))
  end
end

frames[10] = function()
  ids.sy, ids.jy, ids.sc = scenario.unit("sy"), scenario.unit("jy"), scenario.unit("sc")
  for _, id in ipairs(game.objects { owner = game.localPlayer(), template = "AlliedConstructionYard" }) do
    ids.cy = id
  end
  scenario.expect(ids.sy and ids.jy and ids.sc and ids.cy, "the three yards and the crane are there")
  scenario.log("barfollow2: game.barYardMain " .. tostring(game.barYardMain and game.barYardMain()) .. (OLD and " (o)" or ""))
  for _, key in ipairs({ "sy", "jy", "sc", "cy" }) do
    local queues = {}
    for _, c in ipairs(ids[key] and game.commands(ids[key]) or {}) do
      if c.queue and c.kind ~= "upgrade" then
        queues[#queues + 1] = c.queue
      end
    end
    scenario.log(string.format("barfollow2: %s's first queue %s of %d commands", key, tostring(queues[1]), #queues))
  end
end

-- (without graphics there is no view to click in, and game.select does not change the interface's selection: the yards' queues
-- logged above, the clicks left out, as tests/game/uiplace3.lua's (35); the windowed run checks them)
if HEADLESS then
  frames[20] = function()
    scenario.log("barfollow2: headless: the clicks want a window: only logged")
  end
  return frames
end

local WANT = OLD and OTHER or MAIN
local NAME = OLD and "the other structures page (o)" or "the main structures page"

clickAt(20, "sy")
frames[60] = function()
  scenario.expect(selected(ids.sy), "the Soviet yard is selected")
  page(WANT, "the Soviet yard selected: " .. NAME)
  scenario.expect(bar.current(WANT) == ids.sy, "its sub-tab")
end

clickAt(70, "jy")
frames[110] = function()
  scenario.expect(selected(ids.jy), "the Japanese yard is selected")
  page(WANT, "the Japanese yard selected: " .. NAME)
  scenario.expect(bar.current(WANT) == ids.jy, "its sub-tab")
end

clickAt(120, "sc")
frames[160] = function()
  scenario.expect(selected(ids.sc), "the Soviet crane is selected")
  page(WANT, "the Soviet crane selected: " .. NAME)
  scenario.expect(bar.current(WANT) == ids.sc, "its sub-tab")
end

clickAt(170, "cy")
frames[210] = function()
  scenario.expect(selected(ids.cy), "the Allied yard is selected")
  page(MAIN, "the Allied yard selected: the main structures page")
end

return frames
