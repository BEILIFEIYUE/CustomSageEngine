-- tests/game/sweep.lua -- CustomSageEngine (R11.3 (2)): the player's operations on one unit or building, with the real mouse
-- (ui.input.win32 over the world, the interface's mouse over its buttons, ui.input.key for the keys), as the scenarios
-- tools/ra3/sweep.py writes set it up (windowed): the unit "u" of the local player and, around it, its own transport
-- (tr), power plant (pw), the enemy's tank (eu) and barracks (eb), a neutral oil derrick (od), the map's house (hs) and
-- ore node (ore).
--   scenario.args: the unit's name in the scenario ("u"), tag=<the pictures' names start so>, skip=<n>,<n>... (the
--   actions, by number, that crashed the game before: tools/ra3/sweep.py's job runs it again without them).
-- Each action is logged before it starts ("[sweep] begin <action>") and when it is done ("[sweep] end <action> ..."):
-- whether the unit changed (where it is, its stance, health, passengers, weapon, powers), and the pictures taken
-- (game.snapshot: VK8_DUMP_DIR). The commands the game got are its CSE_MSG_LOG lines, the gaps its [ra3gap] lines:
-- tools/ra3/sweep.py report pairs them with the actions.
--   a unit: selected (a left click), a right click on the ground, the water, its transport, its power plant, the house,
--   the oil derrick, the ore, the enemy's tank and barracks (each then stopped: S), each order button of its panel that
--   can be used (the aimed ones then a click on the ground, the waypoints two right clicks), its ability last (it may
--   make another object of it: a vehicle unpacked into a building);
--   a building (damaged by the scenario: its repair): selected, its first build button (a left click, then two right
--   clicks: held, cancelled), a rally point (a right click on the ground), the repair switch, its ability, then sold.

local ui = require("ui")
local aim = require("hud.aim")
local selection = require("hud.selection")
local bar = require("hud.commandbar")
local modebar = require("hud.commandmodebar")

local args = scenario.args or {}
local name = args[1] or "u"
local skip = {}
local tag = "sweep"
for i = 2, #args do
  local list = args[i]:match("^skip=(.*)$")
  for one in (list or ""):gmatch("[^,]+") do
    skip[one] = true
  end
  tag = args[i]:match("^tag=(.*)$") or tag
end

local WATER = { x = 975, y = 2600 }
local BASIC = { "attackMoveButton", "reverseMoveButton", "forceAttackButton" }
local ADVANCED = { "aggressiveStanceButton", "guardStanceButton", "holdGroundStanceButton", "forceMoveButton",
                   "waypointModeButton", "stopButton", "holdFireStanceButton" }
local AIMED = { attackMoveButton = true, reverseMoveButton = true, forceAttackButton = true, forceMoveButton = true }
local TARGETS = { "ground", "water", "tr", "pw", "hs", "od", "ore", "eu", "eb" }

local id = scenario.unit(name)
local shots = 0

local function log(text)
  scenario.log("[sweep] " .. text)
end

local function wait(frames)
  for _ = 1, frames do
    coroutine.yield()
  end
end

-- what touches the interface (its mouse and keys, their handlers, ui.capture) runs on the main thread, not in the
-- sweep's coroutine (the interface's callbacks from the engine into a coroutine's state crashed the game): fn() there,
-- next frame, its result back
local function onMain(fn)
  return coroutine.yield(fn)
end

local function object(n)
  local i = scenario.unit(n)
  return i and game.object(i)
end

local function center(clip)
  local x0, y0, x1, y1 = clip:bounds()
  return math.floor((x0 + x1) / 2), math.floor((y0 + y1) / 2)
end

local function clickUI(clip, right)
  local x, y = center(clip)
  onMain(function()
    ui.input.move(x, y)
    if right then
      ui.input.rightClick(x, y)
    else
      ui.input.click(x, y)
    end
  end)
  wait(2)
end

-- a click on the world at (x, y, z) with the real mouse; false when it is not in the view
local function clickWorld(x, y, z, right)
  game.lookAt(x, y)
  wait(4)
  local sx, sy = game.toScreen(x, y, z or 0)
  if not sx then
    return false
  end
  onMain(function()
    ui.input.win32("move", sx, sy)
    ui.input.win32(right and "rightDown" or "leftDown", sx, sy)
  end)
  wait(2)
  onMain(function()
    ui.input.win32("move", sx + 1, sy)
    ui.input.win32(right and "rightUp" or "leftUp", sx + 1, sy)
  end)
  wait(2)
  return true
end

local function key(k)
  onMain(function()
    ui.input.key(k, true)
    ui.input.key(k, false)
  end)
  wait(1)
end

local function shot(what)
  shots = shots + 1
  game.snapshot(string.format("%s_%d_%s", tag, shots, what))
  wait(2)
end

-- what is compared before and after an action
local function signature()
  local o = id and game.object(id)
  if not o then
    return "gone"
  end
  local ready = {}
  for _, p in ipairs(o.powers or {}) do
    ready[#ready + 1] = string.format("%s=%.1f", p.name, p.ready or 0)
  end
  return string.format("%d,%d|%s|%d|%d|%s|%s|%s|%s", math.floor(o.x / 10), math.floor(o.y / 10), tostring(o.stance),
    math.floor(o.health or 0), o.contained or 0, tostring(o.weapon), tostring(o.selling), tostring(o.reversing),
    table.concat(ready, ";"))
end

local function selected()
  local sel = game.selection()
  return #sel == 1 and sel[1] == id
end

local function select()
  local o = game.object(id)
  if not o then
    return false
  end
  if selected() then
    return true
  end
  clickWorld(o.x, o.y, o.z + 10)
  wait(2)
  return selected()
end

local function near(dx, dy)
  local o = game.object(id)
  return o.x + dx, o.y + dy, o.z
end

local function stop()
  local o = game.object(id)
  if o and not o.structure and selected() then
    key("S")
  end
end

-- --- the actions ------------------------------------------------------------------------------------

local actions = {}

local function action(what, fn)
  actions[#actions + 1] = { what = what, fn = fn }
end

local function aimAt(what)
  -- an aimed order: right-click in tacticalCmdModes (retail 1.12), else legacy left-click
  if not aim.what() then
    return
  end
  local right = (game.tacticalCmdModes and game.tacticalCmdModes()) == true
  local eu = object("eu")
  if what == "forceAttackButton" and eu then
    clickWorld(eu.x, eu.y, eu.z + 10, right)
  else
    local x, y, z = near(110, 70)
    clickWorld(x, y, z, right)
  end
end

local function buttonAction(b)
  action("button:" .. b, function()
    local clip = selection.commandButton(b)
    if not clip or not clip.enabled then
      return "not usable"
    end
    clickUI(clip)
    if AIMED[b] then
      aimAt(b)
      wait(25)
      stop()
    elseif b == "waypointModeButton" then
      local x1, y1, z = near(-90, 80)
      clickWorld(x1, y1, z, true)
      local x2, y2 = near(-90, -80)
      clickWorld(x2, y2, z, true)
      clickUI(selection.commandButton(b))
      wait(25)
      stop()
    else
      wait(10)
    end
    return "clicked"
  end)
end

local function abilityAction()
  action("ability", function()
    local a = selection.ability()
    local b = selection.abilityButton()
    if not a or not b or (a.ready or 0) < 1 or a.usable == false then
      return a and "not ready" or "none"
    end
    clickUI(b)
    wait(2)
    if aim.what() then
      local eu = object("eu")
      if a.target == "object" and eu then
        clickWorld(eu.x, eu.y, eu.z + 10)
      else
        local x, y, z = near(150, 0)
        clickWorld(x, y, z)
      end
    end
    wait(40)
    shot("ability")
    return "used " .. tostring(a.power or a.type)
  end)
end

local function rightAction(t)
  action("right:" .. t, function()
    local x, y, z
    if t == "ground" then
      x, y, z = near(-150, 120)
    elseif t == "water" then
      x, y, z = WATER.x, WATER.y, 0
    else
      local o = object(t)
      if not o then
        return "no " .. t
      end
      x, y, z = o.x, o.y, o.z + 10
    end
    if not clickWorld(x, y, z, true) then
      return "not in the view"
    end
    wait(30)
    if t == "eu" then
      shot("attack")
    end
    stop()
    return "clicked"
  end)
end

local function plan(o)
  action("select", function()
    if not select() then
      return "not selected"
    end
    shot("select")
    return "selected"
  end)
  if o.structure then
    action("produce", function()
      for _, c in ipairs(game.commands(id)) do
        if c.available then
          local b = bar.button(c.name)
          if b then
            clickUI(b)
            wait(15)
            clickUI(b, true)
            wait(5)
            clickUI(b, true)
            wait(5)
            return "made " .. c.name .. ", held, cancelled"
          end
        end
      end
      return "nothing to make"
    end)
    action("rally", function()
      local x, y, z = near(260, 160)
      if not clickWorld(x, y, z, true) then
        return "not in the view"
      end
      wait(5)
      local after = game.object(id)
      return after and after.rallyX and "set" or "none"
    end)
    action("repair", function()
      local b = modebar.button("repairButton")
      if not b then
        return "no button"
      end
      clickUI(b)
      local o2 = game.object(id)
      clickWorld(o2.x, o2.y, o2.z + 10)
      wait(5)
      key("ESC")
      return "clicked"
    end)
    abilityAction()
    action("sell", function()
      local b = modebar.button("sellButton")
      if not b then
        return "no button"
      end
      clickUI(b)
      local o2 = game.object(id)
      clickWorld(o2.x, o2.y, o2.z + 10)
      wait(60)
      key("ESC")
      local after = game.object(id)
      return after and (after.selling and "selling" or "still there") or "sold"
    end)
  else
    for _, t in ipairs(TARGETS) do
      rightAction(t)
    end
    for _, b in ipairs(BASIC) do
      buttonAction(b)
    end
    action("open the advanced orders", function()
      local open = selection.openButton()
      if not open then
        return "no button"
      end
      if not selection.advancedOpen() then
        clickUI(open)
        wait(3)
      end
      return selection.advancedOpen() and "opened" or "still closed"
    end)
    for _, b in ipairs(ADVANCED) do
      buttonAction(b)
    end
    abilityAction()
  end
end

-- --- running them -------------------------------------------------------------------------------------

local function run()
  log("start")
  local o = id and game.object(id)
  if not o then
    log("gone before the start")
    scenario.quit()
    return
  end
  log(string.format("unit %s structure %s", o.template, tostring(o.structure)))
  plan(o)
  for i, a in ipairs(actions) do
    if skip[tostring(i)] then
      log(string.format("skip %d %s", i, a.what))
    elseif not game.object(id) then
      log(string.format("gone %d %s", i, a.what))
    else
      if a.what ~= "select" and a.what ~= "sell" then
        select()
      end
      local before = signature()
      log(string.format("begin %d %s", i, a.what))
      local ok, result = pcall(a.fn)
      wait(5)
      local after = signature()
      log(string.format("end %d %s: %s; changed %s", i, a.what, ok and tostring(result) or ("error " .. tostring(result)),
        before ~= after and "yes" or "no"))
      if aim.what() then
        onMain(aim.cancel)
      end
    end
  end
  log("all done")
  scenario.quit()
end

local co = coroutine.create(run)

local pending = nil   -- what the main thread's call gave, for the coroutine

local function tick(t)
  -- (the interface shown first, outside the coroutine)
  if t < 40 then
    if not ui.screen("tacticalhud") then
      ui.show("tacticalhud", nil, require("hud.tactical"))
    end
    return
  end
  if coroutine.status(co) == "dead" then
    return
  end
  local ok, request = coroutine.resume(co, pending)
  pending = nil
  if not ok then
    scenario.expect(false, "the sweep's script: " .. tostring(request))
  elseif type(request) == "function" then
    local done, result = pcall(request)
    if done then
      pending = result
    else
      log("the interface's call failed: " .. tostring(result))
    end
  end
end

local frames = {}
for t = 20, 2380 do
  frames[t] = tick
end
return frames
