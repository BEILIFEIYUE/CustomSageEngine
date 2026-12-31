-- tests/game/engineerfog.lua -- CustomSageEngine (R10.11): an engineer sent to a tech building in the fog with the real mouse
-- (ui.input.win32, as tests/game/mouse.lua clicks), as the scenario tools/ra3/scenarios/engineerfog.txt sets it up
-- (windowed, the frame rate limited): an engineer 460 from the map's observation post, which nobody has seen.
--   1. a left click on the engineer selects him;
--   2. the observation post is in the fog, and the mouse over it finds it (game.pick);
--   3. a right click on it sends him there (the user's issue 4: nothing happened): he gets nearer;
--   4. he takes it (it is the local player's);
--   5. a second engineer (selected by the scenario) and a right click on the radar where an oil derrick in the fog is:
--      he goes into it (the original: the minimap's mark of a building takes the order), and takes it.
-- What it checks goes to scenario.expect.

local ui = require("ui")
local radar = require("hud.radar")

local HOLD = 4

local frames = {}
local memo = {}

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function distance(a, b)
  return math.sqrt((a.x - b.x) ^ 2 + (a.y - b.y) ^ 2)
end

local function click(t, what, where, right)
  local x, y = nil, nil
  frames[t] = function()
    x, y = where()
    if not x then
      scenario.expect(false, what .. ": not in the view")
      return
    end
    local at = game.pick(x, y)
    scenario.log(string.format("%s: %s click at %d, %d (the ground there %.0f, %.0f%s)", what, right and "right" or "left",
      x, y, at.x or -1, at.y or -1, at.object and (", on " .. game.object(at.object).template) or ""))
    ui.input.win32("move", x, y)
    ui.input.win32(right and "rightDown" or "leftDown", x, y)
  end
  frames[t + HOLD] = function()
    if x then
      ui.input.win32("move", x + 2, y + 1)
      ui.input.win32(right and "rightUp" or "leftUp", x + 2, y + 1)
    end
  end
end

frames[1] = function()
  if not ui.screen("tacticalhud") then
    ui.show("tacticalhud", nil, require("hud.tactical"))
  end
end

frames[12] = function()
  local e, op = unit("e1"), unit("op")
  if e and op then
    game.lookAt(op.x - 200, op.y - 60)   -- (both in the view, the post away from the interface on the right)
  end
end

click(20, "the engineer", function()
  local e = unit("e1")
  if e then
    return game.toScreen(e.x, e.y, e.z + 8)
  end
end)

frames[30] = function()
  local e = unit("e1")
  local sel = false
  for _, s in ipairs(game.selection()) do
    sel = sel or (e and s == e.id)
  end
  scenario.expect(sel, "a left click selects the engineer")
end

frames[32] = function()
  local op = unit("op")
  local x, y = game.toScreen(op.x, op.y, op.z + 30)
  ui.input.win32("move", x, y)
  memo.shroud = op.shroud
end

frames[36] = function()
  local op = unit("op")
  local x, y = game.toScreen(op.x, op.y, op.z + 30)
  local at = x and game.pick(x, y)
  scenario.log("the observation post: " .. tostring(memo.shroud) .. "; under the mouse: " ..
               tostring(at and at.object and game.object(at.object).template))
  scenario.expect(memo.shroud == "fogged", "the observation post is in the fog")
  scenario.expect(at ~= nil and at.object == op.id, "the mouse over the observation post in the fog finds it")
  scenario.expect(x ~= nil and ui.hover() == nil, "the observation post is not under the interface")
  local e = unit("e1")
  memo.before = distance(e, op)
end

click(40, "the observation post", function()
  local op = unit("op")
  if op then
    return game.toScreen(op.x, op.y, op.z + 30)
  end
end, true)

frames[200] = function()
  local e, op = unit("e1"), unit("op")
  local now = e and op and distance(e, op)
  scenario.log(string.format("the engineer: %.0f from it (was %.0f)", now or -1, memo.before or -1))
  scenario.expect(now ~= nil and memo.before ~= nil and now < memo.before - 100, "a right click on it sends him there")
end

frames[1400] = function()
  local op = unit("op")
  scenario.expect(op ~= nil and op.owner == game.localPlayer(), "he takes it: the observation post is the local player's")
  local od = unit("od")
  scenario.expect(od ~= nil and od.owner == game.localPlayer(), "the second one takes the oil derrick")
end

-- the window point of the radar over a place of the map (as tests/game/hud.lua: its picture is the map scaled)
local function radarPoint(wx, wy)
  local x0, y0, x1, y1 = radar.surface():bounds()
  local cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
  local ax, ay = radar.toWorld(cx, cy)
  local bx, by = radar.toWorld(cx + 10, cy + 10)
  if not ax or not bx or bx == ax or by == ay then
    return nil
  end
  return cx + (wx - ax) * 10 / (bx - ax), cy + (wy - ay) * 10 / (by - ay)
end

-- 5. the second engineer (the scenario selects him at 60) sent through the radar
for t = 66, 300, 3 do
  frames[t] = function()
    if memo.radarSent or not radar.isOpen() or not radar.surface() then
      return
    end
    local e2, od = unit("e2"), unit("od")
    local sel = game.selection()
    if not e2 or not od or #sel ~= 1 or sel[1] ~= e2.id then
      return
    end
    local x, y = radarPoint(od.x, od.y)
    if not x then
      return
    end
    memo.radarSent, memo.before2 = t, math.sqrt((e2.x - od.x) ^ 2 + (e2.y - od.y) ^ 2)
    scenario.log(string.format("the radar: right click at %.0f, %.0f (the derrick %s; there %s)", x, y, tostring(od.shroud),
                               tostring(radar.enterable({ e2.id }, od.x, od.y))))
    ui.input.move(x, y)
    ui.input.rightClick(x, y)
  end
end

frames[300] = function()
  local e2, od = unit("e2"), unit("od")
  scenario.expect(memo.radarSent ~= nil, "the radar open, the second engineer selected: a right click on it")
  local now = e2 and od and math.sqrt((e2.x - od.x) ^ 2 + (e2.y - od.y) ^ 2)
  scenario.log(string.format("the second engineer: %.0f from the derrick (was %.0f)", now or -1, memo.before2 or -1))
  -- (nearer, or already in it: an engineer is used up taking a building)
  scenario.expect(memo.before2 ~= nil and (e2 == nil or (now ~= nil and now < memo.before2 - 100)),
                  "a right click on the radar where the derrick is sends him there")
end

return frames
