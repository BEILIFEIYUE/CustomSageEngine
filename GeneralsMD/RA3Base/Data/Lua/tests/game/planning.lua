-- tests/game/planning.lua -- CustomSageEngine (R11.3): the selection panel's planning mode (GameClient/RA3Plan.h) and unit
-- profile (hud/unitintro.lua), as the scenario tools/ra3/scenarios/planning.txt sets it up (windowed): two Guardian
-- tanks (gt1, gt2: group A) and two peacekeepers (pk1, pk2: group B) of the local player.
--   the planning mode: CTRL with Z on (its button lit); group A: a right click on the ground (a move, a short one), the
--   attack move key and a click (an attack move); group B: two right clicks (a long move, a short one); nobody moves.
--   The mode's button (the orders' panel opened) turns it off: every unit's first step at once; (S3-1, IDA round 13
--   13.4: as the original, no unit waits for another) group A, there first, goes on to its second step while group B
--   is still on its way; then the plan is done. A plan carried out, an order of the player's own: the units out of it,
--   the plan done. (The plan is the local player's order chains: GameLogic/RA3OrderChain.)
--   the unit profile: one Guardian selected, its button: the dialog, its title, the movie ui_guardian on its surface;
--   its close button closes it (the movie stopped); opened again, Esc closes it (not the pause menu).
-- What it checks goes to scenario.expect.

local ui = require("ui")
local aim = require("hud.aim")
local selection = require("hud.selection")
local unitintro = require("hud.unitintro")

local memo = {}

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function dist(o, p)
  return math.sqrt((o.x - p.x) ^ 2 + (o.y - p.y) ^ 2)
end

-- a key pressed and let go (both messages at once: the next frame takes them in order)
local function press(key, mods)
  mods = mods or {}
  ui.input.gameKey(key, true, mods.ctrl, mods.alt, mods.shift)
  ui.input.gameKey(key, false, mods.ctrl, mods.alt, mods.shift)
end

local function selectionIs(names)
  local want = {}
  for _, n in ipairs(names) do
    local id = scenario.unit(n)
    if not id then
      return false
    end
    want[id] = true
  end
  local got = 0
  for _, id in ipairs(game.selection()) do
    if not want[id] then
      return false
    end
    got = got + 1
  end
  return got == #names
end

local function planText()
  local p = game.plan()
  return string.format("plan: planning %s, executing %s, %d steps, step %d, %d units", tostring(p.planning),
                       tostring(p.executing), p.steps, p.step, p.units)
end

-- a click on an object of the interface, as the player clicks (only when the mouse at its middle is over it)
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

-- the view over a place, a few ticks given to it: true when done
local function lookStep(key, x, y)
  if not memo[key] then
    game.lookAt(x, y)
    memo[key] = 3
    return false
  end
  memo[key] = memo[key] - 1
  return memo[key] <= 0
end

-- these units selected with a box (the game's own mouse), the view over them first
local function boxStep(key, names)
  return function()
    local a = unit(names[1])
    if not lookStep(key .. "look", a.x, a.y) then
      return false
    end
    if not memo[key] then
      local x0, y0, x1, y1 = 1e9, 1e9, -1e9, -1e9
      for _, n in ipairs(names) do
        local o = unit(n)
        local sx, sy = game.toScreen(o.x, o.y, o.z)
        if not sx then
          error(n .. " not in the view")
        end
        x0, y0, x1, y1 = math.min(x0, sx), math.min(y0, sy), math.max(x1, sx), math.max(y1, sy)
      end
      ui.input.gameDrag(x0 - 40, y0 - 50, x1 + 40, y1 + 30)
      memo[key] = true
      return false
    end
    ui.input.move(10, 10)
    memo.log = #game.selection() .. " selected"
    return selectionIs(names)
  end
end

-- a right click on the ground (the game's own mouse) dx, dy pixels from a unit on the screen: the place
local function rightClickNear(key, name, dx, dy)
  local o = unit(name)
  local ux, uy = game.toScreen(o.x, o.y, o.z)
  if not ux then
    error(name .. " is not in the view")
  end
  local sx, sy = ux + dx, uy + dy
  local p = game.pick(sx, sy)
  if not p or not p.x then
    error("no ground there")
  end
  ui.input.gameClick(sx, sy, true)
  memo[key] = { x = p.x, y = p.y }
  return memo[key]
end

-- where each unit is now (to see who moves)
local function where(names)
  local out = {}
  for _, n in ipairs(names) do
    local o = unit(n)
    out[n] = { x = o.x, y = o.y }
  end
  return out
end

local function movedFrom(names, from, by)
  for _, n in ipairs(names) do
    if dist(unit(n), from[n]) < by then
      return false
    end
  end
  return true
end

local A, B = { "gt1", "gt2" }, { "pk1", "pk2" }
local ALL = { "gt1", "gt2", "pk1", "pk2" }

local steps = {
  { "the interface is shown, the units there", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      memo.start = where(ALL)
      return ui.screen("tacticalhud") ~= nil and unit("gt1") ~= nil and unit("pk2") ~= nil and
        game.hotKey("Z", true) == "PlanningMode"
    end, 300 },
  { "group A selected (a box)", boxStep("boxA", A), 120 },
  { "CTRL with Z: the planning mode on, its button lit", function()
      if not memo.ctrlZ then
        press("Z", { ctrl = true })
        memo.ctrlZ = true
        return false
      end
      memo.log = planText() .. ", button " .. tostring(selection.commandShown("planningModeButton"))
      return game.planning() == true and selection.commandShown("planningModeButton") == "Highlighted_up"
    end, 60 },
  { "group A: a right click on the ground: kept as its first step, nobody moves", function()
      if not memo.a1 then
        rightClickNear("a1", "gt1", 0, -100)
        memo.a1at = where(ALL)
        memo.a1wait = 30
        return false
      end
      memo.a1wait = memo.a1wait - 3
      local p = game.plan()
      memo.log = planText()
      return memo.a1wait <= 0 and p.steps == 1 and p.units == 2 and p.planning and not movedFrom({ "gt1" }, memo.a1at, 1)
    end, 90 },
  { "group A: the attack move key, a click on the ground: kept as its second step", function()
      if not memo.a2 then
        if aim.what() ~= "attackMove" then
          press("A")
          memo.log = "aiming " .. tostring(aim.what())
          return false
        end
        local o = unit("gt1")
        local ux, uy = game.toScreen(o.x, o.y, o.z)
        local sx, sy = ux + 180, uy - 110
        local p = game.pick(sx, sy)
        if not p or not p.x then
          return false
        end
        memo.a2 = { x = p.x, y = p.y }
        if game.tacticalCmdModes and game.tacticalCmdModes() then
          ui.input.rightClick(sx, sy)
        else
          ui.input.click(sx, sy)
        end
        ui.input.move(10, 10)
        return false
      end
      local p = game.plan()
      memo.log = planText()
      return aim.what() == nil and p.steps == 2 and p.units == 2
    end, 90 },
  { "group B selected (a box)", boxStep("boxB", B), 120 },
  { "group B: two right clicks (a long move, a short one): its two steps; still nobody moves", function()
      if not memo.b1 then
        rightClickNear("b1", "pk1", -350, 20)
        return false
      end
      if not memo.b2 then
        -- (the second place: beside the first one)
        local o = unit("pk1")
        local sx, sy = game.toScreen(memo.b1.x, memo.b1.y, o.z)
        if not sx then
          error("the first place is not in the view")
        end
        sx, sy = sx + 40, sy - 120
        local p = game.pick(sx, sy)
        if not p or not p.x then
          error("no ground there")
        end
        memo.b2 = { x = p.x, y = p.y }
        ui.input.gameClick(sx, sy, true)
        return false
      end
      local p = game.plan()
      memo.log = planText()
      return p.steps == 2 and p.units == 4 and not movedFrom(ALL, memo.start, 1) and
        dist(unit("gt1"), memo.start.gt1) < 1
    end, 90 },
  { "the plan's lines (a picture)", function()
      if not memo.shot then
        local o = unit("gt1")
        game.lookAt((o.x + memo.b1.x) / 2, (o.y + memo.b1.y) / 2)
        memo.shot = 0
        return false
      end
      memo.shot = memo.shot + 1
      if memo.shot == 3 then
        game.snapshot("planning_lines")
      end
      return memo.shot >= 6
    end, 60 },
  { "the orders' panel opened, the planning mode's button: off, the plan carried out (every first step at once)",
    function()
      if not memo.off then
        if not selection.advancedOpen() then
          click(selection.openButton())
          return false
        end
        if click(selection.commandButton("planningModeButton")) then
          memo.off = true
          memo.offAt = where(ALL)
        end
        return false
      end
      local p = game.plan()
      memo.log = planText()
      return not p.planning and p.executing and movedFrom(ALL, memo.offAt, 8)
    end, 90 },
  { "group A there first goes on to its second step while group B is still on its way (nobody waits)", function()
      local a1 = unit("gt1")
      local b = unit("pk1")
      -- (group B on its way to its first place: still closing in on it, not yet near)
      local db = dist(b, memo.b1)
      local bClosing = memo.bMin == nil or db <= memo.bMin + 1
      memo.bMin = math.min(memo.bMin or db, db)
      -- (the nearest it has come to its first place: there when within 70 of the click)
      local d1 = dist(a1, memo.a1)
      if not memo.aNear or d1 < memo.aNear.d then
        memo.aNear = { x = a1.x, y = a1.y, d = d1 }
      end
      memo.log = planText() .. string.format(", gt1 %.0f from its first place (%.0f at the nearest), %.0f from its " ..
                                             "second, pk1 %.0f from its own", d1, memo.aNear.d, dist(a1, memo.a2),
                                             dist(b, memo.b1))
      if memo.aNear.d >= 70 then
        return false
      end
      -- (on its way to the second place: away from the first again, nearer the second than it was there)
      local onward = d1 > memo.aNear.d + 30 and dist(a1, memo.a2) < dist(memo.aNear, memo.a2) - 20
      if onward then
        if not (bClosing and db > 60) then
          error("group B was there before group A went on: " .. memo.log)
        end
        return true
      end
      return false
    end, 1500 },
  { "the second steps, then the plan done: A at its attack move's place, B at its second", function()
      local p = game.plan()
      local a, b = unit("gt1"), unit("pk1")
      memo.log = planText() .. string.format(", gt1 %.0f from its second place, pk1 %.0f from its own",
                                             dist(a, memo.a2), dist(b, memo.b2))
      return not p.executing and p.units == 0 and dist(a, memo.a2) < 80 and dist(b, memo.b2) < 80
    end, 900 },
  { "group A again: planned, carried out, an order of the player's own: out of the plan, done", function()
      if not memo.own then
        local boxed = boxStep("boxA2", A)()
        if not boxed then
          return false
        end
        memo.own = 1
        press("Z", { ctrl = true })
        return false
      end
      if memo.own == 1 then
        if not game.planning() then
          return false
        end
        rightClickNear("a3", "gt1", -250, 0)
        memo.own = 2
        return false
      end
      if memo.own == 2 then
        if game.plan().steps < 1 then
          return false
        end
        press("Z", { ctrl = true })
        memo.own = 3
        return false
      end
      if memo.own == 3 then
        if not game.plan().executing then
          return false
        end
        rightClickNear("a4", "gt1", 0, 150)
        memo.own = 4
        return false
      end
      local p = game.plan()
      local a = unit("gt1")
      memo.log = planText() .. string.format(", gt1 %.0f from the player's own place", dist(a, memo.a4))
      return not p.executing and p.units == 0 and dist(a, memo.a4) < 80
    end, 900 },
  -- the unit profile
  { "one Guardian selected: its unit profile button usable", function()
      if not memo.one then
        local o = unit("gt1")
        if not lookStep("lookOne", o.x, o.y) then
          return false
        end
        local sx, sy = game.toScreen(o.x, o.y, o.z + 10)
        ui.input.gameClick(sx, sy)
        memo.one = true
        return false
      end
      ui.input.move(10, 10)
      memo.log = #game.selection() .. " selected, button " .. tostring(selection.commandShown("unitIntroButton"))
      return selectionIs({ "gt1" }) and selection.commandShown("unitIntroButton") == "Normal_up"
    end, 90 },
  { "its button: the unit profile, its title, the movie ui_guardian on its surface", function()
      if not memo.intro then
        if click(selection.commandButton("unitIntroButton")) then
          memo.intro = 0
        end
        return false
      end
      memo.intro = memo.intro + 1
      local surface = unitintro.surface()
      local m = game.movie()
      memo.log = string.format("open %s, title %s, surface %s, movie %s", tostring(unitintro.isOpen()),
                               tostring(unitintro.title()), tostring(surface and surface.surface),
                               tostring(m and m.name))
      -- (ticks of 3 frames: the picture after 1.5 seconds of the movie)
      if memo.intro == 15 then
        game.snapshot("unit_intro")
      end
      return memo.intro >= 17 and unitintro.isOpen() and surface ~= nil and surface.surface == "movie" and
        m ~= nil and m.name == "ui_guardian" and (unitintro.title() or ""):find(unit("gt1").displayName or "?", 1, true)
    end, 120 },
  { "its close button: closed, the movie stopped", function()
      if not memo.closed then
        if click(unitintro.closeButton()) then
          memo.closed = true
        end
        return false
      end
      ui.input.move(10, 10)
      memo.log = "open " .. tostring(unitintro.isOpen()) .. ", movie " .. tostring(game.movie())
      return not unitintro.isOpen() and game.movie() == nil
    end, 90 },
  { "opened again, Esc: closed (not the pause menu)", function()
      if not memo.again then
        if click(selection.commandButton("unitIntroButton")) then
          memo.again = 0
        end
        return false
      end
      memo.again = memo.again + 1
      if memo.again == 10 then
        -- (the profile not open -- without a window it does not open: ESC would open the pause menu and stop the
        -- game, the scenario never reaching its end; the step fails then, as before)
        memo.wasOpen = unitintro.isOpen()
        if memo.wasOpen then
          press("ESC")
        end
      end
      memo.log = "open " .. tostring(unitintro.isOpen()) .. ", pause menu " .. tostring(ui.screen("igm_pausemenu"))
      return memo.again > 10 and memo.wasOpen and not unitintro.isOpen() and game.movie() == nil
        and ui.screen("igm_pausemenu") == nil
    end, 90 },
}

-- --- running them (as tests/game/orders.lua) ------------------------------------------------------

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
    current, since, memo.log = current + 1, 0, nil
  elseif done then
    scenario.expect(true, step[1])
    current, since, memo.log = current + 1, 0, nil
  elseif since > step[3] then
    scenario.expect(false, step[1] .. " (not after " .. step[3] .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log = current + 1, 0, nil
  end
  if current > #steps and not memo.reported then
    memo.reported = true
    scenario.log("all steps done at frame " .. t)
  end
end

local frames = {}
for t = 30, 3570, EVERY do
  frames[t] = tick
end
return frames
