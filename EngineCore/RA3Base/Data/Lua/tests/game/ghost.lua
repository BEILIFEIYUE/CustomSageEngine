-- tests/game/ghost.lua -- CustomSageEngine (R7.8): what is being placed, drawn under the mouse (hud/commandbar.lua, game.ghost),
-- as the scenario tools/ra3/scenarios/hud_ghost.txt sets it up (windowed, 30 frames a second: the window's snapshots
-- are taken by the time):
--   the yard builds a power plant (its button on the build bar); once it is READY its button picks it up;
--   the mouse over a place where it may go: drawn there, see-through, as it can go ("fine"), for 8 seconds;
--   the mouse over a place near the yard where it cannot go and nothing stands: red, for 8 seconds;
--   a right click: not placed after all; nothing is drawn any more.
-- The log says when each is shown ("ghost: ... from frame N").
-- (R10.12) Built, its button is outlined (selectedOverlay) with 1 on it, and the page's tab and the yard's sub-tab flash;
-- where it may go it is on Red Alert 3's grid (its 2 by 3 cells whole, turned as it stands: PlacementViewAngle) and the
-- grid is shown around it; over the yard
-- the cells under the yard may not be built on. Snapshots (VK8_DUMP_DIR): flash_a, flash_b, grid_fine, grid_yard.

local ui = require("ui")
local bar = require("hud.commandbar")

local NAME = "AlliedPowerPlant"
local HOLD = 120		-- frames each is shown (15 a second: 8 seconds)

local me = game.localPlayer()
local cy = nil
local memo = {}

local function expect(ok, text)
  return scenario.expect(ok, text)
end

-- the mouse over a point of the window, when the interface is not there (and inside the edge-scroll strip)
local function overGround(x, y)
  local w, h = ui.viewport()
  if x < 24 or y < 24 or x >= w - 24 or y >= h - 24 then
    return false
  end
  ui.input.move(x, y)
  return ui.hover() == nil
end

local function click(obj)
  if not obj or not obj.alive then
    return false
  end
  local x0, y0, x1, y1 = obj:bounds()
  local x, y = (x0 + x1) / 2, (y0 + y1) / 2
  ui.input.move(x, y)
  local h = ui.hover()
  while h and h.id ~= obj.id do
    h = h.parent
  end
  if not h then
    return false
  end
  ui.input.click(x, y)
  return true
end

local function entry()
  for _, q in ipairs(game.construction(cy) or {}) do
    if q.name == NAME then
      return q
    end
  end
end

-- a place near the yard where it may go, in view
local function findSpot()
  local o = game.object(cy)
  for r = 220, 600, 40 do
    for a = 0, 345, 15 do
      local x = o.x + r * math.cos(math.rad(a))
      local y = o.y + r * math.sin(math.rad(a))
      local angle = game.template(NAME).placementAngle   -- (R10.12: where the bar puts it, on the grid, turned so)
      x, y = game.snap(NAME, x, y, angle)
      local sx, sy = game.toScreen(x, y)
      if sx and game.canPlace(cy, NAME, x, y, angle) and overGround(sx, sy) then
        return x, y, sx, sy
      end
    end
  end
end

-- a place near the yard where it cannot go and nothing stands, in view
local function findRefused()
  local o = game.object(cy)
  for r = 300, 1000, 25 do
    for a = 0, 350, 10 do
      local x = o.x + r * math.cos(math.rad(a))
      local y = o.y + r * math.sin(math.rad(a))
      local angle = game.template(NAME).placementAngle
      x, y = game.snap(NAME, x, y, angle)
      local sx, sy = game.toScreen(x, y)
      if sx and not game.canPlace(cy, NAME, x, y, angle) and #game.objects { x = x, y = y, radius = 150 } == 0
         and overGround(sx, sy) then
        return x, y, sx, sy
      end
    end
  end
end

