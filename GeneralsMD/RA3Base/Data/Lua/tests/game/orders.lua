-- tests/game/orders.lua -- CustomSageEngine (R11.3): the selection panel's orders and their keys, with the real mouse
-- (ui.input.win32 over the world, the interface's mouse over its buttons), as the scenario
-- tools/ra3/scenarios/orders.txt sets it up (windowed): the local player's Guardian tank (gt), two peacekeepers (tg,
-- pk), a barracks (rax), an engineer (en) by a neutral oil derrick (od).
--   1. force attack (its button, then a click on an object): the Guardian shoots its own peacekeeper;
--   2. the keys: CTRL held turns the force attack mode on, ALT with A the aggressive stance, D aims the reverse move;
--   3. reverse move (its button, a click behind it): the Guardian (CanReverseMove) drives backwards, not turning round;
--   4. waypoints (the button on, two right clicks): the peacekeeper goes to the first, then the second;
--   5. force move (its button, a click on the ground): it goes there;
--   6. the barracks' rally point (a right click): its flag is shown while it is selected;
--   7. the engineer's capture (a right click on the oil derrick: GARRISON_BUILDING): the derrick becomes ours.
-- What it checks goes to scenario.expect.

local ui = require("ui")
local aim = require("hud.aim")
local selection = require("hud.selection")

local memo = {}

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function center(obj)
  local x0, y0, x1, y1 = obj:bounds()
  return math.floor((x0 + x1) / 2), math.floor((y0 + y1) / 2)
end

local function selected(id)
  local sel = game.selection()
  return #sel == 1 and sel[1] == id
end

-- a click on the world at (x, y, z) with the real mouse, over a few ticks: true when done
local function worldClick(key, x, y, z, right)
  local c = memo[key]
  if not c then
    c = { phase = 0 }
    memo[key] = c
  end
  if c.phase == 0 then
    game.lookAt(x, y)
    c.phase, c.wait = 1, 3
    return false
  elseif c.phase == 1 then
    c.wait = c.wait - 1
    if c.wait > 0 then
      return false
    end
    c.sx, c.sy = game.toScreen(x, y, z)
    if not c.sx then
      error("not in the view")
    end
    ui.input.win32("move", c.sx, c.sy)
    ui.input.win32(right and "rightDown" or "leftDown", c.sx, c.sy)
    c.phase = 2
    return false
  elseif c.phase == 2 then
    ui.input.win32("move", c.sx + 1, c.sy)
    ui.input.win32(right and "rightUp" or "leftUp", c.sx + 1, c.sy)
    c.phase = 3
    return false
  end
  return true
end

-- the interface's button (a command button of the panel): clicked once
local function buttonClick(key, clip)
  if memo[key] then
    return true
  end
  if not clip or not clip.enabled then
    error("the button is not there or not usable")
  end
  local x, y = center(clip)
  ui.input.move(x, y)
  ui.input.click(x, y)
  memo[key] = true
  return false
end

local function select(key, name)
  local o = unit(name)
  if not o then
    error("no " .. name)
  end
  if not worldClick(key, o.x, o.y, o.z + 10) then
    return false
  end
  memo.log = #game.selection() .. " selected"
  return selected(o.id)
end

local function dist(o, x, y)
  return math.sqrt((o.x - x) ^ 2 + (o.y - y) ^ 2)
end

