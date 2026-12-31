-- tests/game/uibuttons2.lua -- CustomSageEngine (E227 12-11, the third round's UI-2 "the buttons' states": diag/e227; the playtest 12-09
-- issues 8, 13, 14, 15, 18, 20, 36, 42, 44, 45): the build bar (hud/commandbar.lua) and the selection panel's ability button
-- (hud/selection.lua) as the scenario tools/ra3/scenarios/ui_buttons2.txt sets them up (without graphics; the window 1280 x 720;
-- the mouse moved and clicked by ui.input as the player's would; the orders given here are the same in d and o):
--   the yard builds a power plant -> its button grey (disabled, clickDisabled), "1", its clock (Q13); the yard's upgrade
--   (Heightened Clearance) grey: "its queue is busy" (15);
--   a right click on that grey button (the real mouse) -> held; held: in colour, "1", no PAUSE (Q14); the upgrade still grey;
--   the barracks: two Peacekeepers held, an attack dog ordered -> the dog's clock goes on (rules 4: its own entry, 44); the held
--   Peacekeepers' button says "2";
--   (the selections: the scenario's "select" lines) the barracks selected -> no ability in the panel (not its first unit, 20);
--   the refinery selected -> its miner (BuildUnit); one ordered, a right click on the button -> held; again -> taken off (18);
--   the empty Riptide -> its evacuate grey, no clock (Q42); the empty Century bomber -> its paratroopers grey (45);
--   the outpost -> its upgrade's button (Command_PurchaseAlliedTech2, Q36-2), its box the upgrade's (NAME:UpgradeAlliedTech2);
--   the yard selected -> the selection's page (tab 0) usable; shown: one button, the yard's picture, its health bar (Q8); two
--   or several selected: as before (the tab not usable before anything is selected; several selected E0, the coordinator's 12-11 (2)).
-- With CSE_RA3_APT_CLICK_DISABLED_OLD=1 CSE_RA3_UPGRADE_BUTTON_BUSY_OLD=1 (o: tests/game/uibuttons2old.lua sets UIBUTTONS2_OLD):
-- the building's button stays as before (enabled, clickDisabled read false), the yard's upgrade not grey for the busy queue.

local ui = require("ui")
local helpbox = require("hud.helpbox")
local bar = require("hud.commandbar")
local selection = require("hud.selection")

local HEADLESS = game.launch and game.launch().headless
local OLD = rawget(_G, "UIBUTTONS2_OLD") == true

local memo = {}

local function expect(ok, text)
  return scenario.expect(ok, text)
end

local function unit(name)
  return scenario.unit(name)
end

local function centre(obj)
  local x0, y0, x1, y1 = obj:bounds()
  return x0 and (x0 + x1) / 2, x0 and (y0 + y1) / 2
end

local function onTo(obj)
  if not obj or not obj.alive then
    return nil
  end
  local x, y = centre(obj)
  if x then
    ui.input.move(x, y)
  end
  return x, y
end

local function off()
  ui.input.move(640, 300)    -- (the world: nothing of the interface there)
end

local function rightClickOn(obj)
  local x, y = onTo(obj)
  if not x then
    return false
  end
  ui.input.rightClick(x, y)
  return true
end

-- what a build button's number says (nil: nothing)
local function buttonText(b)
  local number = b and b:child("numberText")
  if not number or not number.visible then
    return nil
  end
  for _, c in ipairs(number:children()) do
    if c.kind == "text" then
      return c.text
    end
  end
  return nil
end

local function timerShown(b)
  local t = b and b:child("timerOverlay0")
  return t ~= nil and t.visible, t and t.frame
end

local function entry(cy, name)
  for _, e in ipairs(game.construction(cy)) do
    if e.name == name then
      return e
    end
  end
  return nil
end

local function upgradeCmd(id, part)
  for _, c in ipairs(game.commands(id)) do
    if c.kind == "upgrade" and c.name:find(part) then
      return c
    end
  end
  return nil
end

local function queueOf(id, name)
  local out = {}
  for _, e in ipairs(game.queue(id)) do
    if e.name == name then
      out[#out + 1] = e
    end
  end
  return out
end

-- (the scenario selects them, its "select" lines: the interface's selection; game.select is the logic's group only)
local function selectOnly(name)
  local id = unit(name)
  if memo.selected ~= name then
    memo.selected = name
    off()
  end
  local sel = game.selection()
  return #sel == 1 and sel[1] == id
end

local steps = {
  { "the interface shown (1280 x 720 without graphics)", function()
      if HEADLESS then
        ui.viewport(1280, 720)
      end
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      local tab0 = bar.tab(0)
      memo.log = "tab 0 enabled " .. tostring(tab0 and tab0.enabled) .. ", selected " .. #game.selection()
      -- (nothing selected yet: the selection's tab not usable, as before)
      return bar.tab(1) ~= nil and unit("cy") ~= nil and #game.selection() == 0 and tab0 ~= nil and tab0.enabled == false
    end, 600 },
  { "the power plant being built: grey, '1', its clock (Q13); the yard's upgrade grey (15)", function()
      local cy = unit("cy")
      if not memo.built then
        memo.built = true
        game.build(cy, "AlliedPowerPlant")
        bar.select(1)
        bar.selectProducer(1, cy)
        return false
      end
      local e = entry(cy, "AlliedPowerPlant")
      local b = bar.button("AlliedPowerPlant")
      local c = upgradeCmd(cy, "AlliedTech2")
      local shown, frame = timerShown(b)
      memo.log = string.format("entry %s progress %s; button enabled %s clickDisabled %s text %s timer %s %s; upgrade %s %s",
        tostring(e ~= nil), tostring(e and e.progress), tostring(b and b.enabled), tostring(b and b.clickDisabled), tostring(buttonText(b)),
        tostring(shown), tostring(frame), tostring(c and c.available), tostring(c and c.why))
      if not e or (e.progress or 0) <= 0 or not b or not c then
        return false
      end
      scenario.log("ui_buttons2: " .. memo.log)
      if buttonText(b) ~= "1" or not shown then
        return false
      end
      if OLD then
        return b.enabled == true and b.clickDisabled == false and c.available == true
      end
      return b.enabled == false and b.clickDisabled == true and c.available == false and c.why == "its queue is busy"
    end, 300 },
  { "a right click on it (the real mouse): held", function()
      local cy = unit("cy")
      if not memo.rightClicked then
        memo.rightClicked = rightClickOn(bar.button("AlliedPowerPlant"))
        return false
      end
      local e = entry(cy, "AlliedPowerPlant")
      memo.log = "held " .. tostring(e and e.held)
      return e ~= nil and e.held == true
    end, 60 },
  { "held: in colour, '1', no PAUSE (Q14); the yard's upgrade still grey (15)", function()
      local b = bar.button("AlliedPowerPlant")
      local c = upgradeCmd(unit("cy"), "AlliedTech2")
      memo.log = string.format("enabled %s text %s; upgrade %s %s", tostring(b and b.enabled), tostring(buttonText(b)),
        tostring(c and c.available), tostring(c and c.why))
      if not b or not c or b.enabled ~= true or buttonText(b) ~= "1" then
        return false
      end
      if OLD then
        return c.available == true
      end
      return c.available == false and c.why == "its queue is busy"
    end, 60 },
  { "the barracks: Peacekeepers held, an attack dog ordered: its clock goes on (44), the held ones say 2", function()
      local bk = unit("bk")
      if not memo.barracks then
        memo.barracks = 1
        off()
        game.produce(bk, "AlliedAntiInfantryInfantry", 2)
        return false
      end
      if memo.barracks == 1 then
        if #queueOf(bk, "AlliedAntiInfantryInfantry") < 2 then
          return false
        end
        memo.barracks = 2
        game.hold(bk, "AlliedAntiInfantryInfantry", true)
        game.produce(bk, "AlliedScoutInfantry")
        bar.select(3)
        bar.selectProducer(3, bk)
        return false
      end
      local dog = bar.button("AlliedScoutInfantry")
      local pk = bar.button("AlliedAntiInfantryInfantry")
      local shown, frame = timerShown(dog)
      local held = queueOf(bk, "AlliedAntiInfantryInfantry")
      memo.log = string.format("dog timer %s frame %s; peacekeepers %d held %s text %s", tostring(shown), tostring(frame), #held,
        tostring(held[1] and held[1].held), tostring(buttonText(pk)))
      return shown and (frame or 0) > 3 and held[1] ~= nil and held[1].held == true and buttonText(pk) == "2"
    end, 450 },
  { "the barracks selected: no ability in the panel (20)", function()
      if not selectOnly("bk") then
        return false
      end
      memo.waitBk = (memo.waitBk or 0) + 1
      memo.log = "state " .. tostring(selection.state()) .. " ability " .. tostring(selection.ability() and selection.ability().type)
      return memo.waitBk > 5 and selection.state() == "_singleUnit" and selection.ability() == nil
    end, 900 },
  { "the refinery selected: its miner; one ordered, a right click: held (18)", function()
      local rf = unit("rf")
      if not selectOnly("rf") then
        return false
      end
      local a = selection.ability()
      if not a or a.type ~= "UNIT_BUILD" then
        memo.log = "ability " .. tostring(a and a.type)
        return false
      end
      if not memo.miner then
        memo.miner = a.object
        game.produce(rf, a.object)
        return false
      end
      local q = queueOf(rf, memo.miner)
      if #q == 0 then
        memo.log = "nothing queued"
        return false
      end
      if not memo.rfRight then
        memo.rfRight = rightClickOn(selection.abilityButton())
        return false
      end
      memo.log = "held " .. tostring(q[1].held)
      return q[1].held == true
    end, 900 },
  { "a right click again: taken off (18)", function()
      local rf = unit("rf")
      if not memo.rfRight2 then
        memo.rfRight2 = rightClickOn(selection.abilityButton())
        return false
      end
      local q = queueOf(rf, memo.miner)
      memo.log = "queued " .. #q
      return #q == 0
    end, 60 },
  { "the empty Riptide: its evacuate grey, no clock (Q42)", function()
      if not selectOnly("rt") then
        return false
      end
      local a = selection.ability()
      local b = selection.abilityButton()
      local shown = timerShown(b)
      memo.log = "ability " .. tostring(a and a.type) .. " ready " .. tostring(a and a.ready) .. " enabled " .. tostring(b and b.enabled) ..
                 " timer " .. tostring(shown)
      return a ~= nil and a.type == "EVACUATE" and (a.ready or 0) < 1 and b ~= nil and b.enabled == false and not shown
    end, 900 },
  { "the empty Century bomber: its paratroopers grey (45)", function()
      if not selectOnly("cb") then
        return false
      end
      local a = selection.ability()
      local b = selection.abilityButton()
      memo.log = "ability " .. tostring(a and a.power) .. " ejects " .. tostring(a and a.ejects) .. " usable " .. tostring(a and a.usable) ..
                 " enabled " .. tostring(b and b.enabled)
      return a ~= nil and a.ejects == true and a.usable == false and b ~= nil and b.enabled == false
    end, 900 },
  { "the outpost: its upgrade's button (Q36-2), its box the upgrade's", function()
      if not selectOnly("op") then
        return false
      end
      local a = selection.ability()
      if not a or a.type ~= "UPGRADE" then
        memo.log = "ability " .. tostring(a and a.type)
        return false
      end
      if not memo.opHover then
        memo.opHover = onTo(selection.abilityButton()) ~= nil
        scenario.log("ui_buttons2: the outpost's button: " .. tostring(a.upgrade) .. " ready " .. tostring(a.ready))
        return false
      end
      local spec = helpbox.shown()
      memo.log = "upgrade " .. tostring(a.upgrade) .. " box " .. tostring(spec and spec.title)
      return a.upgrade:find("AlliedTech2") ~= nil and spec ~= nil and spec.kind == "object" and
             spec.title == ui.string("NAME:UpgradeAlliedTech2")
    end, 900 },
  { "the yard selected: the selection's page usable, its yard with its picture and health bar (Q8)", function()
      local cy = unit("cy")
      if not selectOnly("cy") then
        return false
      end
      local tab = bar.tab(0)
      if not memo.page0 then
        if not (tab and tab.enabled) then
          memo.log = "tab 0 enabled " .. tostring(tab and tab.enabled)
          return false
        end
        memo.page0 = bar.select(0)
        return false
      end
      local buttons, ids = bar.chosen()
      local b = buttons[1]
      local pic = b and b:child("image")
      local health = b and b:child("healthBar")
      local t = game.template("AlliedConstructionYard")
      memo.log = string.format("buttons %d, id %s, image %s (want %s), health %s %s", #buttons, tostring(ids[1]), tostring(pic and pic.image),
        tostring(t and t.image), tostring(health and health.visible), tostring(health and health.frame))
      return #buttons == 1 and ids[1] == cy and pic ~= nil and t ~= nil and pic.image == t.image and health ~= nil and health.visible
    end, 900 },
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
    expect(false, step[1] .. ": " .. tostring(done))
    current, since, memo.log = current + 1, 0, nil
  elseif done then
    expect(true, step[1])
    if not HEADLESS and game.snapshot then
      game.snapshot(string.format("buttons2_%02d", current))
    end
    current, since, memo.log = current + 1, 0, nil
  elseif since > step[3] then
    expect(false, step[1] .. " (not after " .. step[3] .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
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
