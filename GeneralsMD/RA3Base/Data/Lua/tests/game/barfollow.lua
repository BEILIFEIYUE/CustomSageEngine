-- tests/game/barfollow.lua -- CustomSageEngine (R10.17): the build bar follows the selection (the user's issue 28), as the
-- scenario tools/ra3/scenarios/barfollow.txt sets it up (war factories wf, wf2, a barracks bk, a Guardian tank gt; the
-- player's construction yard). Each is selected as the player selects it, a left click on it with the real mouse
-- (ui.input.win32, as tests/game/mirageclick.lua; windowed):
--   1. the war factory: the vehicles page, its sub-tab (the infantry page was shown);
--   2. the other war factory: its sub-tab;
--   3. the barracks: the infantry page, its sub-tab;
--   4. the player picks the vehicles tab himself: it stays while the selection does;
--   5. the construction yard: the main structures page;
--   6. the tank (no producer): the page stays (the player's infantry page).
-- What it checks goes to scenario.expect.

local ui = require("ui")
local bar = require("hud.commandbar")

local VEHICLES, INFANTRY, MAIN = 4, 3, 1
local HOLD = 4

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
  ids.wf, ids.wf2, ids.bk, ids.gt = scenario.unit("wf"), scenario.unit("wf2"), scenario.unit("bk"), scenario.unit("gt")
  for _, id in ipairs(game.objects { owner = game.localPlayer() }) do
    local o = game.object(id)
    if o and o.structure and o.template:find("ConstructionYard") then
      ids.cy = id
    end
  end
  scenario.expect(ids.wf and ids.wf2 and ids.bk and ids.gt and ids.cy,
    "the war factories, the barracks, the tank and the yard are there")
  bar.select(INFANTRY)
end

clickAt(20, "wf")
frames[60] = function()
  scenario.expect(selected(ids.wf), "the war factory is selected")
  page(VEHICLES, "the war factory selected: the vehicles page")
  scenario.expect(bar.current(VEHICLES) == ids.wf, "its sub-tab")
end

clickAt(70, "wf2")
frames[110] = function()
  scenario.expect(selected(ids.wf2), "the other war factory is selected")
  page(VEHICLES, "the other war factory selected: the vehicles page")
  scenario.expect(bar.current(VEHICLES) == ids.wf2, "its sub-tab")
end

clickAt(120, "bk")
frames[160] = function()
  scenario.expect(selected(ids.bk), "the barracks is selected")
  page(INFANTRY, "the barracks selected: the infantry page")
  scenario.expect(bar.current(INFANTRY) == ids.bk, "its sub-tab")
  bar.select(VEHICLES)
end

frames[180] = function()
  page(VEHICLES, "the player's own tab stays while the selection does")
end

clickAt(190, "cy")
frames[230] = function()
  scenario.expect(selected(ids.cy), "the construction yard is selected")
  page(MAIN, "the construction yard selected: the main structures page")
  bar.select(INFANTRY)
end

clickAt(240, "gt")
frames[280] = function()
  scenario.expect(selected(ids.gt), "the tank is selected")
  page(INFANTRY, "a unit selected: the page stays")
end

return frames
