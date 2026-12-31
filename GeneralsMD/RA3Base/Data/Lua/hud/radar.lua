-- hud/radar.lua -- CustomSageEngine (R7.6): the radar of the in-game interface, TacticalHUDRadar, which hud/tactical.lua loads
-- into upperSidebarLayer.upperSidebar.radar.
--
-- The movie, and what its scripts did (done here):
--   "panel"          hidden until the radar opens. In it the surfaces the game draws on (ig_libHUD's
--                    SimpleRenderingSurface, 100 x 100 boxes): terrainSurface, objectsSurface, shroudSurface,
--                    viewBoxSurface, telestratorSurface; and stages for pings, beacons, objectives, build queues.
--   "coverMC"        the cover: shut at its first frame; "_opening" opens it (it stops at frame 25), "_closing" shuts
--                    it again (it stops at its last frame)
--   "inputShield"    over it all: takes the mouse while the cover is not open
--   "jammedMessage"  shown over the shut cover while the radar is jammed: GUI:RadarJammedMessage with the time left
-- Here the game draws the whole radar on terrainSurface (obj.surface = "radar": W3DRadar's terrain, objects, shroud,
-- events and the view's box, in the map's proportions); the other surfaces and stages are empty for now, hidden. The
-- cover opens when the player has a radar (every player has one from the start; a spy freezes it, low power turns it
-- off) and shuts when he loses it.
-- The mouse on it: the left button moves the view there (held down, the view follows it); aiming something
-- (hud/aim.lua), the click picks that place; the right button sends what is selected there (R10.11: on a building's
-- mark they may get into, into it: an engineer to a tech building in the fog).
--
-- radar.attach(stage); radar.update(ms); radar.detach().
-- For scripts (tests): radar.isOpen(); radar.surface() -> the object the radar is drawn on; radar.toWorld(x, y) ->
-- the map's x, y under a window point of it (nil: outside the map's picture); radar.enterable(ids, x, y) -> the
-- building there that one of the units may get into (R10.11).

local ui = require("ui")
local aim = require("hud.aim")

local radar = {}

local OPENED, SHUT = 25, 48		-- the cover's frames where its opening and its shutting stop
local EMPTY = { "objectsSurface", "shroudSurface", "viewBoxSurface", "telestratorSurface", "bridgeLayerMC",
                "hotSpotLayer", "buildQueueStage", "objectiveStage", "coOpAITargetLayer", "beaconStage", "pingSurface" }

-- (AE76D0, C849D4, E1) the movie's own signs for the radar's events, on its pingSurface: each is played to its label "_loop", over and
-- over from there while the event lasts, then from "_fadeOut" to its end
local PINGS = {	-- the frame its loop ends at (its script goes back to "_loop")
  Generic = 69, Attack = 21, Information = 21, Upgrade = 21, Player = 21, Beacon = 45,
}

