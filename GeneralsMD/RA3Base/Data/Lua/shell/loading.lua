-- shell/loading.lua -- OpenCNC (R7.7): the load screen of a skirmish (fem_m_load, Red Alert 3's multiplayer load
-- screen: PREPARE FOR BATTLE), the controller of the screen "fem_m_load", shown while the game loads (main.lua).
--
-- The screen, and what its class (fem_m_load) did, done here: the title bar (its construct event's m_title); the
-- unranked game's box ("unrankedMultiplayerLoadingBox"; the ranked one hidden) with a heading (Player, Team, Army,
-- Progress) and six rows "entry0" .. "entry5": "playerTF", "teamTF", "factionTF", "progressTF" and "loadingbar" (101
-- frames: frame 1 + the percentage); above it the map's picture in a black frame (a MapPreview the game drew: here
-- its picture file, game.loadInfo().preview). The original asked the game for LOAD_INFO (QueryGameEngine) each time it
-- said the load had gone on (FE_UPDATE_LOADSCREEN); here game.loadInfo() every 100 ms. The spinning ring at the bottom
-- plays by itself. More than six players (R7.7: twelve): a second box ("UnrankedMultiplayerLoadingBox", the screen's
-- export) under the first, both moved to fit between the title bar and the bottom bar; the map's picture is not shown
-- then (it would be under them).
--
-- For scripts (tests): loading.rows() -> { { player, team, faction, progress, bar }, ... } (what each row shows, the
-- players' order), loading.boxes() -> the boxes shown, loading.preview() -> the map's picture (its object).

local ui = require("ui")

local loading = {}

local ROWS = 6
local TWO_BOXES = { 238.5, 535.5 }	-- the boxes' middles (each 287 high) for more than six players

local s = nil

local function text(field, value)
  if field and field.kind == "text" then
    field.text = value or ""
  end
end

local function rowsOf(box)
  local rows = {}
  for k = 0, ROWS - 1 do
    local entry = box:child("entry" .. k)
    if entry then
      rows[#rows + 1] = entry
    end
  end
  return rows
end

-- the MapPreview clip (its construct event's _type), anywhere in an object
local function findPreview(obj, depth)
  if depth > 4 then
    return nil
  end
  for _, o in ipairs(obj:children()) do
    if o.kind == "movieclip" then
      local p = o:params()
      if p and p._type == "MapPreview" then
        return o
      end
      local found = findPreview(o, depth + 1)
      if found then
        return found
      end
    end
  end
  return nil
end

local function refresh()
  if not s then
    return
  end
  local info = game.loadInfo()
  local players = info and info.players or {}
  if s.preview and info and info.preview and s.preview.image ~= "file:" .. info.preview then
    s.preview.image = "file:" .. info.preview
  end
  if #players > ROWS and #s.boxes == 1 then
    local second = s.screen:attach("UnrankedMultiplayerLoadingBox", "unrankedMultiplayerLoadingBox2", 70)
    if second then
      second.x = s.boxes[1].x
      s.boxes[1].y, second.y = TWO_BOXES[1], TWO_BOXES[2]
      if s.previewFrame then
        s.previewFrame.visible = false
      end
      s.boxes[2] = second
      for _, entry in ipairs(rowsOf(second)) do
        s.entries[#s.entries + 1] = entry
      end
    end
  end
  s.shown = {}
  for i, entry in ipairs(s.entries) do
    local p = players[i]
    entry.visible = p ~= nil
    if p then
      local team = p.team and p.team > 0 and tostring(p.team) or "-"
      local progress = math.max(0, math.min(100, p.progress or 0))
      text(entry:child("playerTF"), p.name)
      text(entry:child("teamTF"), team)
      text(entry:child("factionTF"), p.faction or "")
      text(entry:child("progressTF"), progress .. "%")
      local bar = entry:child("loadingbar")
      if bar then
        bar:gotoAndStop(progress + 1)
      end
      s.shown[#s.shown + 1] = { player = p.name, team = team, faction = p.faction, progress = progress,
                                bar = bar and bar.frame or nil }
    end
  end
end

function loading.onShow(screen)
  s = { screen = screen, boxes = {}, entries = {}, shown = {} }
  for _, o in ipairs(screen:children()) do
    local p = o.kind == "movieclip" and o:params()
    if p and p.m_title then
      local title = ui.string((p.m_title:gsub("^%$", ""))) or p.m_title
      for _, name in ipairs({ "titleTF", "shadowTF" }) do
        local field = o:child(name)
        if field and field.kind == "text" then
          field.text = name == "titleTF" and (title .. "&Outline") or title
        end
      end
    end
  end
  s.preview = findPreview(screen, 0)
  s.previewFrame = s.preview and s.preview.parent
  local ranked = screen:child("rankedMultiplayerLoadingBox")
  if ranked then
    ranked.visible = false
  end
  local box = screen:child("unrankedMultiplayerLoadingBox")
  if box then
    box.visible = true
    s.boxes[1] = box
    s.entries = rowsOf(box)
  end
  refresh()
  s.timer = ui.every(100, refresh)
end

function loading.onHide(screen)
  if s and s.timer then
    ui.cancel(s.timer)
  end
  s = nil
end

function loading.rows()
  return s and s.shown or {}
end

function loading.boxes()
  return s and s.boxes or {}
end

function loading.preview()
  return s and s.preview
end

return loading
