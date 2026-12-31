-- hud/energy.lua -- CustomSageEngine (R7.6): the power meter of the in-game interface, TacticalHUDEnergyMeter, which
-- hud/tactical.lua loads into upperSidebarLayer.upperSidebar.energyMeter.
--
-- The movie: "powerBar" (turned upright) holds "pips", an empty clip the meter fills with 38 "RA3PowerBarPip"s, 5 apart
-- (each "_off", "_red", "_yellow" or "_green"), "button" (its script fits it around the pips, 3 pixels out: as it
-- is, a 100 x 100 square over the radar beside it) and "marker"; the bar is at "_steady", or "_pulse" (it flashes) while
-- the base uses more power than it makes. The scale: 1000, doubled until what is made and what is used both fit;
-- the pips up to the larger of the two are seen, green up to what is made (one fewer when the two fall on the same pip
-- and the base is short), red above; the marker stands at what is used.
--
-- Until the player has made or used any power the movie is as it begins: all the pips seen and green (its Initialize; AEE9E0
-- calls SetValues only when one of the two is not 0). CSE_RA3_ENERGY_FIRST_OLD=1: one pip, as before.
--
-- energy.attach(stage) when the meter is loaded; energy.update() each frame; energy.show(production, consumption).

local helpbox = require("hud.helpbox")   -- (E182 12-07, the interface package) the meter's tooltip
local energy = {}

local PIPS, PIP_WIDTH, PIP_HEIGHT, LOWEST_RANGE = 38, 5, 12, 1000

local s = nil	-- while the meter is there

function energy.attach(stage)
  s = nil
  local bar = stage and stage:child("powerBar")
  local pips = bar and bar:child("pips")
  if not pips then
    return false
  end
  s = { stage = stage, bar = bar, marker = bar:child("marker"), pips = {}, states = {} }
  for i = 0, PIPS - 1 do
    local pip = pips:attach("RA3PowerBarPip", tostring(i))
    if pip then
      pip.x = i * PIP_WIDTH
      pip.y = 0
      pip:gotoAndPlay("_green")
    end
    s.pips[i] = pip
  end
  local button = bar:child("button")
  if button then
    button.x, button.y = -3, -3
    button.scaleX = (2 * 3 + PIPS * PIP_WIDTH) / 100
    button.scaleY = (2 * 3 + PIP_HEIGHT) / 100
    -- CustomSageEngine (E182 12-07, the interface package: PT6-C1; the screenshots 07 / 08, E3) its tooltip: what the base makes and uses
    -- (HelpEnergyMeter), the box's top right at the sidebar's energyMeterHelpSite
    local site = stage.parent and stage.parent:child("energyMeterHelpSite")
    button:on("enter", function()
      helpbox.enter(button, function()
        local spec = helpbox.meterSpec()
        if spec then
          spec.anchor = helpbox.siteAnchor(site)
        end
        return spec
      end)
    end)
    button:on("leave", function()
      helpbox.leave(button)
    end)
  end
  return true
end

local function range(production, consumption)
  local r = LOWEST_RANGE
  while r < math.max(production, consumption) do
    r = r * 2
  end
  return r
end

local function pipIndex(value, r)
  return math.max(0, math.min(PIPS - 1, math.floor(value / r * PIPS)))
end

function energy.show(production, consumption)
  if not s or not s.bar.alive then
    return
  end
  local r = range(production, consumption)
  local made = pipIndex(production, r)
  local used = pipIndex(consumption, r)
  local last = math.max(made, used)
  if made == used and production < consumption then
    made = math.max(made - 1, 0)
  end
  for i = 0, PIPS - 1 do
    local pip = s.pips[i]
    if pip and pip.alive then
      pip.visible = i <= last
      local want = i > made and "_red" or "_green"
      if s.states[i] ~= want then
        s.states[i] = want
        pip:gotoAndPlay(want)
      end
    end
  end
  if s.marker then
    s.marker.x = used * PIP_WIDTH
  end
  local alert = consumption > production and "_pulse" or "_steady"
  if s.alert ~= alert then
    s.alert = alert
    s.bar:gotoAndPlay(alert)
  end
  s.production, s.consumption = production, consumption
end

function energy.update()
  if not s then
    return
  end
  local p = game.player()
  if p and s.production == nil and p.powerProduced == 0 and p.powerConsumed == 0 and game.ownSwitch("CSE_RA3_ENERGY_FIRST_OLD") then
    return   -- (AEE9E0) told nothing while there is neither: as the movie begins, every pip green
  end
  if p and (p.powerProduced ~= s.production or p.powerConsumed ~= s.consumption) then
    energy.show(p.powerProduced, p.powerConsumed)
  end
end

-- (tests) what the meter shows: the pips seen, the green ones, the marker's place, the bar's state
function energy.state()
  if not s then
    return nil
  end
  local seen, green = 0, 0
  for i = 0, PIPS - 1 do
    local pip = s.pips[i]
    if pip and pip.alive and pip.visible then
      seen = seen + 1
      if s.states[i] == "_green" then
        green = green + 1
      end
    end
  end
  return { seen = seen, green = green, marker = s.marker and s.marker.x, alert = s.alert }
end

function energy.detach()
  s = nil
end

return energy
