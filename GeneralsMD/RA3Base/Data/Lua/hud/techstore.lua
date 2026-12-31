-- hud/techstore.lua -- CustomSageEngine (R7.6): the protocol store, igm_PlayerTechStoreDialog, shown over the in-game interface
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
local helpbox = require("hud.helpbox")   -- (E225 12-11, UI-1: issue 37) the store's own help box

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

local function multiConfirmOn()
  return not game.ruleSwitch or game.ruleSwitch("CSE_RA3_TECHSTORE_MULTI_CONFIRM_OLD")
end

function techstore.chosen()
  if not s then
    return nil
  end
  if multiConfirmOn() then
    return s.staged and s.staged[#s.staged] or nil
  end
  return s.chosen
end

function techstore.staged()
  local out = {}
  if s and s.staged then
    for i, name in ipairs(s.staged) do
      out[i] = name
    end
  elseif s and s.chosen then
    out[1] = s.chosen
  end
  return out
end

function techstore.confirm()
  if not s then
    return false
  end
  if multiConfirmOn() then
    for _, name in ipairs(s.staged or {}) do
      game.buyProtocol(name)
    end
  elseif s.chosen and s.buttons[s.chosen] and s.buttons[s.chosen].canBuy then
    game.buyProtocol(s.chosen)
  end
  techstore.close()
  return true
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

local function stagedCost(info)
  local total = 0
  for _, name in ipairs(s and s.staged or {}) do
    local pr = info and info[name]
    total = total + (pr and pr.cost or 1)
  end
  return total
end

-- one a protocol needs is bought or chosen. One game.protocols() does not list is the side's own or a rank's, and the player has it: else what needs
-- it would not be listed either
local function needMet(info, chosen, need)
  local np = info[need]
  return np == nil or np.bought or chosen[need] == true
end

local function pruneInvalidStaged(info)
  if not s or not s.staged then
    return
  end
  local changed = true
  while changed do
    changed = false
    local set = {}
    for _, n in ipairs(s.staged) do
      set[n] = true
    end
    local kept = {}
    for _, n in ipairs(s.staged) do
      local pr = info[n]
      local ok = pr ~= nil and not pr.bought
      if ok then
        for _, need in ipairs(pr.needs or {}) do
          if not needMet(info, set, need) then
            ok = false
            break
          end
        end
      end
      if ok then
        kept[#kept + 1] = n
      else
        set[n] = nil
        changed = true
      end
    end
    s.staged = kept
  end
end

local function refresh()
  local info = {}
  for _, pr in ipairs(game.protocols()) do
    info[pr.name] = pr
  end
  local p = game.player()
  local multi = multiConfirmOn()
  if multi then
    pruneInvalidStaged(info)
  end
  local stagedSet = {}
  if multi then
    for _, n in ipairs(s.staged or {}) do
      stagedSet[n] = true
    end
  end
  local pointsLeft = (p and p.protocolPoints or 0) - (multi and stagedCost(info) or 0)
  for name, b in pairs(s.buttons) do
    local pr = info[name]
    local unlocked = pr ~= nil and pr.unlocked
    if multi and pr and not pr.bought and not unlocked then
      local allNeeds = true
      for _, need in ipairs(pr.needs or {}) do
        if not needMet(info, stagedSet, need) then
          allNeeds = false
          break
        end
      end
      if allNeeds and #(pr.needs or {}) > 0 then
        unlocked = true
      end
    end
    local state = pr == nil and "locked" or pr.bought and "owned" or (unlocked or stagedSet[name]) and "available" or "locked"
    if multi then
      local cost = pr and pr.cost or 1
      b.canBuy = pr ~= nil and not pr.bought and (stagedSet[name] == true or (unlocked and pointsLeft >= cost))
    else
      b.canBuy = pr ~= nil and pr.canBuy
    end
    if b.state ~= state then
      b.state = state
      b.clip:gotoAndPlay(state)
      if not multi and state ~= "available" and s.chosen == name then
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
      overlay.visible = multi and (stagedSet[name] == true) or (not multi and s.chosen == name)
    end
    local arrow = b.clip:child("arrow")
    if arrow then
      arrow.visible = b.needsRowAbove
    end
  end
  if p then
    local rawPoints = multi and pointsLeft or (p.protocolPoints or 0)
    local points = math.max(0, math.min(10, rawPoints))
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

local function choose(protocol)
  if not multiConfirmOn() then
    s.chosen = protocol
    refresh()
    return
  end
  s.staged = s.staged or {}
  for i, n in ipairs(s.staged) do
    if n == protocol then
      table.remove(s.staged, i)
      refresh()
      return
    end
  end
  s.staged[#s.staged + 1] = protocol
  refresh()
end

function techstore.onShow(screen, args)
  args = args or {}
  s = { screen = screen, buttons = {}, chosen = nil, staged = {} }
  -- CustomSageEngine (E225 12-11, UI-1: the playtest 12-09 issue 37, Q37) the store's own help box: its movie loads HelpBox.swf into its root's
  -- helpBox (depth 163, over the dialog; GetHelpBox: igm_PlayerTechStoreDialog, E2); the HUD's gives way to it until the store
  -- closes (helpbox.over / back); the store's stage 1024 x 768 (its movie's, E2)
  local helpStage = screen:child("helpBox")
  if helpStage and helpStage:loadMovie("helpbox") then
    s.help = helpbox.over(helpStage, 1024, 768)
  end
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
      techstore.confirm()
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
          -- (E225 12-11, UI-1: issue 37, Q37) its box: the protocol's button (title, type, description; the band at None: Q37,
          -- E3), its top left at the row's helpSite (top left, E2: right of the row, level with its top)
          clip:on("enter", function()
            helpbox.enter(clip, function()
              local spec = helpbox.commandSpec(game.protocolButton(name), "None")
              if spec then
                spec.anchor = helpbox.siteAnchor(row and row:child("helpSite"))
              end
              return spec
            end)
          end)
          clip:on("leave", function()
            helpbox.leave(clip)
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

function techstore.onKey(screen, key, down, repeated, shift, caps, ctrl, alt, slot)
  if key == "ESC" then
    if down then
      techstore.close()
    end
    return true
  end
  if multiConfirmOn() and (slot == "OpenPlayerTechStore" or key == "GRAVE" or key == "`") then
    if down and not repeated then
      techstore.confirm()
    end
    return true
  end
  return false
end

function techstore.onHide(screen)
  if s and s.help then
    helpbox.back()   -- (E225 12-11) the HUD's box again
  end
  s = nil
end

return techstore
