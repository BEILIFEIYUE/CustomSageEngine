-- hud/allysignals.lua -- the marks the player and his allies have set (game.allySignalMarks: GameLogic/RA3AllySignals.h): a sign of the
-- owner's colour over each on the screen and on the radar, what it says beside it, and the box in which one's own is given its text (a
-- click on its sign; ENTER says it, ESC leaves it). The signs and the box are the installed game's own movies (ACC210, AE6880, AE7110,
-- AB5AA0, AE2F70, E1); without them there is none.
--
-- allysignals.attach(screen, radar)  detach()  update()  key(...) -> whether it took it

local ui = require("ui")
local textinput = require("cafe.textinput")

local allysignals = {}

local STAGE, DIALOG = "tacticalhudbeaconstage", "tacticalmpbeacondialog"
local LONGEST, CARET = 100, "|"

local s = nil
local box = nil

-- the parts of a sign that take its owner's colour: what its movie calls colorizer...
local function paint(clip, color)
  for _, c in ipairs(clip:children()) do
    local name = c.name or ""
    if name:find("^colorizer") then
      (c:child("inner") or c).color = color
    elseif c.kind ~= "text" then
      paint(c, color)
    end
  end
end

local function firstText(clip)
  for _, c in ipairs(clip:children()) do
    if c.kind == "text" then
      return c
    end
    local inside = firstText(c)
    if inside then
      return inside
    end
  end
  return nil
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

local function put(clip, stage, wx, wy)
  local x, y
  if wx then
    x, y = into(stage, wx, wy)
  end
  clip.visible = x ~= nil
  if x then
    clip.x, clip.y = x, y
  end
end

-- ---- the box
local controller = {}

local function showText()
  if box and box.field and box.field.alive then
    box.field.text = box.text .. CARET
  end
end

function controller.onShow(screen, args)
  box = { number = args.number, text = args.text or "" }
  local holder = screen:find("panel.messageText") or screen
  box.field = holder.kind == "text" and holder or firstText(holder)
  showText()
end

function controller.onHide()
  box = nil
end

local function closeBox()
  if box then
    ui.hide(DIALOG)
  end
  box = nil
end

function allysignals.key(key, down, repeated, shift, caps)
  if not box then
    return false
  end
  if not down then
    return true
  end
  if key == "ESC" then
    closeBox()
  elseif key == "ENTER" then
    local number, text = box.number, box.text
    closeBox()
    game.signalText(number, text)
  elseif key == "BACKSPACE" then
    box.text = box.text:sub(1, -2)
    showText()
  else
    local c = textinput.typed(key, shift, caps)
    if c and #box.text < LONGEST then
      box.text = box.text .. c
      showText()
    end
  end
  return true
end

-- ---- the signs
local function dropSign(sign)
  for _, clip in ipairs({ sign.there, sign.onRadar }) do
    if clip and clip.alive then
      clip:remove()
    end
  end
end

local function newSign(mark, depth)
  local sign = { text = nil }
  if not s.loaded then
    s.loaded = s.stage:loadMovie(STAGE) and true or false
  end
  if s.loaded then
    local holder = s.stage:child("beacon") or s.stage
    sign.there = holder:attach(STAGE .. ":MpBeaconIndicator", "allySignal" .. depth, 100 + depth)
    if sign.there then
      paint(sign.there, mark.color)
      if mark.mine then
        sign.there:on("click", function()
          if game.allySignals() and not box then
            ui.show(DIALOG, { number = mark.number, text = sign.text }, controller)
          end
        end)
      end
    end
  end
  if s.radarStage and s.radarStage.alive then
    sign.onRadar = s.radarStage:attach("tacticalhudradar:MpBeaconIndicator", "allySignal" .. depth, 100 + depth)
    if sign.onRadar then
      paint(sign.onRadar, mark.color)
    end
  end
  return sign
end

local function say(sign, mark)
  if sign.text == mark.text then
    return
  end
  sign.text = mark.text
  local holder = sign.there and sign.there:child("messageClip")
  if not holder then
    return
  end
  if sign.message and sign.message.alive then
    sign.message:remove()
  end
  sign.message = nil
  if mark.text and mark.text ~= "" then
    sign.message = holder:attach(STAGE .. ":MpBeaconMessage", "message", 1)
    local field = sign.message and firstText(sign.message)
    if field then
      field.text = mark.text
    end
  end
end

function allysignals.attach(screen, radar)
  allysignals.detach()
  local stage = screen and screen:child("beaconStage")
  if not stage or not game.allySignalMarks then
    return
  end
  s = { stage = stage, radarStage = radar and radar:find("panel.beaconStage"), surface = radar and radar:find("panel.terrainSurface"),
        signs = {}, depth = 0 }
end

function allysignals.detach()
  closeBox()
  if s then
    for _, sign in pairs(s.signs) do
      dropSign(sign)
    end
  end
  s = nil
end

function allysignals.update()
  if not s or not s.stage.alive or not game.inGame() then
    return
  end
  local seen = {}
  for _, mark in ipairs(game.allySignalMarks()) do
    local id = mark.player .. ":" .. mark.number
    seen[id] = true
    local sign = s.signs[id]
    if not sign then
      s.depth = s.depth % 50 + 1
      sign = newSign(mark, s.depth)
      s.signs[id] = sign
    end
    if sign.there and sign.there.alive then
      put(sign.there, s.stage, game.toScreen(mark.x, mark.y, mark.z))
      say(sign, mark)
    end
    if sign.onRadar and sign.onRadar.alive and s.surface and s.surface.alive then
      s.radarStage.visible = true
      put(sign.onRadar, s.radarStage, game.worldToRadar(mark.x, mark.y, s.surface:bounds()))
    end
  end
  for id, sign in pairs(s.signs) do
    if not seen[id] then
      dropSign(sign)
      s.signs[id] = nil
    end
  end
end

return allysignals
