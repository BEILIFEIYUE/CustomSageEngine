-- shell/engagingload.lua -- CustomSageEngine: Red Alert 3 EngagingContent Map Load Screen (feg_m_load),
-- controller of "feg_m_load" for Solo Skirmish, Tutorial, and Campaign Missions.
--
-- Screen structure & behaviour (matching original feg_m_load + EngagingContent.xml / EngagingContentCommon.xml):
--   - Stage 1365 x 768, spinning ring animation at depth 8 (plays automatically)
--   - Right artwork RenderImage clip (depth 5, _imageMap = "EngagingContentImage", 750 x 596):
--       displays OnDemandTextureImage:<ImageId> (e.g. "LoadScreen_Soviet_Oleg", "LoadScreen_Allied_Giles", etc.)
--   - Top title text fields:
--       depth 14 (black shadow, Red Alert 44pt) & depth 16 (gold 0xF4B162 &Outline, Red Alert 44pt): ECS:<TitleId>
--   - Left lore / gameplay tip box:
--       depth 17 (gold 0xF4B162 &Outline, Lucida Sans Unicode 16pt, multiline wordwrap): ECS:<DescId>
--   - Bottom prompt text fields:
--       depth 15 (black shadow, Red Alert 30pt) & depth 18 (gold 0xF4B162 &Outline, Red Alert 30pt): APT:LOADSCREENPROMPT
--   - 64 progress pips ("pip0" at depth 19 + "pip1".."pip63" duplicated at +10px horizontal spacing):
--       lit count = floor((progress / 100) * 64).
--
-- Supports both live engine loading (game.loadInfo() for Skirmish & Tutorial) and front-end simulated loading
-- ({ simulated = true, mapName = ..., durationMs = ..., returnTo = "main" } for Campaign UI).
--
-- For scripts (tests): engagingload.state(), engagingload.ui(), engagingload.pips(), engagingload.rows(),
-- engagingload.setProgress(pct), engagingload.nextSlide().

local ui = require("ui")

local engagingload = {}

local PIP_COUNT = 64
local PIP_SPACING = 10
local LEVEL_OFFSET = 5
local DYNAMIC_DEPTH_BASE = 16384
local SLIDE_INTERVAL_MS = 8000
local DEFAULT_SIM_DURATION_MS = 1600
local DEFAULT_SIM_HOLD_MS = 250

local s = nil

local function trimLeadingSpace(str)
  local out = tostring(str or ""):gsub("^%s+", "")
  while out:sub(1, 3) == "\227\128\128" do
    out = out:sub(4):gsub("^%s+", "")
  end
  return (out:gsub("%s+$", ""))
end

local function fetchText(key)
  local clean = (key or ""):gsub("^%$", "")
  local val = ui.string(clean)
  if not val and not clean:find(":", 1, true) then
    val = ui.string("ECS:" .. clean) or ui.string("APT:" .. clean)
  end
  return trimLeadingSpace(val or clean)
end

local function setText(field, value, outlined)
  if field and field.alive and field.kind == "text" then
    local clean = trimLeadingSpace(value)
    if clean == "" then
      field.text = ""
    else
      field.text = outlined and (clean .. "&Outline") or clean
    end
  end
end

local function findImageClip(screen)
  for _, o in ipairs(screen:children()) do
    if o.kind == "movieclip" then
      local p = o:params()
      if p and (p._imageMap == "EngagingContentImage" or p._type == "RenderImage") then
        return o
      end
    end
  end
  for _, o in ipairs(screen:children()) do
    if (o.depth == 5 or o.depth == 7) and o.kind == "movieclip" then
      return o
    end
  end
  return nil
end

