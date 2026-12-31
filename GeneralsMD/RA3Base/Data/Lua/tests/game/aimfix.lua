-- tests/game/aimfix.lua -- CustomSageEngine (the user's three fixes, 2026-10-28): what tools/ra3/scenarios/hud_aimfix.txt sets
-- up, played with the interface's mouse (windowed):
--   the protocol bar shows the Proton Collider's and the Chronosphere's buttons (their powers are on their buildings;
--   game.playerPowers), not ready until the scenario skips their charge;
--   the Proton Collider: its button, then the ground: it fires (charging again);
--   the Chronosphere: its button, the first click on the Guardian tank (what is taken), still aiming (its second pick,
--   the second cursor), the second click far away: the tank is there;
--   the MCV selected (the real mouse): its ability (the unpack) is aimed at a place (its power's TargetType
--   LOCATION_AND_ANGLE); its button, then the ground 320 away: it drives there and a construction yard stands there.

local ui = require("ui")
local powers = require("hud.powers")
local selection = require("hud.selection")

local PC, CHRONO = "RA3_SpecialPowerParticleCannon", "RA3_SpecialPowerChronosphereObjectSpawn"

local memo = {}

local function center(obj)
  local x0, y0, x1, y1 = obj:bounds()
  return math.floor((x0 + x1) / 2), math.floor((y0 + y1) / 2)
end

-- a click on an interface object, only when the mouse at its middle is over it
local function click(obj)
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
  ui.input.click(x, y)
  return true
end

local function power(name)
  for _, p in ipairs(powers.list()) do
    if p.name == name then
      return p
    end
  end
  return nil
end

-- the view on a place, then a click on the ground there (the aim's click); true once clicked
local function clickGround(x, y)
  if not memo.looking then
    game.lookAt(x, y)
    memo.looking, memo.wait = true, 4
    return false
  end
  if memo.wait > 0 then
    memo.wait = memo.wait - 1
    return false
  end
  memo.looking = nil
  local sx, sy = game.toScreen(x, y)
  if sx then
    ui.input.move(sx, sy)
    ui.input.click(sx, sy)
    return true
  end
  return false
end

local steps = {
  { "the interface is shown; the bar has the Proton Collider and the Chronosphere", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      local names = {}
      for _, p in ipairs(powers.list()) do
        names[#names + 1] = p.name
      end
      memo.log = table.concat(names, " ")
      return powers.button(PC) ~= nil and powers.button(CHRONO) ~= nil
    end, 400 },
  { "their sources are the buildings, not ready yet", function()
      local pc, cs = power(PC), power(CHRONO)
      memo.log = string.format("pc %s %s, cs %s %s", tostring(pc and pc.source), tostring(pc and pc.ready),
                               tostring(cs and cs.source), tostring(cs and cs.ready))
      return pc and cs and pc.source == scenario.unit("pc") and cs.source == scenario.unit("cs") and pc.ready < 1
             and cs.ready < 1 and not powers.button(PC).enabled
    end, 30 },
  { "charged (the scenario): both buttons enabled", function()
      local a, b = powers.button(PC), powers.button(CHRONO)
      return a and b and a.enabled and b.enabled
    end, 900 },
  { "the Proton Collider's button: aiming it", function()
      click(powers.button(PC))
      return powers.aiming() == PC
    end, 60 },
  { "the ground: it fires (charging again)", function()
      if powers.aiming() == PC then
        local o = game.object(scenario.unit("pc"))
        clickGround(o.x + 1100, o.y)
        return false
      end
      local p = power(PC)
      memo.log = p and ("ready " .. p.ready) or "gone"
      return p ~= nil and p.ready < 1
    end, 90 },
  { "the Chronosphere's button: aiming it", function()
      click(powers.button(CHRONO))
      memo.gt = scenario.unit("gt")
      return powers.aiming() == CHRONO
    end, 60 },
  { "the first click on the Guardian tank: still aiming (the second pick)", function()
      local o = game.object(memo.gt)
      if not memo.first then
        if clickGround(o.x, o.y) then
          memo.first = true
          memo.from = { x = o.x, y = o.y }
        end
        return false
      end
      return powers.aiming() == CHRONO
    end, 60 },
  { "the second click far off: the tank is sent there", function()
      if not memo.second then
        memo.to = memo.to or { x = memo.from.x - 500, y = memo.from.y - 250 }
        if clickGround(memo.to.x, memo.to.y) then
          memo.second = true
        end
        return false
      end
      local o = game.object(memo.gt)
      if not o then
        memo.log = "the tank is gone"
        return false
      end
      local d = math.sqrt((o.x - memo.to.x) ^ 2 + (o.y - memo.to.y) ^ 2)
      memo.log = string.format("tank at %.0f,%.0f, %.0f from the place", o.x, o.y, d)
      return d < 120
    end, 300 },
  { "the MCV selected with the mouse", function()
      memo.m1 = memo.m1 or scenario.unit("m1")
      local o = game.object(memo.m1)
      if not memo.looked then
        game.lookAt(o.x, o.y)
        memo.looked, memo.wait = true, 6
        return false
      end
      if memo.wait > 0 then
        memo.wait = memo.wait - 1
        if memo.wait == 3 then
          memo.x, memo.y = game.toScreen(o.x, o.y, o.z + 10)
          ui.input.win32("move", memo.x, memo.y)
          ui.input.win32("leftDown", memo.x, memo.y)
        elseif memo.wait == 1 then
          ui.input.win32("move", memo.x, memo.y)
          ui.input.win32("leftUp", memo.x, memo.y)
        end
        return false
      end
      local sel = game.selection()
      memo.log = #sel .. " selected"
      if #sel ~= 1 or sel[1] ~= memo.m1 then
        memo.looked = nil
        return false
      end
      return true
    end, 150 },
  { "its ability is aimed at a place (TargetType)", function()
      local a = selection.ability()
      memo.log = a and (tostring(a.power) .. " target " .. tostring(a.target)) or "none"
      return a ~= nil and a.target == "position" and selection.abilityButton() ~= nil
    end, 60 },
  { "its button, then the ground 320 away: it drives there and a construction yard stands there", function()
      local o = game.object(memo.m1)
      if not memo.aimed then
        if click(selection.abilityButton()) then
          memo.aimed = true
          memo.spot = { x = o.x - 250, y = o.y + 200 }
        end
        return false
      end
      if not memo.placed then
        if clickGround(memo.spot.x, memo.spot.y) then
          memo.placed = true
        end
        return false
      end
      local yards = game.objects({ template = "AlliedConstructionYard", x = memo.spot.x, y = memo.spot.y, radius = 90 })
      memo.log = string.format("%d yards there; the MCV %s", #yards, o and string.format("at %.0f,%.0f", o.x, o.y) or "gone")
      return #yards >= 1
    end, 900 },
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
for t = 30, 2970, EVERY do
  frames[t] = tick
end
return frames
