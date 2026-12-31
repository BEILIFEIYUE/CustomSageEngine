-- tests/game/placeptr.lua -- CustomSageEngine (E262 12-14: the tester's report 8, E3: the original draws no mouse cursor while a building is
-- being placed), as tools/ra3/scenarios/ui_placeptr.txt sets it up (the player's Allied yard cy, money):
--   1. the yard builds a power plant; ready, the build bar places it (bar.place): the mouse over the world, the cursor "None";
--   2. the mouse over the build bar (the interface): a cursor (STAND-IN, as E229's: the interface's own);
--   3. over the world again: "None";
--   4. placing given up (bar.cancelPlacing): a cursor again;
--   5. placed again and put down (bar.putDownAt): a cursor again.
-- With PLACEPTR_OLD (tests/game/placeptrold.lua, CSE_RA3_PLACE_HIDE_POINTER_OLD=1, the o runs): never "None".
-- Windowed (without graphics the game's interface sets no cursor each frame: only logged, as tests/game/uiplace3.lua's (35)).

local ui = require("ui")
local bar = require("hud.commandbar")

local HEADLESS = game.launch and game.launch().headless
local OLD = rawget(_G, "PLACEPTR_OLD") == true
local PLANT = "AlliedPowerPlant"
local memo = {}

local function yard()
  local id = scenario.unit("cy")
  return id and game.object(id), id
end

-- the mouse moved as the player's is (ui.input.win32: the window's own message, so that the game knows whether it is over the
-- interface, RA3UI::mouseOverInterface; the calibration e262c1: ui.input.move alone does not tell it); without graphics the script's
local function move(x, y)
  if not HEADLESS and ui.input.win32 then
    ui.input.win32("move", x, y)
  else
    ui.input.move(x, y)
  end
end

local function world()
  move(640, 300)    -- (the world: nothing of the interface there)
end

local function overBar()
  local W = ui.viewport()
  move((W or 1280) - 110, 330)    -- (the build bar's buttons)
end

-- after `set` (once) and three looks: the cursor's name judged
local function cursorAfter(key, set, judge)
  if not memo[key] then
    memo[key], memo.wait = true, 3
    set()
    return false
  end
  if memo.wait > 0 then
    memo.wait = memo.wait - 1
    return false
  end
  local c = game.cursor()
  memo.log = string.format("the cursor %s, placing %s, hover %s", tostring(c), tostring(bar.placing() ~= nil), tostring(ui.hover() ~= nil))
  scenario.log("ui_placeptr: " .. key .. ": " .. memo.log)
  if HEADLESS or c == nil then
    scenario.log("ui_placeptr: headless / no mouse cursor in this run: only logged")
    return true
  end
  return judge(c)
end

local function hidden(c)
  if OLD then
    return c ~= "None"
  end
  return c == "None"
end

local function shown(c)
  return c ~= "None"
end

local function ready()
  local _, cy = yard()
  for _, e in ipairs(game.construction(cy) or {}) do
    if e.name == PLANT and e.ready then
      return true
    end
  end
  return false
end

local function spot()
  local cy, id = yard()
  for r = 260, 440, 30 do
    for a = 0, 330, 30 do
      local x, y = cy.x + r * math.cos(math.rad(a)), cy.y + r * math.sin(math.rad(a))
      local gx, gy, ga = game.snap(PLANT, x, y, 0)
      if gx and game.canPlace(id, PLANT, gx, gy, ga) then
        return gx, gy
      end
    end
  end
end

local steps = {
  { "the interface shown", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      return ui.screen("tacticalhud") ~= nil and scenario.unit("cy") ~= nil
    end, 300 },
  { "the yard builds a power plant: ready", function()
      local _, cy = yard()
      if not memo.built then
        memo.built = true
        world()
        memo.before = game.cursor()
        game.build(cy, PLANT)
        return false
      end
      return ready()
    end, 900 },
  { "placing, the mouse over the world: no cursor" .. (OLD and " (o: a cursor)" or ""), function()
      return cursorAfter("placing", function()
        local _, cy = yard()
        bar.place(cy, PLANT)
        world()
      end, function(c)
        return bar.placing() ~= nil and hidden(c)
      end)
    end, 60 },
  { "placing, the mouse over the build bar: a cursor", function()
      return cursorAfter("over the bar", overBar, function(c)
        -- (the point is the interface's: else this run's window has the bar elsewhere, only logged)
        if ui.hover() == nil then
          scenario.log("ui_placeptr: the point is not over the interface in this run: only logged")
          return true
        end
        return shown(c)
      end)
    end, 60 },
  { "placing, over the world again: no cursor" .. (OLD and " (o: a cursor)" or ""), function()
      return cursorAfter("the world again", world, hidden)
    end, 60 },
  { "placing given up: a cursor again", function()
      return cursorAfter("given up", function()
        bar.cancelPlacing()
      end, function(c)
        return bar.placing() == nil and shown(c)
      end)
    end, 60 },
  { "placed again and put down: a cursor again", function()
      return cursorAfter("put down", function()
        local _, cy = yard()
        bar.place(cy, PLANT)
        world()
        local x, y = spot()
        memo.put = x and bar.putDownAt(x, y) or false
      end, function(c)
        return memo.put == true and bar.placing() == nil and shown(c)
      end)
    end, 60 },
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
    scenario.expect(false, step[1] .. ": " .. tostring(done))
    current, since, memo.log = current + 1, 0, nil
  elseif done then
    scenario.expect(true, step[1])
    if not HEADLESS and game.snapshot then
      game.snapshot(string.format("placeptr_%02d", current))
    end
    current, since, memo.log = current + 1, 0, nil
  elseif since > step[3] then
    scenario.expect(false, step[1] .. " (not after " .. step[3] .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log = current + 1, 0, nil
  end
end

local frames = {}
for t = 30, 1770, EVERY do
  frames[t] = tick
end
return frames
