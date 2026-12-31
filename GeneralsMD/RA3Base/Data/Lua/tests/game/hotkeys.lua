-- tests/game/hotkeys.lua -- CustomSageEngine (R11.3): Red Alert 3's keys (its DefaultHotKeys, GameClient/RA3HotKeys.h), each
-- pressed as the keyboard gives it (ui.input.gameKey: a raw key message on the game's message stream, the interface
-- first, then the engine's key map), as the scenario tools/ra3/scenarios/hotkeys.txt sets it up (windowed): the local
-- player's two Guardian tanks (gt1, gt2), three peacekeepers (pk1..pk3), an engineer (en), two ore collectors (m1, m2),
-- a peacekeeper far away (far), a barracks (rax), a power plant, the construction yard (yd), a Surveillance Sweep.
--   the engine's: Q (all of the map), W (matching units), CTRL / SHIFT with 1 (a group made,
--   added), 1 (selected), X (scatter), ALT with 1 (the view over the group), CTRL with J, J (a view's bookmark), H (the
--   home base), KP8 held (zoom), KP5 (the view reset);
--   the interface's: T, E (the build bar's pages), F1 (its first button), Z, C (sell, repair), ALT with Q (the first
--   protocol), ` (the protocol store), N (the next ore collector), SHIFT with SPACE (every health bar), TAB (the next
--   subgroup), F (the ability: the Guardian's target painter, a toggle), END (the interface hidden), CTRL with R (a rally
--   point).
-- What it checks goes to scenario.expect.

local ui = require("ui")
local aim = require("hud.aim")
local selection = require("hud.selection")
local commandbar = require("hud.commandbar")
local commandmodebar = require("hud.commandmodebar")
local powers = require("hud.powers")
local techstore = require("hud.techstore")

local memo = {}

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

-- a key pressed and let go (both messages at once: the next frame takes them in order)
local function press(key, mods)
  mods = mods or {}
  ui.input.gameKey(key, true, mods.ctrl, mods.alt, mods.shift)
  ui.input.gameKey(key, false, mods.ctrl, mods.alt, mods.shift)
end

-- the selection is exactly these units
local function selectionIs(names)
  local want = {}
  for _, n in ipairs(names) do
    local id = scenario.unit(n)
    if not id then
      return false
    end
    want[id] = true
  end
  local sel = game.selection()
  local got = 0
  for _, id in ipairs(sel) do
    if not want[id] then
      return false
    end
    got = got + 1
  end
  return got == #names
end

local function selectionHas(name)
  local id = scenario.unit(name)
  for _, s in ipairs(game.selection()) do
    if s == id then
      return true
    end
  end
  return false
end

local function shown()
  local parts = {}
  for _, id in ipairs(game.selection()) do
    local o = game.object(id)
    parts[#parts + 1] = o and o.template or tostring(id)
  end
  return #parts .. " selected: " .. table.concat(parts, ", ")
end

-- how far a point of the map is from the middle of the window (nil: not in the view)
local function offCentre(x, y)
  local sx, sy = game.toScreen(x, y)
  if not sx then
    return nil
  end
  local w, h = ui.viewport()
  return math.sqrt((sx - w / 2) ^ 2 + (sy - h / 2) ^ 2)
end

-- how long 200 of the map along x looks on the screen at a place (the zoom)
local function screenLength(x, y)
  local ax, ay = game.toScreen(x, y)
  local bx, by = game.toScreen(x + 200, y)
  if not ax or not bx then
    return nil
  end
  return math.sqrt((bx - ax) ^ 2 + (by - ay) ^ 2)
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

local function select(key, name)
  local o = unit(name)
  if not o then
    error("no " .. name)
  end
  if not worldClick(key, o.x, o.y, o.z + 10) then
    return false
  end
  memo.log = shown()
  return selectionIs({ name })
end

-- a step that presses a key once, then waits for what it does: check() true
local function keyStep(key, mods, check, before)
  return function()
    if not memo[key] then
      if before and not before() then
        return false
      end
      press(mods and mods.key or key, mods)
      memo[key] = true
      return false
    end
    return check()
  end
end

-- the view over a place, a few ticks given to it
local function lookStep(key, x, y)
  if not memo[key] then
    game.lookAt(x, y)
    memo[key] = 3
    return false
  end
  memo[key] = memo[key] - 1
  return memo[key] <= 0
end

local steps = {
  { "the interface is shown, the keys read from DefaultHotKeys", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      local keys = game.hotKeys()
      memo.log = #keys .. " keys; Q " .. tostring(game.hotKey("Q")) .. ", CTRL held " ..
        tostring(game.hotKey("LCTRL")) .. ", ALT with Q " .. tostring(game.hotKey("Q", false, true))
      return ui.screen("tacticalhud") ~= nil and unit("gt1") ~= nil and #keys > 100 and
        game.hotKey("Q") == "SelectAll" and game.hotKey("LCTRL") == "ForceAttack" and
        game.hotKey("Q", false, true) == "PlayerPowerButtonSlot1"
    end, 300 },
  -- the engine's keys
  { "Q: all of the map, the one far away too (not the engineer, the ore collectors, the buildings)",
    keyStep("selAll", { key = "Q" }, function()
      memo.log = shown()
      return selectionIs({ "gt1", "gt2", "pk1", "pk2", "pk3", "far" })
    end, function()
      local g = unit("gt1")
      return lookStep("lookAll", g.x, g.y)
    end), 90 },
  { "Q again: the same", keyStep("selAll2", { key = "Q" }, function()
      memo.log = shown()
      return selectionHas("far") and selectionHas("gt1") and not selectionHas("en") and not selectionHas("m1")
    end), 90 },
  { "a Guardian alone (a left click)", function() return select("selGt1", "gt1") end, 120 },
  { "W: the other Guardian too (the matching units)", keyStep("matching", { key = "W" }, function()
      memo.log = shown()
      return selectionIs({ "gt1", "gt2" })
    end), 90 },
  { "CTRL with 1: group 1", keyStep("create1", { key = "1", ctrl = true }, function() return true end), 30 },
  { "a peacekeeper alone", function() return select("selPk1", "pk1") end, 120 },
  { "1: group 1 selected (both Guardians)", keyStep("select1", { key = "1" }, function()
      memo.log = shown()
      return selectionIs({ "gt1", "gt2" })
    end), 90 },
  { "the peacekeeper again", function() return select("selPk1b", "pk1") end, 120 },
  { "SHIFT with 1: group 1 added to it", keyStep("add1", { key = "1", shift = true }, function()
      memo.log = shown()
      return selectionIs({ "pk1", "gt1", "gt2" })
    end, function()
      memo.since = memo.since or os.time()	-- (not within a double click's time of the 1 before: that shows the group)
      return os.time() - memo.since >= 2
    end), 600 },
  { "X: they scatter", keyStep("scatter", { key = "X" }, function()
      local moved = 0
      for _, n in ipairs({ "pk1", "gt1", "gt2" }) do
        local o, was = unit(n), memo.at[n]
        moved = math.max(moved, math.sqrt((o.x - was.x) ^ 2 + (o.y - was.y) ^ 2))
      end
      memo.log = string.format("moved %.0f at most", moved)
      return moved > 15
    end, function()
      memo.at = {}
      for _, n in ipairs({ "pk1", "gt1", "gt2" }) do
        local o = unit(n)
        memo.at[n] = { x = o.x, y = o.y }
      end
      return true
    end), 150 },
  { "ALT with 1: the view over group 1", keyStep("view1", { key = "1", alt = true }, function()
      local g = unit("gt1")
      local d = offCentre(g.x, g.y)
      memo.log = "the Guardian " .. tostring(d and math.floor(d)) .. " from the middle"
      return d ~= nil and d < 200
    end, function()
      local f = unit("far")
      return lookStep("lookFar", f.x, f.y)
    end), 60 },
  -- the view's bookmark: saved over the far peacekeeper, gone to again from the Guardians
  { "CTRL with J: the view saved (over the far one)", keyStep("saveJ", { key = "J", ctrl = true }, function()
      local f = unit("far")
      memo.savedOff = offCentre(f.x, f.y)
      return memo.savedOff ~= nil
    end, function()
      local f = unit("far")
      return lookStep("lookFar2", f.x, f.y)
    end), 30 },
  { "J: the view saved again (the far one where it was then)", keyStep("gotoJ", { key = "J" }, function()
      local f = unit("far")
      local d = offCentre(f.x, f.y)
      memo.log = "the far one " .. tostring(d and math.floor(d)) .. " from the middle, " ..
        tostring(memo.savedOff and math.floor(memo.savedOff)) .. " when it was saved"
      return d ~= nil and math.abs(d - memo.savedOff) < 20
    end, function()
      local g = unit("gt1")
      return lookStep("lookGt", g.x, g.y)
    end), 60 },
  { "H: the view over the home base", keyStep("home", { key = "H" }, function()
      local y = unit("yd")
      local d = y and offCentre(y.x, y.y)
      memo.log = "the construction yard " .. tostring(d and math.floor(d)) .. " from the middle"
      return d ~= nil and d < 150
    end, function()
      local f = unit("far")
      return lookStep("lookFar3", f.x, f.y)
    end), 60 },
  { "KP8 held: the view zooms in", function()
      local y = unit("yd")
      if not memo.zoom then
        memo.zoom = { before = screenLength(y.x, y.y), wait = 20 }
        ui.input.gameKey("KP8", true)
        return false
      end
      memo.zoom.wait = memo.zoom.wait - 1
      if memo.zoom.wait > 0 then
        return false
      end
      if not memo.zoom.up then
        ui.input.gameKey("KP8", false)
        memo.zoom.up = true
        return false
      end
      local now = screenLength(y.x, y.y)
      memo.log = string.format("200 long: %s before, %s now", tostring(memo.zoom.before), tostring(now))
      return memo.zoom.before and now and now > memo.zoom.before * 1.05
    end, 120 },
  { "KP5: the view reset", keyStep("reset", { key = "KP5" }, function()
      local y = unit("yd")
      local now = screenLength(y.x, y.y)
      memo.log = string.format("200 long: %s at first, %s now", tostring(memo.zoom.before), tostring(now))
      return now ~= nil and math.abs(now - memo.zoom.before) < memo.zoom.before * 0.05
    end), 90 },
  -- the interface's keys
  { "T: the infantry's page; F1: its first button (a unit queued at the barracks)", function()
      if not memo.pageT then
        press("T")
        memo.pageT = 1
        return false
      end
      if memo.pageT == 1 then
        if commandbar.selected() ~= 3 then
          memo.log = "page " .. tostring(commandbar.selected())
          return false
        end
        press("F1")
        memo.pageT = 2
        return false
      end
      local q = game.queue(scenario.unit("rax"))
      memo.log = "page " .. tostring(commandbar.selected()) .. ", queued " .. #q
      return #q > 0
    end, 120 },
  { "E: the main buildings' page", keyStep("pageE", { key = "E" }, function()
      memo.log = "page " .. tostring(commandbar.selected())
      return commandbar.selected() == 1
    end), 60 },
  { "Z: the sell mode; Z again: off; C: the repair mode; ESC: off", function()
      if not memo.modes then
        press("Z")
        memo.modes = 1
        return false
      end
      if memo.modes == 1 then
        memo.sell = commandmodebar.mode()
        press("Z")
        memo.modes = 2
        return false
      elseif memo.modes == 2 then
        memo.off = commandmodebar.mode()
        press("C")
        memo.modes = 3
        return false
      elseif memo.modes == 3 then
        memo.repair = commandmodebar.mode()
        press("ESC")
        memo.modes = 4
        return false
      end
      memo.log = string.format("Z %s, Z %s, C %s, ESC %s", tostring(memo.sell), tostring(memo.off),
        tostring(memo.repair), tostring(commandmodebar.mode()))
      return memo.sell == "sell" and memo.off == nil and memo.repair == "repair" and commandmodebar.mode() == nil
    end, 60 },
  { "ALT with Q: the first protocol aimed (Surveillance Sweep); ESC gives it up", function()
      local list = powers.list()
      if not memo.power then
        if not list[1] or (list[1].ready or 0) < 1 then
          memo.log = list[1] and ("ready " .. tostring(list[1].ready)) or "no protocol on the bar"
          return false
        end
        press("Q", { alt = true })
        memo.power = 1
        return false
      end
      if memo.power == 1 then
        memo.aimed = powers.aiming()
        press("ESC")
        memo.power = 2
        return false
      end
      memo.log = "aimed " .. tostring(memo.aimed) .. ", then " .. tostring(powers.aiming())
      return memo.aimed ~= nil and memo.aimed == list[1].name and powers.aiming() == nil
    end, 300 },
  { "`: the protocol store open; ` again: closed", function()
      if not memo.store then
        press("TICK")
        memo.store = 1
        return false
      end
      if memo.store == 1 then
        memo.open = techstore.isOpen()
        press("TICK")
        memo.store = 2
        return false
      end
      memo.log = "open " .. tostring(memo.open) .. ", then " .. tostring(techstore.isOpen())
      return memo.open == true and not techstore.isOpen()
    end, 60 },
  { "N: an ore collector selected, the view over it; N again: the other", function()
      if not memo.cycle then
        press("N")
        memo.cycle = 1
        return false
      end
      local sel = game.selection()
      if memo.cycle == 1 then
        memo.first = #sel == 1 and sel[1] or nil
        press("N")
        memo.cycle = 2
        return false
      end
      local second = #sel == 1 and sel[1] or nil
      local m1, m2 = scenario.unit("m1"), scenario.unit("m2")
      local o = second and game.object(second)
      local d = o and offCentre(o.x, o.y)
      memo.log = string.format("first %s, then %s (m1 %s, m2 %s), %s from the middle", tostring(memo.first),
        tostring(second), tostring(m1), tostring(m2), tostring(d and math.floor(d)))
      return memo.first ~= nil and second ~= nil and memo.first ~= second and
        (memo.first == m1 or memo.first == m2) and (second == m1 or second == m2) and d ~= nil and d < 120
    end, 60 },
  { "SHIFT with SPACE: every health bar; again: off", function()
      if not memo.bars then
        press("SPACE", { shift = true })
        memo.bars = 1
        return false
      end
      if memo.bars == 1 then
        memo.on = game.hotKeyState().allHealthBars
        if memo.on and not memo.shot then
          memo.shot = true
          game.snapshot("hotkeys_healthbars")
        end
        press("SPACE", { shift = true })
        memo.bars = 2
        return false
      end
      memo.log = "on " .. tostring(memo.on) .. ", then " .. tostring(game.hotKeyState().allHealthBars)
      return memo.on == true and game.hotKeyState().allHealthBars == false
    end, 60 },
  -- two kinds selected: the engineer as group 3, added to a Guardian
  { "the engineer alone", function() return select("selEn", "en") end, 120 },
  { "CTRL with 3: group 3", keyStep("create3", { key = "3", ctrl = true }, function() return true end), 30 },
  { "a Guardian alone again", function() return select("selGt1b", "gt1") end, 120 },
  { "SHIFT with 3: the engineer added; the subgroups the Guardian's, then the engineer's (SubGroupPriority)",
    keyStep("add3", { key = "3", shift = true }, function()
      local kinds, at = selection.subgroups()
      memo.log = shown() .. "; subgroups " .. table.concat(kinds, ", ") .. " at " .. tostring(at)
      return selectionIs({ "gt1", "en" }) and #kinds == 2 and kinds[1] == unit("gt1").template and
        kinds[2] == unit("en").template and at == 1
    end), 90 },
  { "TAB: the engineer's subgroup; SHIFT with TAB: the Guardian's again", function()
      if not memo.tab then
        press("TAB")
        memo.tab = 1
        return false
      end
      if memo.tab == 1 then
        local _, at = selection.subgroups()
        memo.next = at
        press("TAB", { shift = true })
        memo.tab = 2
        return false
      end
      local _, at = selection.subgroups()
      memo.log = "TAB " .. tostring(memo.next) .. ", SHIFT with TAB " .. tostring(at)
      return memo.next == 2 and at == 1
    end, 60 },
  -- (the Guardian's ability is a toggle, its target painter: F turns it on, F again off; an aimed one would wait for a
  -- click: ESC)
  { "F: the Guardian's ability used (its toggle on); F again: off", function()
      local a = selection.ability()
      if not memo.ability then
        if not a or (a.ready or 0) < 1 then
          memo.log = a and ("not ready: " .. tostring(a.ready)) or "no ability shown"
          return false
        end
        memo.abilityName, memo.abilityState = a.power, a.state or 1
        press("F")
        memo.ability = 1
        return false
      end
      if memo.ability == 1 then
        if aim.what() then
          memo.abilityAimed = aim.what()
          press("ESC")
          memo.ability = 3
          return false
        end
        if not a or (a.state or 1) == memo.abilityState then
          memo.log = "ability " .. tostring(memo.abilityName) .. ", state still " .. tostring(a and a.state)
          return false
        end
        memo.abilityOn = a.state
        -- (usable again first: as its button, F does nothing while it is not)
        if (a.ready or 0) < 1 or a.usable == false then
          memo.log = "on, waiting until it is usable again: " .. tostring(a.ready)
          return false
        end
        press("F")
        memo.ability = 2
        return false
      end
      if memo.ability == 3 then
        memo.log = "aimed " .. tostring(memo.abilityAimed) .. ", then " .. tostring(aim.what())
        return memo.abilityAimed == memo.abilityName and aim.what() == nil
      end
      memo.log = "ability " .. tostring(memo.abilityName) .. ": state " .. tostring(memo.abilityState) .. ", F " ..
        tostring(memo.abilityOn) .. ", F " .. tostring(a and a.state)
      return a ~= nil and (a.state or 1) == memo.abilityState
    end, 600 },
  { "END: the interface hidden; END again: shown", function()
      local hud = ui.screen("tacticalhud")
      if not memo.hudKey then
        press("END")
        memo.hudKey = 1
        return false
      end
      if memo.hudKey == 1 then
        memo.hidden = not hud.visible
        press("END")
        memo.hudKey = 2
        return false
      end
      memo.log = "hidden " .. tostring(memo.hidden) .. ", then shown " .. tostring(hud.visible)
      return memo.hidden == true and hud.visible == true
    end, 60 },
  { "the barracks alone", function() return select("selRax", "rax") end, 120 },
  { "CTRL with R, a click on the ground: its rally point there", function()
      local b = unit("rax")
      if not memo.rally then
        press("R", { ctrl = true })
        memo.rally = 1
        return false
      end
      if memo.rally == 1 then
        memo.rallyAim = aim.what()
        if memo.rallyAim ~= "rallyPoint" then
          error("not aiming a rally point: " .. tostring(memo.rallyAim))
        end
        memo.rally = 2
        memo.rallyAt = { x = b.x + 220, y = b.y + 160, z = b.z }
      end
      if memo.rally == 2 then
        if not worldClick("rallyClick", memo.rallyAt.x, memo.rallyAt.y, memo.rallyAt.z, game.tacticalCmdModes and game.tacticalCmdModes()) then
          return false
        end
        memo.rally = 3
        return false
      end
      local o = unit("rax")
      local d = o.rallyX and math.sqrt((o.rallyX - memo.rallyAt.x) ^ 2 + (o.rallyY - memo.rallyAt.y) ^ 2)
      memo.log = "rally " .. tostring(o.rallyX) .. ", " .. tostring(d and math.floor(d)) .. " from the click"
      return d ~= nil and d < 40 and selectionIs({ "rax" })
    end, 120 },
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
for t = 30, 2370, EVERY do
  frames[t] = tick
end
return frames
