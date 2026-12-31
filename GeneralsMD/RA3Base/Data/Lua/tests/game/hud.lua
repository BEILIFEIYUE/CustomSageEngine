-- tests/game/hud.lua -- CustomSageEngine (R7.6): the build bar played by clicks, as the player plays it (ui.input: the mouse
-- and the keyboard; never game.* commands). The scenario tools/ra3/scenarios/hud_build.txt runs it, windowed (the
-- clicks on the ground need the view):
--   a power plant started, held, gone on with, built and put down where the yard may build;
--   a refinery started, held and cancelled (its money back);
--   a barracks built, picked up, given up (Esc), picked up again and put down;
--   the infantry tab: two peacekeepers queued (the button says 2), trained;
--   the power meter shows the power made and used;
--   the peacekeepers selected with a box (the game's own mouse input, ui.input.gameDrag), the selection panel's
--   ability (their riot shields up), stances (hold fire, aggressive), a move with the right button, an attack move
--   (its button, then the ground; once more, given up with the right button), one of them clicked alone (its
--   portrait); the radar: open, a click on it moves the view, a right click sends the one selected there;
--   (R7.7) the game's record of what was built and trained (game.postgame: the statistics after a game).
-- What it checks goes to scenario.expect; each step waits for the game (a step that never comes fails). A button is
-- clicked only when the mouse at its middle is over it (as the player sees it: a movie still playing may not show it
-- yet, an opening panel may still cover it).

local ui = require("ui")
local bar = require("hud.commandbar")
local energy = require("hud.energy")
local powers = require("hud.powers")
local experience = require("hud.experience")
local techstore = require("hud.techstore")
local selection = require("hud.selection")
local radar = require("hud.radar")
local aim = require("hud.aim")

local SWEEP_TECH, SWEEP = "PlayerTech_Allied_SatelliteSweep", "RA3_SpecialPowerSatelliteSweep"

local me = game.localPlayer()
local cy = nil
local spot = {}		-- where each building goes
local memo = {}

local function expect(ok, text)
  return scenario.expect(ok, text)
end

local function center(obj)
  local x0, y0, x1, y1 = obj:bounds()
  return (x0 + x1) / 2, (y0 + y1) / 2
end

-- a click on an object of the interface, as the player clicks: only when the mouse, at its middle, is over it (it is
-- shown and nothing covers it; a movie still playing may not show it yet)
local function click(obj, right)
  if not obj or not obj.alive then
    return false
  end
  local x, y = center(obj)
  ui.input.move(x, y)
  local h = ui.hover()
  while h and h.id ~= obj.id do
    h = h.parent
  end
  if not h then
    return false
  end
  if right then
    ui.input.rightClick(x, y)
  else
    ui.input.click(x, y)
  end
  return true
end

-- the same at a point of it
local function clickAt(obj, x, y, right)
  if not obj or not obj.alive then
    return false
  end
  ui.input.move(x, y)
  local h = ui.hover()
  while h and h.id ~= obj.id do
    h = h.parent
  end
  if not h then
    return false
  end
  if right then
    ui.input.rightClick(x, y)
  else
    ui.input.click(x, y)
  end
  return true
end

-- the window point of the radar over a place of the map (its picture is the map scaled: two points of it say how)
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

local function button(name)
  return bar.button(name)
end

-- the yard's construction of a building, or nil
local function entry(name)
  for _, e in ipairs(game.construction(cy)) do
    if e.name == name then
      return e
    end
  end
  return nil
end

-- what a button's number says (nil: nothing)
local function buttonText(name)
  local b = button(name)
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

local function count(template)
  return #game.objects { template = template, owner = me }
end

local function near(template, x, y, radius)
  return #game.objects { template = template, owner = me, x = x, y = y, radius = radius or 40 } > 0
end

-- a place around the yard where it may go (as the logic would take it)
local function findSpot(what)
  local o = game.object(cy)
  for r = 220, 700, 40 do
    for a = 0, 345, 15 do
      local x = o.x + r * math.cos(math.rad(a))
      local y = o.y + r * math.sin(math.rad(a))
      -- (R10.12: where the bar puts it, on the grid, turned as it stands)
      local angle = game.template(what).placementAngle
      x, y = game.snap(what, x, y, angle)
      if game.canPlace(cy, what, x, y, angle) then
        return x, y
      end
    end
  end
  return nil
end

-- --- the steps: { name, fn (true: done), frames it may take } ------------------------------------

local steps = {
  { "the interface is shown", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      cy = scenario.unit("cy")
      -- (12-27) it begins on the selection's tab (0xAF1860, the user's Soviet playtest 20, S11): the structures' by a click
      if bar.selected() ~= 1 then
        click(bar.tab(1))
        return false
      end
      return cy ~= nil and bar.selected() == 1 and button("AlliedPowerPlant") ~= nil
    end, 300 },
  { "the tabs: structures and defences have something to build, the rest not yet", function()
      local p = bar.producers
      return #p(1) == 1 and p(1)[1] == cy and #p(2) == 1 and #p(3) == 0 and #p(4) == 0
    end, 60 },

  -- a protocol bought in the store, its power used from the protocol bar
  { "click: the store button; the store is open", function()
      if not techstore.isOpen() then
        click(experience.storeButton())
      end
      return techstore.isOpen() and techstore.button(SWEEP_TECH) ~= nil
    end, 30 },
  { "the satellite sweep is available, the cryo satellite locked", function()
      local state, canBuy = techstore.state(SWEEP_TECH)
      local cryo = techstore.state("PlayerTech_Allied_CryoSatellite_Rank1")
      memo.log = "sweep " .. tostring(state) .. " " .. tostring(canBuy) .. ", cryo " .. tostring(cryo)
      return state == "available" and canBuy and cryo == "locked"
    end, 30 },
  { "click: the satellite sweep (chosen)", function()
      if techstore.chosen() ~= SWEEP_TECH then		-- (12-27: a second click takes it back)
        click(techstore.button(SWEEP_TECH))
      end
      return techstore.chosen() == SWEEP_TECH
    end, 30 },
  { "click: confirm; it is bought, the store closed", function()
      if techstore.isOpen() then
        click(techstore.confirmButton())
      end
      local bought = false
      for _, pr in ipairs(game.protocols()) do
        bought = bought or (pr.name == SWEEP_TECH and pr.bought)
      end
      return bought and not techstore.isOpen()
    end, 60 },
  { "the protocol bar has the satellite sweep", function()
      scenario.name("sb", game.player().spellBook)
      return powers.button(SWEEP) ~= nil
    end, 60 },
  { "it is ready (the scenario skips its charge): its button is enabled", function()
      local b = powers.button(SWEEP)
      return b ~= nil and b.enabled
    end, 600 },
  { "click: aiming it", function()
      click(powers.button(SWEEP))
      return powers.aiming() == SWEEP
    end, 120 },
  { "Esc: not now", function()
      ui.input.key("ESC", true)
      ui.input.key("ESC", false)
      return powers.aiming() == nil
    end, 30 },
  { "aiming it again, a place in view", function()
      if powers.aiming() ~= SWEEP then
        click(powers.button(SWEEP))
        return false
      end
      local o = game.object(cy)
      -- (12-27) inside the playable area (cy is at y 1275.7 on the southern edge), and two distinct points for 85BC70's ray
      spot.sweep = { x = o.x + 400, y = o.y + 300 }
      return game.lookAt(spot.sweep.x, spot.sweep.y)
    end, 30 },
  { "click the ground there: the sweep goes, the power charges again", function()
      if powers.aiming() then
        local dx = memo.sweepFirst and 120 or 0
        local sx, sy = game.toScreen(spot.sweep.x + dx, spot.sweep.y)
        if sx then
          memo.sweepFirst = not memo.sweepFirst
          ui.input.click(sx, sy)
        end
        return false
      end
      for _, p in ipairs(powers.list()) do
        if p.name == SWEEP then
          return p.ready < 1
        end
      end
      return false
    end, 60 },

  -- the power plant
  { "click: the power plant", function()
      memo.money = game.player().money
      return click(button("AlliedPowerPlant"))
    end, 10 },
  { "it is being built", function()
      local e = entry("AlliedPowerPlant")
      return e ~= nil and e.progress > 0 and game.player().money < memo.money
    end, 120 },
  { "right click: held", function() return click(button("AlliedPowerPlant"), true) end, 10 },
  { "it is held (PAUSE)", function()
      local e = entry("AlliedPowerPlant")
      if e and e.held then
        memo.progress = e.progress
        return buttonText("AlliedPowerPlant") ~= nil
      end
      return false
    end, 120 },
  { "still held a while later", function()
      memo.wait = (memo.wait or 0) + 1
      if memo.wait < 10 then
        return false
      end
      local e = entry("AlliedPowerPlant")
      memo.wait = nil
      return e ~= nil and e.held and e.progress == memo.progress
    end, 60 },
  { "left click: goes on", function() return click(button("AlliedPowerPlant")) end, 10 },
  { "it goes on", function()
      local e = entry("AlliedPowerPlant")
      return e ~= nil and not e.held and e.progress > memo.progress
    end, 120 },
  { "it is built (READY)", function()
      local e = entry("AlliedPowerPlant")
      return e ~= nil and e.ready and buttonText("AlliedPowerPlant") ~= nil
    end, 2400 },
  { "click: picked up", function()
      return click(button("AlliedPowerPlant"))
    end, 30 },
  { "placing it", function()
      local p = bar.placing()
      return p ~= nil and p.name == "AlliedPowerPlant" and p.yard == cy
    end, 30 },
  { "a place for it, in view", function()
      local x, y = findSpot("AlliedPowerPlant")
      if not x then
        return false
      end
      spot.pp = { x = x, y = y }
      return game.lookAt(x, y)
    end, 30 },
  { "click the ground there", function()
      local sx, sy = game.toScreen(spot.pp.x, spot.pp.y)
      if not sx then
        return false
      end
      ui.input.click(sx, sy)
      return true
    end, 30 },
  { "the power plant is there", function()
      return near("AlliedPowerPlant", spot.pp.x, spot.pp.y) and bar.placing() == nil and entry("AlliedPowerPlant") == nil
    end, 120 },
  { "the power meter shows what the base makes and uses", function()
      local p = game.player()
      local st = energy.state()
      return st ~= nil and p.powerProduced > 0 and st.seen > 0 and st.green > 0
             and (st.alert == "_pulse") == (p.powerConsumed > p.powerProduced)
    end, 900 },

  -- the refinery: started, held, cancelled
  { "the power plant is up: the refinery's button is enabled", function()
      local b = button("AlliedRefinery")
      return b ~= nil and b.enabled
    end, 900 },
  { "click: the refinery", function()
      memo.money = game.player().money
      return click(button("AlliedRefinery"))
    end, 30 },
  { "it is being built", function()
      local e = entry("AlliedRefinery")
      return e ~= nil and e.progress > 0
    end, 120 },
  { "right click: held", function() return click(button("AlliedRefinery"), true) end, 10 },
  { "it is held", function()
      local e = entry("AlliedRefinery")
      return e ~= nil and e.held
    end, 120 },
  { "right click again: cancelled", function() return click(button("AlliedRefinery"), true) end, 10 },
  { "it is gone, its money back", function()
      return entry("AlliedRefinery") == nil and game.player().money == memo.money
    end, 120 },

  -- the barracks: Esc gives up placing it once
  { "click: the barracks", function() return click(button("AlliedBarracks")) end, 30 },
  { "the barracks is built", function()
      local e = entry("AlliedBarracks")
      return e ~= nil and e.ready
    end, 3000 },
  { "click: picked up", function()
      click(button("AlliedBarracks"))
      return bar.placing() ~= nil
    end, 30 },
  { "Esc: not now", function()
      ui.input.key("ESC", true)
      ui.input.key("ESC", false)
      local e = entry("AlliedBarracks")
      return bar.placing() == nil and e ~= nil and e.ready
    end, 30 },
  { "picked up again, a place in view", function()
      if not bar.placing() then
        click(button("AlliedBarracks"))
        return false
      end
      local x, y = findSpot("AlliedBarracks")
      if not x then
        return false
      end
      spot.br = { x = x, y = y }
      return game.lookAt(x, y)
    end, 30 },
  { "click the ground there", function()
      local sx, sy = game.toScreen(spot.br.x, spot.br.y)
      if not sx then
        return false
      end
      ui.input.click(sx, sy)
      return true
    end, 30 },
  { "the barracks is there, being put up", function()
      return near("AlliedBarracks", spot.br.x, spot.br.y) and bar.placing() == nil
    end, 120 },

  -- the infantry tab
  { "the infantry tab has a producer", function()
      local p = bar.producers(3)
      memo.barracks = p[1]
      return #p == 1
    end, 900 },
  { "click: the infantry tab", function() return click(bar.tab(3)) end, 10 },
  { "the infantry page is seen", function()
      return bar.selected() == 3 and button("AlliedAntiInfantryInfantry") ~= nil
    end, 60 },
  { "click twice: two peacekeepers", function()
      memo.infantry = count("AlliedAntiInfantryInfantry")
      return click(button("AlliedAntiInfantryInfantry")) and click(button("AlliedAntiInfantryInfantry"))
    end, 30 },
  { "two in the queue (the button says 2)", function()
      return #game.queue(memo.barracks) == 2 and buttonText("AlliedAntiInfantryInfantry") == "2"
    end, 60 },
  { "they are trained", function()
      return count("AlliedAntiInfantryInfantry") >= memo.infantry + 2 and #game.queue(memo.barracks) == 0
    end, 2400 },
  { "back to the structures tab", function()
      click(bar.tab(1))
      return bar.selected() == 1
    end, 30 },

  -- the peacekeepers: selected with a box, their ability, a stance, an attack move, a move (the right button)
  { "the peacekeepers in view", function()
      memo.pks = game.objects { template = "AlliedAntiInfantryInfantry", owner = me }
      if #memo.pks < 2 then
        return false
      end
      local a, b = game.object(memo.pks[1]), game.object(memo.pks[2])
      return game.lookAt((a.x + b.x) / 2, (a.y + b.y) / 2)
    end, 30 },
  { "a box around them with the mouse: both selected", function()
      if not memo.boxed then
        local x0, y0, x1, y1 = 1e9, 1e9, -1e9, -1e9
        for _, id in ipairs(memo.pks) do
          local o = game.object(id)
          local sx, sy = game.toScreen(o.x, o.y, o.z)
          if not sx then
            return false
          end
          x0, y0, x1, y1 = math.min(x0, sx), math.min(y0, sy), math.max(x1, sx), math.max(y1, sy)
        end
        ui.input.gameDrag(x0 - 40, y0 - 50, x1 + 40, y1 + 30)
        memo.boxed = true
        return false
      end
      local selected = {}
      for _, id in ipairs(game.selection()) do
        selected[id] = true
      end
      return selected[memo.pks[1]] and selected[memo.pks[2]] and selection.state() == "_multiUnitSingleType"
    end, 60 },
  { "the selection panel shows their ability (the riot shield)", function()
      local a = selection.ability()
      memo.log = a and (a.command .. " " .. tostring(a.power) .. " " .. tostring(a.state)) or "none"
      return a ~= nil and a.toggle and a.state == 1 and selection.abilityButton() ~= nil
    end, 30 },
  { "click: the ability; both raise their shields", function()
      if not memo.clickedAbility then
        memo.clickedAbility = click(selection.abilityButton())
        return false
      end
      for _, id in ipairs(memo.pks) do
        local up = false
        for _, a in ipairs(game.abilities(id)) do
          up = up or (a.toggle and a.state == 2)
        end
        if not up then
          return false
        end
      end
      return true
    end, 120 },
  { "open the orders panel, click: hold fire", function()
      if not memo.opened then
        memo.opened = click(selection.openButton())
        return false
      end
      click(selection.commandButton("holdFireStanceButton"))
      for _, id in ipairs(memo.pks) do
        if game.object(id).stance ~= "HOLD_FIRE" then
          return false
        end
      end
      return true
    end, 120 },
  { "click: aggressive again", function()
      click(selection.commandButton("aggressiveStanceButton"))
      return game.object(memo.pks[1]).stance == "AGGRESSIVE"
    end, 60 },
  { "nothing aimed: a right click on the ground, they move there", function()
      if not memo.moveTo then
        local o = game.object(memo.pks[1])
        local ux, uy = game.toScreen(o.x, o.y, o.z)
        if aim.what() or not ux then
          return false
        end
        -- open ground (a right click on a building of ours would not be a move; R10.12: nothing near it, the buildings
        -- standing turned, their footprints reach past what is drawn of them)
        for _, d in ipairs({ { 120, 40 }, { -120, 40 }, { 0, 120 }, { 160, -40 }, { -160, -40 }, { 0, -140 } }) do
          local at = game.pick(ux + d[1], uy + d[2])
          local clear = true
          for _, id in ipairs(at.x and game.objects { x = at.x, y = at.y, radius = 90 } or {}) do
            local near = game.object(id)
            clear = clear and not (near and near.structure)
          end
          if at.x and not at.object and clear then
            memo.moveTo = { x = at.x, y = at.y }
            ui.input.gameClick(ux + d[1], uy + d[2], true)
            return false
          end
        end
        return false
      end
      local o = game.object(memo.pks[1])
      memo.log = string.format("at %.0f,%.0f, wanted %.0f,%.0f", o.x, o.y, memo.moveTo.x, memo.moveTo.y)
      return math.abs(o.x - memo.moveTo.x) < 60 and math.abs(o.y - memo.moveTo.y) < 60
    end, 600 },
  { "click: attack move, then the ground; they go", function()
      if not memo.attackTo then
        if aim.what() ~= "attackMove" then
          click(selection.commandButton("attackMoveButton"))
          return false
        end
        local o = game.object(memo.pks[1])
        local ux, uy = game.toScreen(o.x, o.y, o.z)
        local at = ux and game.pick(ux - 120, uy)
        if not at or not at.x then
          return false
        end
        memo.attackTo = { x = at.x, y = at.y }
        if game.tacticalCmdModes and game.tacticalCmdModes() then
          ui.input.rightClick(ux - 120, uy)
        else
          ui.input.click(ux - 120, uy)
        end
        return false
      end
      local o = game.object(memo.pks[1])
      return aim.what() == nil and math.abs(o.x - memo.attackTo.x) < 60 and math.abs(o.y - memo.attackTo.y) < 60
    end, 600 },
  { "attack move again, a right click (the game's mouse): given up", function()
      if not memo.givenUp then
        if aim.what() ~= "attackMove" then
          click(selection.commandButton("attackMoveButton"))
          return false
        end
        local o = game.object(memo.pks[1])
        local ux, uy = game.toScreen(o.x, o.y, o.z)
        if not ux then
          return false
        end
        local cancelRight = not (game.tacticalCmdModes and game.tacticalCmdModes())
        ui.input.gameClick(ux, uy + 60, cancelRight)
        memo.givenUp = true
        return false
      end
      return aim.what() == nil
    end, 60 },
  { "a click on one: it alone selected, its portrait, name and health shown", function()
      if not memo.single then
        -- (where the game picks it: a unit is picked a little above its feet)
        local o = game.object(memo.pks[1])
        local sx, sy = game.toScreen(o.x, o.y, o.z)
        if not sx then
          return false
        end
        local seen = {}
        for _, dy in ipairs({ -8, -16, 0, -24 }) do
          local at = game.pick(sx, sy + dy)
          if at.object == memo.pks[1] then
            ui.input.gameClick(sx, sy + dy)
            memo.single = true
            return false
          end
          local what = at.object and game.object(at.object)
          seen[#seen + 1] = tostring(at.object) .. (what and ("=" .. tostring(what.template)) or "")
        end
        memo.log = string.format("at %d,%d picked %s (%d, %d)", sx, sy, table.concat(seen, " "), memo.pks[1], memo.pks[2])
        return false
      end
      local sel = game.selection()
      local t = game.template("AlliedAntiInfantryInfantry")
      return #sel == 1 and sel[1] == memo.pks[1] and selection.state() == "_singleUnit" and t.portrait ~= nil
             and selection.portrait() == t.portrait and t.displayName ~= "" and selection.name() == t.displayName
             and select(2, selection.health()) == true and selection.health() == 101
    end, 60 },

  -- the radar
  { "the radar: its cover opened, the map drawn on its surface", function()
      local surface = radar.surface()
      return radar.isOpen() and surface ~= nil and surface.surface == "radar" and surface.visible
    end, 300 },
  { "click on the radar: the view goes there", function()
      if not memo.radarAt then
        local x0, y0, x1, y1 = radar.surface():bounds()
        local x, y = x0 + (x1 - x0) * 0.3, y0 + (y1 - y0) * 0.6
        local wx, wy = radar.toWorld(x, y)
        if not wx or not clickAt(radar.surface(), x, y) then
          local h = ui.hover()
          memo.log = string.format("the place there %s,%s; under the mouse %s", tostring(wx), tostring(wy),
                                   tostring(h and h.name))
          return false
        end
        memo.radarAt = { x = wx, y = wy }
        return false
      end
      local c = game.pick(640, 360)
      local mx, my = ui.mouse()
      local rx, ry = radar.toWorld(mx, my)
      memo.log = string.format("view at %s,%s, wanted %.0f,%.0f (aiming %s; the mouse at %s,%s: %s,%s on the radar)",
                               tostring(c.x), tostring(c.y), memo.radarAt.x, memo.radarAt.y, tostring(aim.what()),
                               tostring(mx), tostring(my), tostring(rx), tostring(ry))
      return c.x ~= nil and math.abs(c.x - memo.radarAt.x) < 40 and math.abs(c.y - memo.radarAt.y) < 40
    end, 30 },
  { "right click on the radar: the one selected goes there", function()
      if not memo.radarSent then
        local x, y = radarPoint(memo.moveTo.x, memo.moveTo.y)
        if not x or not clickAt(radar.surface(), x, y, true) then
          return false
        end
        memo.radarSent = true
        return false
      end
      local o = game.object(memo.pks[1])
      memo.log = string.format("at %.0f,%.0f, wanted %.0f,%.0f", o.x, o.y, memo.moveTo.x, memo.moveTo.y)
      return math.abs(o.x - memo.moveTo.x) < 60 and math.abs(o.y - memo.moveTo.y) < 60
    end, 600 },
  { "the view on it (a picture of the end shows it)", function()
      local o = game.object(memo.pks[1])
      return game.lookAt(o.x, o.y)
    end, 10 },
  -- (R7.7) what the game recorded for its statistics (game.postgame: shown after it)
  { "the game's record: the yard, the power plant and the barracks built, the two peacekeepers trained and alive",
    function()
      local pg = game.postgame()
      local mine = nil
      for _, p in ipairs(pg and pg.players or {}) do
        if p["local"] then
          mine = p
        end
      end
      if not mine then
        memo.log = "no record"
        return false
      end
      local st = mine.stats
      memo.log = string.format("structures built %d, units built %d, earned %d, spent %d; %d samples, units now %d, "
                               .. "structures now %d", st.structuresBuilt, st.unitsBuilt, st.moneyEarned, st.moneySpent,
                               #mine.units, mine.units[#mine.units] or -1, mine.structures[#mine.structures] or -1)
      return st.structuresBuilt >= 3 and st.unitsBuilt >= 2 and #mine.units > 10 and mine.units[#mine.units] >= 2
             and mine.structures[#mine.structures] >= 3
    end, 60 },
}

-- --- running them --------------------------------------------------------------------------------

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
  elseif since > (step[3] <= 60 and 4 * step[3] or step[3]) then		-- (12-27: the clips play in real time, the game as fast as it can)
    expect(false, step[1] .. " (not after " .. step[3] .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log = current + 1, 0, nil
  end
  if current > #steps and not memo.reported then
    memo.reported = true
    scenario.log("all steps done at frame " .. t)
  end
end

local frames = {}
for t = 30, 5970, EVERY do
  frames[t] = tick
end
return frames