-- CustomSageEngine (E262 12-14: the tester's report 4; the movie's data, E2: the cover's picture is the radar's one clip with the factions'
-- frames, "imageMC" while it is shut, new instances "bottomImageMC" / "topImageMC" while it opens or shuts, each new one at its
-- first frame, the Allies'; its own script goes to the faction's, E1) the cover's pictures there now: to the faction's frame
-- (s.skin: hud/tactical.lua's; nil under CSE_RA3_HUD_FRAME_SKIN_OLD=1: left as they are, as before)
local COVER_PICTURES = { "imageMC", "bottomImageMC", "topImageMC" }
local s = nil

local function child(name)
  local o = s and s.root.alive and s.root:find(name)
  return o and o.alive and o or nil
end

function radar.toWorld(x, y)
  local surface = s and child("panel.terrainSurface")
  if not surface then
    return nil
  end
  local x0, y0, x1, y1 = surface:bounds()
  return game.radarToWorld(x, y, x0, y0, x1, y1)
end

-- (R10.11) the structure nearest a place of the map, within MARK (the radar's mark of a building: a few of its pixels)
-- of it, that one of the units may get into; nil when none
local MARK = 90
function radar.enterable(ids, x, y)
  local best, bestD = nil, nil
  for _, id in ipairs(game.objects { x = x, y = y, radius = MARK }) do
    local o = game.object(id)
    if o and o.structure and o.shroud ~= "shrouded" then
      local d = (o.x - x) ^ 2 + (o.y - y) ^ 2
      if not bestD or d < bestD then
        for _, u in ipairs(ids) do
          if game.canEnter(u, id) then
            best, bestD = id, d
            break
          end
        end
      end
    end
  end
  return best
end

local function lookAtMouse()
  local x, y = radar.toWorld(ui.mouse())
  if x then
    game.lookAt(x, y)
  end
end

local function setUp()
  local surface = child("panel.terrainSurface")
  if not surface then
    return
  end
  surface.surface = "radar"
  for _, name in ipairs(EMPTY) do
    local o = child("panel." .. name)
    if o then
      o.visible = false
    end
  end
  local jammed = child("jammedMessage")
  if jammed then
    jammed.visible = false
  end
  surface:on("press", function()
    local x, y = radar.toWorld(ui.mouse())
    if not x then
      return
    end
    if aim.what() and game.tacticalCmdModes and game.tacticalCmdModes() then
      if aim.isOrderMode and aim.isOrderMode() then
        aim.cancel()
      else
        aim.at(x, y)
        return
      end
    elseif aim.what() and game.ruleSwitch and not game.ruleSwitch("CSE_RA3_RADAR_AIM_PAN_OLD") then
      aim.at(x, y)
      return
    end
    s.dragging = true
    game.lookAt(x, y)
  end)
  surface:on("click", function()
    s.dragging = false
  end)
  surface:on("releaseOutside", function()
    s.dragging = false
  end)
  surface:on("rightClick", function()
    local x, y = radar.toWorld(ui.mouse())
    if not x then
      return
    end
    if aim.what() and game.tacticalCmdModes and game.tacticalCmdModes() then
      if aim.isOrderMode and aim.isOrderMode() then
        aim.at(x, y)
      else
        aim.cancel()
      end
      return
    end
    local ids = {}
    local rallyIds = {}
    for _, id in ipairs(game.selection()) do
      local o = game.object(id)
      if o and o.owner == game.localPlayer() then
        if not o.structure then
          ids[#ids + 1] = id
        elseif o.rallies then
          rallyIds[#rallyIds + 1] = id
        end
      end
    end
    if #ids == 0 then
      if #rallyIds > 0 and game.tacticalCmdModes and game.tacticalCmdModes() then
        for _, bid in ipairs(rallyIds) do
          game.rally(bid, x, y)
        end
      end
      return
    end
    -- (R10.11) on a building's mark that they may get into (an engineer: a tech building to take, in the fog too;
    -- infantry: a house to garrison), as the original: they go into it; else they go there
    local target = radar.enterable(ids, x, y)
    if target then
      local enter = {}
      for _, id in ipairs(ids) do
        if game.canEnter(id, target) then
          enter[#enter + 1] = id
        end
      end
      game.select(enter)
      game.enter(target)
      return
    end
    game.select(ids)
    game.move(x, y)
  end)
end

-- the cover, and the panel and the mouse with it
local function cover(open)
  local panel, shield, mc = child("panel"), child("inputShield"), child("coverMC")
  if not panel or not shield or not mc then
    return
  end
  if open ~= s.open then
    s.open = open
    if open then
      panel.visible = true
      mc:gotoAndPlay("_opening")
    else
      shield.visible = true
      mc:gotoAndPlay("_closing")
    end
  end
  if s.skin then   -- (E262 12-14)
    for _, name in ipairs(COVER_PICTURES) do
      local picture = mc:child(name)
      if picture then
        s.skin(picture)
      end
    end
  end
  if open and shield.visible and mc.frame >= OPENED then
    shield.visible = false
  elseif not open and panel.visible and mc.frame >= SHUT then
    panel.visible = false
  end
end

function radar.attach(stage, skin, faction)
  radar.detach()
  if not stage then
    return false
  end
  -- (E262 12-14) skin(obj): the faction's frames for the cover's pictures (cover)
  s = { root = stage, faction = faction, open = false, skin = game.hudFrameSkin and game.hudFrameSkin() and skin or nil }
  setUp()
  local panel = child("panel")
  if panel then
    panel.visible = false
  end
  return true
end

function radar.detach()
  if s then
    for _, ping in pairs(s.pings or {}) do
      if ping.clip.alive then
        ping.clip:remove()
      end
    end
  end
  s = nil
end

local function ownPings()
  return game.radarEvents ~= nil and game.ownSwitch("CSE_RA3_RADAR_PINGS_OLD")
end

-- a point of the window in a stage's own units
local function into(stage, wx, wy)
  local x0, y0, x1, y1 = stage:bounds()
  local lx0, ly0, lx1, ly1 = stage:localBounds()
  if not x0 or not lx0 or x1 - x0 < 1e-3 or y1 - y0 < 1e-3 then
    return nil
  end
  return lx0 + (wx - x0) * (lx1 - lx0) / (x1 - x0), ly0 + (wy - y0) * (ly1 - ly0) / (y1 - y0)
end

local function pings()
  local stage, surface = child("panel.pingSurface"), child("panel.terrainSurface")
  if not stage or not surface or not ownPings() then
    return
  end
  s.pings = s.pings or {}
  stage.visible = not s.movieMode
  local seen = {}
  for _, e in ipairs(game.radarEvents()) do
    local ping = s.pings[e.index]
    if ping and ping.created ~= e.created then
      if ping.clip.alive then
        ping.clip:remove()
      end
      ping = nil
    end
    if not ping then
      local clip = stage:attach("tacticalhudradar:Ping" .. e.type, "ping" .. e.index, 100 + e.index)
      if clip then
        ping = { clip = clip, created = e.created, last = PINGS[e.type], x = e.x, y = e.y }
        s.pings[e.index] = ping
      end
    end
    seen[e.index] = ping ~= nil and not e.fading
  end
  for index, ping in pairs(s.pings) do
    local clip = ping.clip
    if not clip.alive then
      s.pings[index] = nil
    else
      local wx, wy = game.worldToRadar(ping.x, ping.y, surface:bounds())
      local x, y
      if wx then
        x, y = into(stage, wx, wy)
      end
      clip.visible = x ~= nil
      if x then
        clip.x, clip.y = x, y
      end
      if ping.fading then
        if clip.frame >= clip.frames then
          clip:remove()
          s.pings[index] = nil
        end
      elseif not seen[index] then
        ping.fading = true
        clip:gotoAndPlay("_fadeOut")
      elseif clip.frame >= ping.last then
        clip:gotoAndPlay("_loop")
      end
    end
  end
end

-- (12-24; AE5FE0, A7A120, AEF1C0) the radar jammed: "Back Online In: 0:10" by the game's own text, minutes and seconds
local function jammedFor(seconds)
  local mc = child("jammedMessage")
  if not mc or s.jam == seconds then
    return
  end
  s.jam = seconds
  mc.visible = seconds > 0
  local field = seconds > 0 and mc:children()[1]
  local text = field and ui.string("GUI:RadarJammedMessage")
  if text then
    local left = string.format("%d:%02d", seconds // 60, seconds % 60)
    field.text = (text:gsub("%%s", left))
  end
end

function radar.update(ms)
  if not s or not s.root.alive or not game.inGame() then
    return
  end
  local p = game.player()
  -- (Uprising) Yuriko has no radar: the movie's code does not open its cover for her; only films are shown there
  -- the part of the map that is played in has changed: the cover shuts over what the radar showed, then opens on what it shows now
  local waits = game.radarWaits ~= nil and game.radarWaits()
  cover(s.movieMode == true or (not waits and p ~= nil and p.radar == true and s.faction ~= "Yuriko"))
  local panel = child("panel")
  if waits and (s.movieMode or not panel or not panel.visible) then
    game.radarShut()
  end
  pings()
  jammedFor(not s.movieMode and p and p.radarJam or 0)
  if s.dragging then
    if s.open then
      lookAtMouse()
    else
      s.dragging = false
    end
  end
end

function radar.isOpen()
  local shield = child("inputShield")
  return s ~= nil and s.open and shield ~= nil and not shield.visible
end

function radar.surface()
  return child("panel.terrainSurface")
end

function radar.setMovieMode(on)
  if not s then
    return
  end
  s.movieMode = on == true
  local surface = child("panel.terrainSurface")
  if surface then
    surface.surface = s.movieMode and "movie" or "radar"
  end
  if s.movieMode then
    cover(true)
  end
end

return radar