local steps = {
  { "the interface is shown, the yard there", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      cy = scenario.unit("cy")
      -- (0xAF1860, 0xAE56B0: the bar starts on the tab of what is selected, empty; the buildings' is opened by a click)
      if cy ~= nil and bar.selected() ~= 1 then
        click(bar.tab(1))
        return false
      end
      return cy ~= nil and bar.button(NAME) ~= nil
    end, 300 },
  { "click: the power plant is built", function()
      local e = entry()
      if not e then
        click(bar.button(NAME))
        return false
      end
      return e.ready
    end, 1200 },
  { "built: its button outlined, 1 on it; its page's tab and the yard's sub-tab flash", function()
      local b = bar.button(NAME)
      local overlay = b and b:child("selectedOverlay")
      local number = b and b:child("numberText")
      local text = nil
      for _, c in ipairs(number and number:children() or {}) do
        if c.kind == "text" then
          text = c.text
        end
      end
      local tab, sub = bar.tab(1), bar.subTab(1, 1)
      local flash, subFlash = tab and tab:child("flashClip"), sub and sub:child("flashClip")
      local function on(f)
        return f ~= nil and f.frame > 5
      end
      memo.log = string.format("outlined %s, number %s, tab flashing %s, sub-tab %s", tostring(overlay and overlay.visible),
                               tostring(number and number.visible and text), tostring(on(flash)), tostring(on(subFlash)))
      return overlay ~= nil and overlay.visible and number.visible and text == "1" and on(flash) and on(subFlash)
    end, 60 },
  { "the tabs flashing: two snapshots a third of a second apart (flash_a, flash_b)", function()
      memo.flash = memo.flash or game.frame()
      if not memo.flashA then
        memo.flashA = true
        game.snapshot("flash_a")
      end
      if game.frame() - memo.flash < 10 then
        return false
      end
      game.snapshot("flash_b")
      return true
    end, 30 },
  { "click: picked up; nothing drawn while the mouse is over the interface", function()
      if not bar.placing() then
        click(bar.button(NAME))
        return false
      end
      return bar.placing().ghost == nil
    end, 60 },
  { "the mouse over a place where it may go: drawn there, as it can go", function()
      if not memo.spot then
        local x, y, sx, sy = findSpot()
        if not x then
          return false
        end
        memo.spot = { x = x, y = y, sx = sx, sy = sy }
        memo.from = game.frame()
        scenario.log("ghost: fine from frame " .. memo.from)
      end
      ui.input.move(memo.spot.sx, memo.spot.sy)
      local g = bar.placing() and bar.placing().ghost
      if not (g and g.ok and math.abs(g.x - memo.spot.x) < 30 and math.abs(g.y - memo.spot.y) < 30) then
        memo.log = g and string.format("at %.0f,%.0f ok %s", g.x, g.y, tostring(g.ok)) or "none"
        return false
      end
      -- (R10.12) on the grid (the map's axes turned by 45 degrees): 2 cells one way (on a line of the grid), 3 the other
      -- (through the middle of a cell); the grid around it
      local gr = g.grid
      local u, v = (g.x + g.y) * math.sqrt(0.5), (g.y - g.x) * math.sqrt(0.5)
      local function at(a, r)
        local m = a % 30
        return math.abs(m - r) < 0.05 or math.abs(m - r - 30) < 0.05 or math.abs(m - r + 30) < 0.05
      end
      -- (this map's grid is 4.115 off across: the original's own buildings on it, T20's Reactor at 1163.82, 2103.02 (f3660): 2310.0, 664.115)
      v = v - 4.115
      local onGrid = (at(u, 0) and at(v, 15)) or (at(u, 15) and at(v, 0))
      if not (gr and gr.footprint == 6 and gr.footprintBlocked == 0 and gr.cells > 60 and onGrid) then
        memo.log = string.format("at %.1f,%.1f (%.1f, %.1f on the grid): grid %s", g.x, g.y, u, v, gr and string.format("%d cells, %d under it (%d blocked), %d blocked",
                                 gr.cells, gr.footprint, gr.footprintBlocked, gr.blocked) or "none")
        return false
      end
      if not memo.shot and game.frame() - memo.from >= 60 then
        memo.shot = true
        game.snapshot("grid_fine")
        scenario.log(string.format("grid: %d cells, %d under it, %d around it blocked", gr.cells, gr.footprint, gr.blocked))
      end
      return game.frame() - memo.from >= HOLD
    end, 2 * HOLD + 60 },   -- (the limits count 30 a second)
  { "the mouse over the yard: red, the cells under the yard may not be built on", function()
      local o = game.object(cy)
      local sx, sy = game.toScreen(o.x, o.y, o.z)
      if not sx or not overGround(sx, sy) then
        game.lookAt(o.x, o.y)
        memo.log = "the yard not in view"
        return false
      end
      memo.yardFrom = memo.yardFrom or game.frame()
      local g = bar.placing() and bar.placing().ghost
      local gr = g and g.grid
      memo.log = gr and string.format("ok %s, %d cells, %d blocked around it", tostring(g.ok), gr.cells, gr.blocked) or "none"
      if not (g and not g.ok and gr and gr.blocked > 10) then
        return false
      end
      if game.frame() - memo.yardFrom < 60 then
        return false
      end
      game.snapshot("grid_yard")
      return true
    end, 150 },
  { "the mouse over a place where it cannot go: red", function()
      if not memo.refused then
        local x, y, sx, sy = findRefused()
        if not x then
          memo.log = "no such place in view"
          return false
        end
        memo.refused = { sx = sx, sy = sy }
        memo.red = game.frame()
        local _, why = game.canPlace(cy, NAME, x, y, game.template(NAME).placementAngle)
        scenario.log(string.format("ghost: red from frame %d (at %.0f, %.0f: %s)", memo.red, x, y, tostring(why)))
      end
      ui.input.move(memo.refused.sx, memo.refused.sy)
      local g = bar.placing() and bar.placing().ghost
      if not (g and not g.ok) then
        return false
      end
      return game.frame() - memo.red >= HOLD
    end, 2 * HOLD + 60 },   -- (the limits count 30 a second)
  { "a right click: not placed; nothing drawn", function()
      if bar.placing() then
        ui.input.rightClick(ui.mouse())
        return false
      end
      scenario.log("ghost: gone at frame " .. game.frame())
      return entry() ~= nil and entry().ready and #game.objects { template = NAME, owner = me } == 0
    end, 60 },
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
    scenario.quit()
  end
end

local frames = {}
for t = 30, 2970, EVERY do
  frames[t] = tick
end
return frames