local function findTextFields(screen)
  local top, mid, bot = {}, {}, {}
  for _, o in ipairs(screen:children()) do
    if o.kind == "text" then
      local y = o.y or 0
      if y < 100 then
        top[#top + 1] = o
      elseif y < 500 then
        mid[#mid + 1] = o
      else
        bot[#bot + 1] = o
      end
    end
  end
  local byDepth = function(a, b)
    return (a.depth or 0) < (b.depth or 0)
  end
  table.sort(top, byDepth)
  table.sort(mid, byDepth)
  table.sort(bot, byDepth)
  local fields = {}
  if #top >= 2 then
    fields.titleShadowTF, fields.titleTF = top[1], top[2]
  elseif #top == 1 then
    fields.titleTF = top[1]
  end
  fields.descTF = mid[1]
  if #bot >= 2 then
    fields.promptShadowTF, fields.promptTF = bot[1], bot[2]
  elseif #bot == 1 then
    fields.promptTF = bot[1]
  end
  return fields
end

local function buildPips(screen)
  local pips = {}
  local pip0 = screen:child("pip0")
  if not pip0 then
    return pips
  end
  pip0.visible = false
  pips[1] = pip0
  local baseX, baseY = pip0.x, pip0.y
  for i = 1, PIP_COUNT - 1 do
    local depth = DYNAMIC_DEPTH_BASE + LEVEL_OFFSET + PIP_COUNT - i
    local dup = pip0:duplicate("pip" .. i, depth)
    if dup then
      dup.x = baseX + i * PIP_SPACING
      dup.y = baseY
      dup.visible = false
      pips[i + 1] = dup
    end
  end
  return pips
end

local function applySlide(index)
  if not s then
    return false
  end
  local items = s.items or {}
  local idx = 1
  if #items > 0 then
    idx = ((tonumber(index) or 1) - 1) % #items + 1
  end
  s.slideIndex = idx
  local slide = items[idx]

  local title = (slide and slide.title and slide.title ~= "" and slide.title)
                or fetchText("ECS:STANDARDLOADSCREENTITLE")
  local desc = (slide and slide.description and slide.description ~= "" and slide.description)
               or fetchText("ECS:ENGAGINGCONTENTDESC")
  local prompt = fetchText("APT:LOADSCREENPROMPT")

  setText(s.fields.titleShadowTF, title, false)
  setText(s.fields.titleTF, title, true)
  setText(s.fields.descTF, desc, true)
  setText(s.fields.promptShadowTF, prompt, false)
  setText(s.fields.promptTF, prompt, true)

  local img = slide and slide.image or nil
  if img == "" then
    img = nil
  end
  s.currentTitle = title
  s.currentDescription = desc
  s.currentPrompt = prompt
  s.currentImage = img
  s.currentSlideId = slide and slide.id or nil

  if s.imageClip and s.imageClip.alive then
    s.imageClip.imageFits = true
    s.imageClip.image = img
  end
  return true
end

local function applyProgress(pct)
  if not s then
    return 0
  end
  local clamped = math.max(0, math.min(100, tonumber(pct) or 0))
  s.progress = clamped
  local lit = math.floor((clamped / 100) * PIP_COUNT)
  if clamped >= 100 then
    lit = PIP_COUNT
  end
  s.litPips = lit
  for i, pip in ipairs(s.pips) do
    if pip and pip.alive then
      pip.visible = (i <= lit)
    end
  end
  return lit
end

local function loadSequenceForMap(mapName, deterministic)
  if not s then
    return
  end
  local data = (game.engagingContent and game.engagingContent(mapName, deterministic == true)) or nil
  s.resolvedMap = mapName or ""
  s.sequence = (data and data.sequence) or ""
  s.sequenceMapName = (data and data.sequenceMapName) or ""
  s.matchedByMap = (data and data.matchedByMap) == true
  s.requiredGroup = (data and data.requiredGroup) or ""
  s.randomGroup = (data and data.randomGroup) or ""
  s.requiredCount = (data and data.requiredCount) or 0
  s.items = (data and data.items) or {}
  s.lastSlideSwitchMs = ui.time()
  applySlide(1)
end

local function updateFromEngine()
  if not s then
    return
  end
  local info = game.loadInfo and game.loadInfo() or nil
  if info then
    local liveMap = info.mapFile or info.map or ""
    if not s.explicitMap and liveMap ~= "" and liveMap ~= s.resolvedMap then
      loadSequenceForMap(liveMap, s.deterministic)
    end
    local players = info.players or {}
    local rows = {}
    local localPct = nil
    local maxPct = 0
    for _, p in ipairs(players) do
      local team = p.team and p.team > 0 and tostring(p.team) or "-"
      local pct = math.max(0, math.min(100, tonumber(p.progress) or 0))
      if p["local"] then
        localPct = pct
      end
      if pct > maxPct then
        maxPct = pct
      end
      rows[#rows + 1] = {
        player = p.name,
        team = team,
        faction = p.faction,
        side = p.side,
        progress = pct,
      }
    end
    s.rows = rows
    applyProgress(localPct ~= nil and localPct or maxPct)
  end

  local now = ui.time()
  if #s.items > 1 and (now - s.lastSlideSwitchMs) >= s.slideIntervalMs then
    s.lastSlideSwitchMs = now
    applySlide(s.slideIndex + 1)
  end
end

local function finishSimulated()
  if not s or s.finishing then
    return false
  end
  s.finishing = true
  local target = s.returnTo or "main"
  local shell = require("shell.shell")
  if not shell.busy() then
    shell.go(target, s.returnArgs)
  end
  return true
end

local function updateSimulated()
  if not s then
    return
  end
  local now = ui.time()
  if not s.manualProgress then
    local elapsed = math.max(0, now - s.startedAtMs)
    local pct = s.durationMs > 0 and math.min(100, (elapsed / s.durationMs) * 100) or 100
    applyProgress(pct)
    s.rows = {
      {
        player = (game.currentProfile and game.currentProfile()) or "Commander",
        team = "1",
        faction = s.faction or "",
        progress = math.floor(pct + 0.5),
      },
    }
    if pct >= 100 then
      if not s.completedAtMs then
        s.completedAtMs = now
      end
      if not s.holdAtEnd and (now - s.completedAtMs) >= s.holdMs then
        local shell = require("shell.shell")
        if not shell.busy() then
          finishSimulated()
          return
        end
      end
    end
  end

  if #s.items > 1 and (now - s.lastSlideSwitchMs) >= s.slideIntervalMs then
    s.lastSlideSwitchMs = now
    applySlide(s.slideIndex + 1)
  end
end

function engagingload.onShow(screen, args)
  args = args or {}
  local info = (not args.simulated and game.loadInfo and game.loadInfo()) or nil
  local explicitMap = args.mapName ~= nil and args.mapName ~= ""
  local initialMap = explicitMap and args.mapName or (info and (info.mapFile or info.map)) or ""

  s = {
    screen = screen,
    simulated = args.simulated == true,
    explicitMap = explicitMap,
    deterministic = args.deterministic == true,
    faction = args.faction,
    mission = args.mission,
    returnTo = args.returnTo or "main",
    returnArgs = args.returnArgs,
    durationMs = tonumber(args.durationMs) or DEFAULT_SIM_DURATION_MS,
    holdMs = tonumber(args.holdMs) or DEFAULT_SIM_HOLD_MS,
    holdAtEnd = args.holdAtEnd == true,
    manualProgress = args.initialProgress ~= nil,
    slideIntervalMs = tonumber(args.slideIntervalMs) or SLIDE_INTERVAL_MS,
    startedAtMs = ui.time(),
    lastSlideSwitchMs = ui.time(),
    completedAtMs = nil,
    finishing = false,
    resolvedMap = "",
    sequence = "",
    sequenceMapName = "",
    matchedByMap = false,
    requiredGroup = "",
    randomGroup = "",
    requiredCount = 0,
    items = {},
    slideIndex = 1,
    progress = 0,
    litPips = 0,
    rows = {},
    imageClip = findImageClip(screen),
    fields = findTextFields(screen),
    pips = buildPips(screen),
  }

  loadSequenceForMap(initialMap, s.deterministic)

  if args.initialProgress ~= nil then
    applyProgress(args.initialProgress)
  elseif s.simulated then
    applyProgress(0)
    updateSimulated()
  else
    applyProgress(0)
    updateFromEngine()
  end

  s.timer = ui.every(50, function()
    if not s then
      return
    end
    if s.simulated then
      updateSimulated()
    else
      updateFromEngine()
    end
  end)
end

function engagingload.onKey(screen, key, down, repeated)
  if not s or not s.simulated or not down or repeated then
    return false
  end
  if not s.holdAtEnd and (key == "ESC" or key == "ENTER" or key == "NUMPADENTER" or key == "SPACE") then
    applyProgress(100)
    finishSimulated()
    return true
  end
  return false
end

function engagingload.onHide(screen)
  if s and s.timer then
    ui.cancel(s.timer)
  end
  s = nil
end

function engagingload.setProgress(pct)
  if not s then
    return 0
  end
  s.manualProgress = true
  return applyProgress(pct)
end

function engagingload.nextSlide()
  if not s then
    return false
  end
  s.lastSlideSwitchMs = ui.time()
  return applySlide((s.slideIndex or 1) + 1)
end

function engagingload.rows()
  return s and s.rows or {}
end

function engagingload.pips()
  return s and s.pips or {}
end

function engagingload.preview()
  return s and s.imageClip or nil
end

function engagingload.state()
  return s and {
    simulated = s.simulated,
    resolvedMap = s.resolvedMap,
    sequence = s.sequence,
    sequenceMapName = s.sequenceMapName,
    matchedByMap = s.matchedByMap,
    requiredGroup = s.requiredGroup,
    randomGroup = s.randomGroup,
    requiredCount = s.requiredCount,
    itemCount = #s.items,
    slideIndex = s.slideIndex,
    slideId = s.currentSlideId,
    title = s.currentTitle,
    description = s.currentDescription,
    prompt = s.currentPrompt,
    image = s.currentImage,
    progress = s.progress,
    litPips = s.litPips,
    pipCount = #s.pips,
  }
end

function engagingload.ui()
  return s and {
    screen = s.screen,
    imageClip = s.imageClip,
    titleShadowTF = s.fields.titleShadowTF,
    titleTF = s.fields.titleTF,
    descTF = s.fields.descTF,
    promptShadowTF = s.fields.promptShadowTF,
    promptTF = s.fields.promptTF,
    pips = s.pips,
  }
end

return engagingload