local steps = {
  { "the interface is shown", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      return ui.screen("tacticalhud") ~= nil and unit("gt") ~= nil
    end, 300 },
  { "the Guardian selected (a left click)", function() return select("selGt", "gt") end, 120 },
  { "its panel: force attack, reverse move usable (it can drive backwards)", function()
      local fa, rm = selection.commandButton("forceAttackButton"), selection.commandButton("reverseMoveButton")
      memo.log = "force attack " .. tostring(fa and fa.enabled) .. ", reverse " .. tostring(rm and rm.enabled) ..
        ", canReverse " .. tostring(unit("gt").canReverse)
      return fa ~= nil and fa.enabled and rm ~= nil and rm.enabled and unit("gt").canReverse == true
    end, 60 },
  -- 1. force attack its own peacekeeper
  { "force attack: the button, then a click on its own peacekeeper", function()
      if not buttonClick("faButton", selection.commandButton("forceAttackButton")) then
        return false
      end
      if not memo.aimed then
        memo.aimed = aim.what()
        memo.log = "aim " .. tostring(memo.aimed)
        if memo.aimed ~= "forceAttack" or not game.commandMode().forceAttack then
          error("not aiming a force attack: " .. tostring(memo.aimed))
        end
        memo.tgHealth = unit("tg").health
      end
      local t = unit("tg")
      return worldClick("faClick", t.x, t.y, t.z + 8, game.tacticalCmdModes and game.tacticalCmdModes())
    end, 60 },
  { "the Guardian shoots its own peacekeeper (force attack), the mode off again", function()
      local t = unit("tg")
      memo.log = t and string.format("health %.0f of %.0f", t.health, memo.tgHealth or 0) or "dead"
      return (t == nil or t.health < memo.tgHealth) and not game.commandMode().forceAttack and aim.what() == nil
    end, 300 },
  { "stopped (S)", function()
      ui.input.key("S", true)
      ui.input.key("S", false)
      return true
    end, 10 },
  -- 2. the keys
  { "CTRL held: the force attack mode; let go: off", function()
      ui.input.key("LCTRL", true, false, false, false, true, false)
      local on = game.commandMode().forceAttack
      ui.input.key("LCTRL", false)
      local off = not game.commandMode().forceAttack
      memo.log = "on " .. tostring(on) .. ", off " .. tostring(off)
      return on and off
    end, 10 },
  { "ALT with A: the aggressive stance", function()
      if not memo.altA then
        ui.input.key("LALT", true, false, false, false, false, true)
        ui.input.key("A", true, false, false, false, false, true)
        ui.input.key("A", false, false, false, false, false, true)
        ui.input.key("LALT", false)
        memo.altA = true
        return false
      end
      memo.log = "stance " .. tostring(unit("gt").stance)
      return unit("gt").stance == "AGGRESSIVE" and not game.commandMode().waypoint
    end, 60 },
  { "D aims the reverse move, ESC gives it up", function()
      ui.input.key("D", true)
      ui.input.key("D", false)
      local aimed = aim.what()
      -- (nothing aimed -- nothing selected, as without a window: ESC would open the pause menu and stop the game,
      -- the scenario never reaching its end)
      if aimed then
        ui.input.key("ESC", true)
        ui.input.key("ESC", false)
      end
      memo.log = "aimed " .. tostring(aimed) .. ", then " .. tostring(aim.what())
      return aimed == "reverseMove" and aim.what() == nil
    end, 10 },
  -- 3. reverse move: 260 behind it (it faces west)
  { "reverse move: the button, then a click behind it", function()
      if not buttonClick("rmButton", selection.commandButton("reverseMoveButton")) then
        return false
      end
      local g = unit("gt")
      if not memo.reverseTo then
        memo.reverseTo = { x = g.x + 260, y = g.y, z = g.z, angle = g.angle }
      end
      return worldClick("rmClick", memo.reverseTo.x, memo.reverseTo.y, memo.reverseTo.z, game.tacticalCmdModes and game.tacticalCmdModes())
    end, 60 },
  { "it drives backwards there, still facing the same way", function()
      local g = unit("gt")
      memo.backing = memo.backing or g.reversing
      local turn = math.abs(((g.angle - memo.reverseTo.angle) + 180) % 360 - 180)
      memo.turn = math.max(memo.turn or 0, turn)
      memo.log = string.format("%.0f from there, turned %.0f at most, reversing seen %s", dist(g, memo.reverseTo.x,
        memo.reverseTo.y), memo.turn, tostring(memo.backing))
      return dist(g, memo.reverseTo.x, memo.reverseTo.y) < 50 and memo.backing and memo.turn < 30 and not g.reversing
    end, 600 },
  -- 4. waypoints with the peacekeeper
  { "the peacekeeper selected", function() return select("selPk", "pk") end, 120 },
  { "waypoints: the advanced orders open, the waypoint mode on", function()
      if not memo.opened then
        local open = selection.openButton()
        if not open then
          error("no button for the advanced orders")
        end
        local x, y = center(open)
        ui.input.move(x, y)
        ui.input.click(x, y)
        memo.opened, memo.wait = true, 3
        return false
      end
      if memo.wait > 0 then
        memo.wait = memo.wait - 1
        return false
      end
      if not buttonClick("wpButton", selection.commandButton("waypointModeButton")) then
        return false
      end
      memo.log = "mode " .. tostring(selection.waypointMode()) .. ", game " .. tostring(game.commandMode().waypoint)
      return selection.waypointMode() and game.commandMode().waypoint
    end, 60 },
  { "two right clicks on the ground: two waypoints", function()
      local p = unit("pk")
      if not memo.wp then
        -- (12-27: the second one north of the first; 200 south of him is a building of the map, where no one can go)
        memo.wp = { { x = p.x - 120, y = p.y - 60 }, { x = p.x - 20, y = p.y + 60 }, z = p.z }
      end
      if not worldClick("wp1", memo.wp[1].x, memo.wp[1].y, memo.wp.z, true) then
        return false
      end
      return worldClick("wp2", memo.wp[2].x, memo.wp[2].y, memo.wp.z, true)
    end, 60 },
  { "it goes to the first, then the second", function()
      local p = unit("pk")
      memo.near1 = math.min(memo.near1 or 1e9, dist(p, memo.wp[1].x, memo.wp[1].y))
      memo.log = string.format("first %.0f at the nearest, second %.0f", memo.near1, dist(p, memo.wp[2].x, memo.wp[2].y))
      return memo.near1 < 50 and dist(p, memo.wp[2].x, memo.wp[2].y) < 50
    end, 900 },
  { "the waypoint mode off (its button)", function()
      local b = selection.commandButton("waypointModeButton")
      local x, y = center(b)
      ui.input.move(x, y)
      ui.input.click(x, y)
      return true
    end, 10 },
  { "off", function()
      memo.log = "mode " .. tostring(selection.waypointMode()) .. ", game " .. tostring(game.commandMode().waypoint)
      return not selection.waypointMode() and not game.commandMode().waypoint
    end, 30 },
  -- 5. force move
  { "force move: the button, then a click on the ground", function()
      if not buttonClick("fmButton", selection.commandButton("forceMoveButton")) then
        return false
      end
      local p = unit("pk")
      if not memo.fm then
        memo.fm = { x = p.x + 150, y = p.y + 40, z = p.z }
        if aim.what() ~= "forceMove" or not game.commandMode().forceMove then
          error("not aiming a force move: " .. tostring(aim.what()))
        end
      end
      return worldClick("fmClick", memo.fm.x, memo.fm.y, memo.fm.z, game.tacticalCmdModes and game.tacticalCmdModes())
    end, 60 },
  { "it goes there, the mode off", function()
      local p = unit("pk")
      memo.log = string.format("%.0f from there", dist(p, memo.fm.x, memo.fm.y))
      return dist(p, memo.fm.x, memo.fm.y) < 40 and not game.commandMode().forceMove
    end, 600 },
  -- 6. the barracks' rally point
  { "the barracks selected", function() return select("selRax", "rax") end, 120 },
  { "a right click on the ground by it: its rally point, its flag shown", function()
      local b = unit("rax")
      if not worldClick("rally", b.x + 200, b.y + 160, b.z, true) then
        return false
      end
      local o = unit("rax")
      memo.log = "rally " .. tostring(o.rallyX) .. ", flags " .. selection.rallyFlags()
      return o.rallyX ~= nil and selection.rallyFlags() == 1
    end, 90 },
  { "the picture with the flag", function()
      if not memo.shot then
        memo.shot = true
        game.snapshot("orders_rally")
        return false
      end
      return true
    end, 30 },
  -- 7. the engineer's capture
  { "the engineer selected", function() return select("selEn", "en") end, 120 },
  { "a right click on the oil derrick: it goes in, the derrick ours", function()
      local d = unit("od")
      if not memo.capturing then
        if not worldClick("capture", d.x, d.y, d.z + 15, true) then
          return false
        end
        memo.capturing = true
      end
      memo.log = "derrick's owner " .. tostring(d.owner)
      return d.owner == game.localPlayer()
    end, 600 },
  { "nothing selected: no flags", function()
      if not memo.deselect then
        local g = unit("gt")
        if not worldClick("empty", g.x + 60, g.y + 300, g.z) then
          return false
        end
        memo.deselect = true
      end
      memo.log = #game.selection() .. " selected, flags " .. selection.rallyFlags()
      return #game.selection() == 0 and selection.rallyFlags() == 0
    end, 60 },
}

-- --- running them (as tests/game/evacuate.lua) ---------------------------------------------------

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
for t = 30, 2370, EVERY do
  frames[t] = tick
end
return frames
