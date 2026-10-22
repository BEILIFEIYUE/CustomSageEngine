-- hud/experience.lua -- OpenCNC (R7.6): the experience panel of the in-game interface, TacticalHUDExperiencePanel,
-- which hud/tactical.lua loads into main.expPanel: the player's rank meter, the threat meter, and the button of the
-- protocol store with the protocol points to spend.
--
-- The movie, and what its scripts did (done here):
--   "playerExperienceMeter"    frames 1..25: how far to the next rank (frame floor(progress * 24) + 1)
--   "threatMeter"              14 pips ("meter.0" .. "meter.13"): the ones below threat * 14 seen (threat: of its
--                              most, 0..1); "meterMask" hidden
--   "playerTechStoreButton"    "techPoints" at "_<points>" ("_0" .. "_10"); "flashyThingy" while there are points
--                              to spend. A click opens the store (hud/techstore.lua).
--
-- experience.attach(stage, onStore); experience.update(); experience.detach(); experience.storeButton() (tests).

local experience = {}

local THREAT_PIPS, RANK_FRAMES = 14, 24

local s = nil

function experience.attach(stage, onStore)
  experience.detach()
  if not stage then
    return false
  end
  s = { stage = stage, meter = stage:child("playerExperienceMeter"), threat = stage:child("threatMeter"),
        store = stage:child("playerTechStoreButton") }
  local mask = s.threat and s.threat:child("meterMask")
  if mask then
    mask.visible = false
  end
  if s.store then
    s.store:on("click", function()
      if onStore then
        onStore()
      end
    end)
  end
  return true
end

function experience.detach()
  s = nil
end

local function showThreat(value)
  local meter = s.threat and s.threat:child("meter")
  if not meter then
    return
  end
  local n = math.max(0, math.min(THREAT_PIPS, math.floor(value * THREAT_PIPS)))
  for i = 0, THREAT_PIPS - 1 do
    local pip = meter:child(tostring(i))
    if pip then
      pip.visible = i < n
    end
  end
end

function experience.update()
  if not s or not s.stage.alive or not game.inGame() then
    return
  end
  local p = game.player()
  if not p then
    return
  end
  local progress = p.rankPointsNext and p.rankPointsNext > 0 and math.min(1, p.rankPoints / p.rankPointsNext) or 1
  if s.meter and s.progress ~= progress then
    s.progress = progress
    s.meter:gotoAndStop(math.floor(progress * RANK_FRAMES) + 1)
  end
  local threat = p.threatMax and p.threatMax > 0 and math.max(0, math.min(1, (p.threat or 0) / p.threatMax)) or 0
  if s.threatShown ~= threat then
    s.threatShown = threat
    showThreat(threat)
  end
  local points = math.max(0, math.min(10, p.protocolPoints or 0))
  if s.store and s.points ~= points then
    s.points = points
    local digits = s.store:child("techPoints")
    if digits then
      digits:gotoAndPlay("_" .. points)
    end
    local flash = s.store:child("flashyThingy")
    if flash then
      flash.visible = points > 0
    end
  end
end

function experience.storeButton()
  return s and s.store
end

return experience
