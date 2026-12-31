-- tests/game/squads.lua -- CustomSageEngine (multi-game 1.3.4): Command & Conquer 3's infantry squads selected and ordered with
-- the mouse as Windows sends it (ui.input.win32, as tests/game/mouse.lua). The scenario
-- tools/ra3/scenarios/cc3_squadselect.txt (windowed, the frame rate limited) puts two GDI rifle squads (a, b) and a
-- Predator tank (t) of the local player's side by side; the first member of a walks out of its squad's formation
-- alone (m: away from the squad's own box, so that the mouse finds the member and not the squad). A member stands for its
-- squad:
--   1. the mouse on that member: the interface takes it to be on its squad;
--   2. a left click on it selects its squad, alone;
--   3. a box around both squads, the tank and the member: the squads and the tank, no member;
--   4. a double click on a member of b: the squads like it on the screen (a and b);
--   5. a click on a member of a, then a right click on open ground: a goes there in formation, b stays;
--   6. a Nod militant squad (n) of the enemy's is put down east of a; a right click on its edge member: a attacks the
--      squad (the scenario: b is told to attack one of its members, nm, and attacks the squad too), until it is gone.
-- What it checks goes to scenario.expect; at the end it quits the scenario.

local ui = require("ui")

local HOLD = 4			-- frames a button is held down

local frames = {}

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function distance(a, b)
  return math.sqrt((a.x - b.x) ^ 2 + (a.y - b.y) ^ 2)
end

-- the selection as text, and whether it is exactly these objects
local function selection()
  local s = {}
  for _, id in ipairs(game.selection()) do
    local o = game.object(id)
    s[#s + 1] = id .. "=" .. (o and o.template or "?")
  end
  return table.concat(s, " ")
end

local function selected(names)
  local list = game.selection()
  if #list ~= #names then
    return false
  end
  local have = {}
  for _, id in ipairs(list) do
    have[id] = true
  end
  for _, name in ipairs(names) do
    local id = scenario.unit(name)
    if not id or not have[id] then
      return false
    end
  end
  return true
end

-- a squad's member: the one farthest from the squad's middle (the edge of its formation)
local function edgeMember(name)
  local sq = unit(name)
  if not sq or not sq.members then
    return nil
  end
  local best, far = nil, -1
  for _, id in ipairs(sq.members) do
    local o = game.object(id)
    if o and distance(o, sq) > far then
      best, far = o, distance(o, sq)
    end
  end
  return best
end

-- where an object is drawn in the window (a little above its feet)
local function screenOf(o)
  if o then
    return game.toScreen(o.x, o.y, o.z + 6)
  end
end

-- a click of the real mouse from frame t at the point where() gives (nil: no click); right: the right button; double:
-- a double click (down, up, double, up, as Windows sends it)
local function click(t, what, where, right, double)
  local x, y = nil, nil
  frames[t] = function()
    x, y = where()
    if not x then
      scenario.expect(false, what .. ": not in the view")
      return
    end
    local at = game.pick(x, y)
    scenario.log(string.format("%s: %s%s click at %d, %d (%s)", what, double and "double " or "", right and "right" or "left",
      x, y, at.object and game.object(at.object) and game.object(at.object).template or "nothing picked"))
    ui.input.win32("move", x, y)
    ui.input.win32(right and "rightDown" or "leftDown", x, y)
  end
  frames[t + HOLD] = function()
    if x then
      ui.input.win32("move", x + 1, y + 1)
      ui.input.win32(right and "rightUp" or "leftUp", x + 1, y + 1)
    end
  end
  if double then
    frames[t + HOLD + 2] = function()
      if x then
        ui.input.win32("leftDouble", x + 1, y + 1)
      end
    end
    frames[t + HOLD + 4] = function()
      if x then
        ui.input.win32("leftUp", x + 1, y + 1)
      end
    end
  end
end

-- the view on the middle of the local player's units
frames[2] = function()
  local a, b = unit("a"), unit("b")
  if a and b then
    game.lookAt((a.x + b.x) / 2, (a.y + b.y) / 2)
  end
end

-- the first member of a, named for the scenario (it walks out of the formation at frame 6)
frames[4] = function()
  local a = unit("a")
  if a and a.members and a.members[1] then
    scenario.name("m", a.members[1])
  end
  scenario.expect(a ~= nil and a.members ~= nil and #a.members == 6, "the rifle squad has its 6 members")
end

-- 1. the mouse on the member (walking, out of its squad's box by then), following it: the interface takes it to be on
-- its squad
local pickedMember = false
for t = 50, 62 do
  frames[t] = function()
    local x, y = screenOf(unit("m"))
    if x then
      ui.input.win32("move", x, y)
      if t == 62 then
        local m, a, at = unit("m"), unit("a"), game.pick(x, y)
        pickedMember = at.object ~= nil and at.object == (m and m.id)
        scenario.log(string.format("the member %.0f from its squad's middle; under the mouse there: %s", m and a and distance(m, a) or -1,
          at.object and game.object(at.object).template or "nothing"))
      end
    end
  end
end
frames[63] = function()
  local a = unit("a")
  local over = game.mousedOver()
  scenario.log("under the mouse as the interface takes it: " .. tostring(over and game.object(over) and game.object(over).template))
  scenario.expect(pickedMember, "the member is out of its squad's box (the mouse finds the member, not the squad)")
  scenario.expect(a ~= nil and over == a.id, "the mouse on a squad's member points at its squad")
end

-- 2. a left click on that member (a quick one: it walks): its squad alone
local clickX, clickY = nil, nil
frames[64] = function()
  clickX, clickY = screenOf(unit("m"))
  if clickX then
    ui.input.win32("move", clickX, clickY)
    ui.input.win32("leftDown", clickX, clickY)
  end
end
frames[65] = function()
  if clickX then
    ui.input.win32("leftUp", clickX + 1, clickY)
  end
end
frames[84] = function()
  scenario.log("selected: " .. selection())
  scenario.expect(selected({"a"}), "a left click on a squad's member selects its squad, alone")
end

-- 3. a box around both squads, the tank and the member: the squads and the tank, no member
frames[90] = function()
  local x0, y0, x1, y1 = 10000, 10000, -10000, -10000
  local function cover(o)
    local x, y = screenOf(o)
    if x then
      x0, y0, x1, y1 = math.min(x0, x), math.min(y0, y), math.max(x1, x), math.max(y1, y)
    end
  end
  for _, name in ipairs({"a", "b"}) do
    local sq = unit(name)
    for _, id in ipairs(sq and sq.members or {}) do
      cover(game.object(id))
    end
  end
  cover(unit("t"))
  x0, y0, x1, y1 = math.max(2, x0 - 30), math.max(2, y0 - 40), x1 + 30, y1 + 30
  scenario.log(string.format("a box from %d, %d to %d, %d", x0, y0, x1, y1))
  ui.input.win32("move", x0, y0)
  ui.input.win32("leftDown", x0, y0)
  for k = 1, 4 do
    frames[90 + 2 * k] = function()
      ui.input.win32("move", x0 + (x1 - x0) * k / 4, y0 + (y1 - y0) * k / 4)
    end
  end
  frames[100] = function()
    ui.input.win32("leftUp", x1, y1)
  end
end
frames[112] = function()
  scenario.log("selected: " .. selection())
  scenario.expect(selected({"a", "b", "t"}), "a box around two squads and a tank selects the squads and the tank, no member")
end

-- (a left click on open ground: nothing selected)
click(114, "open ground", function()
  local a = unit("a")
  for k = 1, 8 do
    local x, y = game.toScreen(a.x - 40 * k, a.y - 60)
    if x and x > 20 and not game.pick(x, y).object then
      return x, y
    end
  end
end)
frames[126] = function()
  scenario.expect(#game.selection() == 0, "a left click on open ground selects nothing")
end

-- 4. a double click on a member of b: the squads like it on the screen
click(130, "a member of b", function()
  return screenOf(edgeMember("b"))
end, false, true)
frames[150] = function()
  scenario.log("selected: " .. selection())
  scenario.expect(selected({"a", "b"}), "a double click on a squad's member selects the squads like it on the screen")
end

-- 5. a click on a member of a, then a right click on open ground: a goes there in formation, b stays
click(154, "a member of a", function()
  return screenOf(edgeMember("a"))
end)
frames[166] = function()
  scenario.expect(selected({"a"}), "a left click on another member of a selects a")
end
local fromA, fromB, to = nil, nil, nil
click(170, "open ground for a", function()
  local a, b = unit("a"), unit("b")
  fromA, fromB = a and {x = a.x, y = a.y}, b and {x = b.x, y = b.y}
  for k = 0, 11 do
    local r = math.rad(30 * k)
    local px, py = a.x + 120 * math.cos(r), a.y + 120 * math.sin(r)
    local x, y = game.toScreen(px, py)
    if x and x > 50 and x < 1230 and y > 50 and y < 670 and not game.pick(x, y).object then
      to = {x = px, y = py}
      return x, y
    end
  end
end, true)
frames[340] = function()
  local a, b = unit("a"), unit("b")
  local went = a and fromA and distance(a, fromA) or 0
  scenario.log(string.format("a went %.0f (to within %.0f of the click), b %.0f", went, a and to and distance(a, to) or -1,
    b and fromB and distance(b, fromB) or -1))
  scenario.expect(went > 60, "a right click on open ground moves the selected squad")
  scenario.expect(b ~= nil and fromB ~= nil and distance(b, fromB) < 10, "the squad not selected stays")
end

-- 6. the enemy's squad (put down at frame 380): one of its members named for the scenario (b is told to attack it); a
-- right click on its edge member: a attacks that squad, until it is gone
frames[382] = function()
  local n = unit("n")
  if n and n.members and n.members[1] then
    scenario.name("nm", n.members[1])
  end
  if n then
    game.lookAt(n.x, n.y)
  end
end
click(390, "a member of the enemy's squad", function()
  return screenOf(edgeMember("n"))
end, true)
for t = 440, 1490, 20 do
  frames[t] = function()
    if not unit("n") then
      scenario.log(string.format("the enemy's squad is gone at frame %d", t))
      scenario.expect(unit("a") ~= nil, "the squads that were told to attack the enemy's squad beat it")
      scenario.quit()
    elseif t == 1490 then
      scenario.expect(false, "the squads that were told to attack the enemy's squad beat it")
      scenario.quit()
    end
  end
end

return frames
