-- hud/techstore.lua -- OpenCNC (R7.6): the protocol store, igm_PlayerTechStoreDialog, shown over the in-game interface
-- when the experience panel's store button is clicked (hud/experience.lua).
--
-- The movie, and what its scripts did (done here): "dialog" holds "rows" (rows "0".."4", in each the buttons
-- "0".."2", one for each protocol of the faction's store, game.protocolStore), "ProgressMeter" (frames 1..26: how far to
-- the next rank), "techPoints" ("_<points>"), "MenuText" (the faction's header) and "confirmButton", "cancelButton". A
-- protocol's button is at "owned" (bought), "available" (what it needs is bought) or "locked"; its "content" shows the
-- protocol's picture (a RenderImage at its depth 1) and, chosen, "selectedOverlay"; "arrow" points up when it needs a
-- protocol of the row above.
--
-- A click on an available protocol the player can buy chooses it; Confirm buys it (game.buyProtocol) and closes the
-- store; Cancel or Esc closes it.
--
-- techstore.open(faction, skin); techstore.close(); techstore.isOpen(); for tests techstore.button(protocol),
-- techstore.chosen(), techstore.confirmButton(); and the screen controller's onShow, onUpdate, onKey, onHide.

local ui = require("ui")

local techstore = {}

local SCREEN = "igm_playertechstoredialog"
local RANK_FRAMES = 25

local s = nil

local function atDepth(obj, depth)
  if not obj or not obj.alive then
    return nil
  end
  for _, c in ipairs(obj:children()) do
    if c.depth == depth then
      return c
    end
  end
  return nil
end

-- the text field in a button's label clip
local function setLabel(button, key)
  local holder = button and atDepth(button, 5)
  local field = holder and atDepth(holder, 1)
  local text = ui.string(key)
  if field and field.kind == "text" and text then
    field.text = text
  end
end

function techstore.open(faction, skin)
  return ui.show(SCREEN, { faction = faction, skin = skin }, techstore) ~= nil
end

function techstore.close()
  ui.hide(SCREEN)
end

function techstore.isOpen()
  return ui.screen(SCREEN) ~= nil
end

function techstore.chosen()
  return s and s.chosen
end

-- (tests) what the store shows of a protocol: its state ("owned", "available", "locked"), whether it can be bought
function techstore.state(protocol)
  local b = s and s.buttons[protocol]
  if not b then
    return nil
  end
  return b.state, b.canBuy
end

function techstore.confirmButton()
  local dialog = s and s.screen.alive and s.screen:child("dialog")
  return dialog and dialog:child("confirmButton")
end

function techstore.button(protocol)
  local b = s and s.buttons[protocol]
  return b and b.clip
end

local function choose(protocol)
  s.chosen = protocol
end

local function refresh()
  local info = {}
  for _, pr in ipairs(game.protocols()) do
    info[pr.name] = pr
  end
  local p = game.player()
  for name, b in pairs(s.buttons) do
    local pr = info[name]
    local state = pr == nil and "locked" or pr.bought and "owned" or pr.unlocked and "available" or "locked"
    b.canBuy = pr ~= nil and pr.canBuy
    if b.state ~= state then
      b.state = state
      b.clip:gotoAndPlay(state)
      if state ~= "available" and s.chosen == name then
        s.chosen = nil
      end
    end
    local content = b.clip:child("content")
    local pic = atDepth(content, 1)
    if pic and b.image and pic.image ~= b.image then
      pic.image = b.image
    end
    local overlay = content and content:child("selectedOverlay")
    if overlay then
      overlay.visible = s.chosen == name
    end
    local arrow = b.clip:child("arrow")
    if arrow then
      arrow.visible = b.needsRowAbove
    end
  end
  if p then
    local points = math.max(0, math.min(10, p.protocolPoints or 0))
    if s.points ~= points and s.techPoints then
      s.points = points
      s.techPoints:gotoAndPlay("_" .. points)
    end
    local progress = p.rankPointsNext and p.rankPointsNext > 0 and math.min(1, p.rankPoints / p.rankPointsNext) or 1
    if s.progress ~= progress and s.meter then
      s.progress = progress
      s.meter:gotoAndStop(math.floor(progress * RANK_FRAMES + 0.5) + 1)
    end
  end
end

function techstore.onShow(screen, args)
  args = args or {}
  s = { screen = screen, buttons = {}, chosen = nil }
  local dialog = screen:child("dialog")
  if not dialog then
    return
  end
  if args.skin then
    args.skin(dialog)
  end
  s.techPoints = dialog:child("techPoints")
  s.meter = dialog:child("ProgressMeter")
  local confirm, cancel = dialog:child("confirmButton"), dialog:child("cancelButton")
  setLabel(confirm, "GUI:PlayerTechStoreDialogConfirmButtonLabel")
  setLabel(cancel, "GUI:PlayerTechStoreDialogCancelButtonLabel")
  if confirm then
    confirm:on("click", function()
      if s and s.chosen and s.buttons[s.chosen] and s.buttons[s.chosen].canBuy then
        game.buyProtocol(s.chosen)
      end
      techstore.close()
    end)
  end
  if cancel then
    cancel:on("click", techstore.close)
  end
  local needs = {}
  for _, pr in ipairs(game.protocols()) do
    needs[pr.name] = pr.needs or {}
  end
  local rows = game.protocolStore(args.faction or "Allies")
  for r = 1, 5 do
    local row = dialog:find("rows." .. (r - 1))
    for c = 1, 3 do
      local clip = row and row:child(tostring(c - 1))
      local name = rows[r] and rows[r][c]
      if clip then
        if name and name ~= "" then
          local button = game.protocolButton(name)
          local above = {}
          for _, n in ipairs(rows[r - 1] or {}) do
            above[n] = true
          end
          local needsAbove = false
          for _, n in ipairs(needs[name] or {}) do
            needsAbove = needsAbove or above[n] == true
          end
          local b = { clip = clip, image = button and button.image, needsRowAbove = needsAbove }
          s.buttons[name] = b
          clip:on("click", function()
            if b.state == "available" and b.canBuy then
              choose(name)
            end
          end)
        else
          clip.visible = false
        end
      end
    end
  end
  refresh()
end

function techstore.onUpdate(screen, ms)
  if s and game.inGame() then
    refresh()
  end
end

function techstore.onKey(screen, key, down)
  if key == "ESC" then
    if down then
      techstore.close()
    end
    return true
  end
  return false
end

function techstore.onHide(screen)
  s = nil
end

return techstore
