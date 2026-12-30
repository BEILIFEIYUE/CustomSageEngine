-- cnc3/kw_metagame_lobby.lua -- Isolated Kane's Wrath 1.02 Global Conquest Setup Lobby (`metagamelobby`).
--
-- Supports all 4 retail strategic world theaters:
--   0: Global Conquest Freeplay (`data\maps\official\metagameworld\metagameworld.map`)
--   1: Global Conquest Tutorial (`data\maps\official\metagameworldact1\metagameworldact1.map`)
--   2: Act II Strategic Campaign (`data\maps\official\metagameworldact2\metagameworldact2.map`)
--   3: Act III Strategic Campaign (`data\maps\official\metagameworldact3\metagameworldact3.map`)
-- Plus 9-subfaction player/AI slot setup, AI difficulty/personality, victory condition mode,
-- starting Tiberium, Custom StrikeForce Editor shortcut, and Load Global Conquest dialog.

local ui = require("ui")
local widgets = require("cnc3.widgets")
local shell = require("cnc3.shell")
local dialogs = require("cnc3.dialogs")

local lobby = {}

local s = nil

local THEATERS = {
  {
    actMode = 0,
    title = "Global Conquest (Freeplay World)",
    mapPath = "data\\maps\\official\\metagameworld\\metagameworld.map",
    desc = "Command any of the 9 Kane's Wrath subfactions across 33 world cities, Tiberium fields, and 22 battle zones.",
  },
  {
    actMode = 1,
    title = "Global Conquest Tutorial (Act I)",
    mapPath = "data\\maps\\official\\metagameworldact1\\metagameworldact1.map",
    desc = "Guided GDI strategic operations training covering base upgrades, Strike Forces, movement, and battle resolution.",
  },
  {
    actMode = 2,
    title = "Act II Strategic Theater (Nod vs GDI/ZOCOM)",
    mapPath = "data\\maps\\official\\metagameworldact2\\metagameworldact2.map",
    desc = "Scripted Act II global theater featuring Nod insurrection operations against GDI and ZOCOM MARV deployments.",
  },
  {
    actMode = 3,
    title = "Act III Strategic Theater (Marked of Kane)",
    mapPath = "data\\maps\\official\\metagameworldact3\\metagameworldact3.map",
    desc = "Scripted Act III global theater commanding the Marked of Kane to secure Threshold Towers across the globe.",
  },
}

local VICTORY_MODES = {
  { id = 0, label = "Alternate + Military Conquest" },
  { id = 1, label = "Factional Alternate Victory Only" },
  { id = 2, label = "Military Annihilation Only" },
}

local START_TIBERIUM_OPTIONS = { 4000, 6000, 10000, 15000, 30000 }
local AI_DIFFS = {
  { id = 0, label = "Easy AI" },
  { id = 1, label = "Medium AI" },
  { id = 2, label = "Hard AI" },
}
local AI_PERSONALITIES = {
  { id = 0, label = "Balanced" },
  { id = 1, label = "Offensive" },
  { id = 2, label = "Defensive" },
  { id = 3, label = "Guerilla" },
}

local function makePanelButton(parent, x, y, w, h, text, onClick, opts)
  opts = opts or {}
  local th = widgets.theme()
  local d = opts.depth or widgets.allocDepth(parent, 18200)
  local root = widgets.container(parent, opts.name, x, y, d)
  if not root then
    return nil
  end
  local bg = widgets.rect(root, 0, 0, w, h, opts.accent and th.bgSelected or th.bgAlt, 0.94, 1)
  local fsz = opts.fontSize or 13
  local lbl = widgets.label(root, text, 10, math.max(2, math.floor((h - fsz - 4) * 0.5)), {
    size = fsz,
    color = opts.accent and th.gold or th.textBright,
    width = w - 16,
    maxChars = opts.maxChars,
    depth = 2,
  })
  local hit = widgets.rect(root, 0, 0, w, h, 0x000000, 0.001, 5)
  local handle = {
    clip = root,
    enabled = opts.enabled ~= false,
    active = opts.active == true,
    over = false,
  }
  local function render()
    if not root.alive then
      return
    end
    root:clearLines()
    local bcol = not handle.enabled and th.borderDim
      or (handle.active and th.gold or (handle.over and th.borderFocus or th.border))
    widgets.drawBorder(root, 0, 0, w, h, bcol, (handle.active or handle.over) and 1.5 or 1)
    if bg and bg.alive then
      local c = not handle.enabled and th.bg
        or (handle.active and th.bgSelected or (handle.over and th.bgHover or (opts.accent and th.bgSelected or th.bgAlt)))
      bg.image = string.format("color:%06x", c)
      bg.alpha = handle.enabled and 0.95 or 0.45
    end
    if lbl then
      lbl.setColor(not handle.enabled and th.textDim or (handle.active and th.gold or (opts.accent and th.gold or th.textBright)))
    end
  end
  if hit then
    hit:on("enter", function()
      if handle.enabled then
        handle.over = true
        widgets.playSound("Gui_ShellButtonHover", "GuiShellButtonHover")
        render()
      end
    end)
    hit:on("leave", function()
      handle.over = false
      render()
    end)
    hit:on("click", function()
      if handle.enabled and onClick then
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        onClick()
      end
    end)
  end
  function handle.setText(t)
    if lbl then
      lbl.setText(t)
    end
  end
  function handle.setEnabled(on)
    handle.enabled = on and true or false
    render()
  end
  function handle.setActive(on)
    handle.active = on and true or false
    render()
  end
  render()
  return handle
end

local function subfactionLabel(id)
  if not s or not s.subfactions then
    return "GDI"
  end
  for _, sf in ipairs(s.subfactions) do
    if sf.id == id then
      return sf.label or sf.side or "GDI"
    end
  end
  return "GDI"
end

local function syncBackendLobby()
  if not s or not game.kwMeta or not game.kwMeta.configureLobby then
    return
  end
  local theater = THEATERS[(s.actMode or 0) + 1] or THEATERS[1]
  game.kwMeta.configureLobby({
    actMode = theater.actMode,
    mapPath = theater.mapPath,
    victoryConditionMode = s.victoryMode,
    startingTiberium = s.startingTiberium,
    slots = s.slots,
  })
end

local function rebuildLoadModal()
  if not s or not s.screen or not s.screen.alive then
    return
  end
  if s.loadModal and s.loadModal.alive then
    s.loadModal:remove()
    s.loadModal = nil
  end
  if not s.loadModalOpen then
    return
  end

  local th = widgets.theme()
  local ov = widgets.container(s.screen, "kw_mg_load_modal", 0, 0, 19400)
  s.loadModal = ov
  local dim = widgets.rect(ov, 0, 0, 1024, 768, 0x000000, 0.76, 1)
  if dim then
    dim:on("click", function()
      lobby.closeLoadModal()
    end)
  end

  local bx, by, bw, bh = 182, 130, 660, 480
  widgets.rect(ov, bx, by, bw, bh, th.popupBg, 0.97, 2)
  widgets.drawBorder(ov, bx, by, bw, bh, th.borderFocus, 1.5)
  widgets.label(ov, "LOAD GLOBAL CONQUEST", bx + 22, by + 16, { size = 18, color = th.gold, depth = 3 })

  local saves = (game.kwMeta and game.kwMeta.listSaves and game.kwMeta.listSaves()) or {}
  s.savedList = saves
  s.selectedSaveIdx = (#saves > 0) and 1 or nil

  local rows = {}
  for i, sv in ipairs(saves) do
    local stamp = ((sv.date and sv.date ~= "") and (sv.date .. " " .. (sv.time or "")) or "")
    rows[i] = {
      cols = { sv.name or sv.file or "Save", sv.mapName or "Global Conquest", stamp },
      raw = sv,
    }
  end
  if #rows == 0 then
    rows[1] = { cols = { "(No Global Conquest saves found)", "", "" }, disabled = true }
  end

  local lb = widgets.listbox(nil, {
    name = "kw_mg_saves_lb",
    depth = 15,
    rowHeight = 28,
    fontSize = 13,
    columns = { { width = 270 }, { width = 200 }, { width = 130 } },
    rect = { parent = ov, x = bx + 22, y = by + 56, w = bw - 44, h = 336, screenName = "metagamelobby" },
    onSelect = function(idx, row)
      if row and row.raw then
        s.selectedSaveIdx = idx
      end
    end,
    onDoubleClick = function(idx, row)
      if row and row.raw then
        s.selectedSaveIdx = idx
        lobby.loadSelectedSave()
      end
    end,
  })
  if lb then
    lb:setItems(rows, s.selectedSaveIdx)
  end
  s.loadListBox = lb

  makePanelButton(ov, bx + 22, by + bh - 56, 150, 36, "Load Selected", function()
    lobby.loadSelectedSave()
  end, { accent = true, enabled = s.selectedSaveIdx ~= nil, depth = 40 })

  makePanelButton(ov, bx + 186, by + bh - 56, 140, 36, "Delete Save", function()
    if not s.selectedSaveIdx or not s.savedList[s.selectedSaveIdx] then
      return
    end
    local sv = s.savedList[s.selectedSaveIdx]
    if game.kwMeta and game.kwMeta.deleteSave then
      game.kwMeta.deleteSave(sv.file)
    end
    rebuildLoadModal()
  end, { enabled = s.selectedSaveIdx ~= nil, depth = 45 })

  makePanelButton(ov, bx + bw - 162, by + bh - 56, 140, 36, "Close", function()
    lobby.closeLoadModal()
  end, { depth = 50 })
end

local function renderLobbyPanel()
  if not s or not s.screen or not s.screen.alive then
    return
  end
  if s.panel and s.panel.alive then
    s.panel:remove()
  end

  local th = widgets.theme()
  local root = widgets.container(s.screen, "kw_mg_lobby_root", 0, 0, 18100)
  s.panel = root

  -- Main frame
  widgets.rect(root, 48, 78, 928, 594, th.bg, 0.86, 1)
  widgets.drawBorder(root, 48, 78, 928, 594, th.border, 1.5)

  -- Section 1: Strategic World Theater Selector (all 4 retail strategic maps)
  widgets.label(root, "STRATEGIC THEATER", 68, 94, { size = 15, color = th.gold, depth = 5 })
  for i, t in ipairs(THEATERS) do
    local bx = 68 + ((i - 1) % 2) * 448
    local by = 120 + math.floor((i - 1) / 2) * 42
    makePanelButton(root, bx, by, 436, 36, t.title, function()
      lobby.setActMode(t.actMode)
    end, {
      active = (s.actMode == t.actMode),
      depth = 10 + i * 2,
    })
  end

  local curTheater = THEATERS[(s.actMode or 0) + 1] or THEATERS[1]
  widgets.rect(root, 68, 208, 888, 34, th.bgAlt, 0.9, 25)
  widgets.label(root, curTheater.desc, 80, 216, { size = 12, color = th.text, width = 860, depth = 26 })

  -- Section 2: Match Rules (Victory Condition & Starting Tiberium)
  widgets.label(root, "CONQUEST RULES", 68, 254, { size = 15, color = th.gold, depth = 30 })
  local isFreeplay = (s.actMode == 0)
  local vmText = "Victory: " .. (VICTORY_MODES[(s.victoryMode or 0) + 1] or VICTORY_MODES[1]).label
  makePanelButton(root, 68, 278, 360, 34, vmText, function()
    s.victoryMode = ((s.victoryMode or 0) + 1) % #VICTORY_MODES
    syncBackendLobby()
    renderLobbyPanel()
  end, { enabled = isFreeplay, depth = 35 })

  local tibText = string.format("Starting Tiberium: %d", s.startingTiberium or 6000)
  makePanelButton(root, 444, 278, 250, 34, tibText, function()
    local idx = 1
    for i, v in ipairs(START_TIBERIUM_OPTIONS) do
      if v == s.startingTiberium then
        idx = (i % #START_TIBERIUM_OPTIONS) + 1
        break
      end
    end
    s.startingTiberium = START_TIBERIUM_OPTIONS[idx]
    syncBackendLobby()
    renderLobbyPanel()
  end, { enabled = isFreeplay, depth = 38 })

  makePanelButton(root, 710, 278, 246, 34, "Custom Strike Forces...", function()
    shell.go("kw_strikeforce")
  end, { accent = true, depth = 40 })

  -- Section 3: Commander / Faction Slots (up to 4 slots across 9 KW subfactions)
  widgets.label(root, "COMMANDERS & SUBFACTIONS", 68, 328, { size = 15, color = th.gold, depth = 45 })
  widgets.label(root, "Slot", 76, 354, { size = 12, color = th.textDim, depth = 46 })
  widgets.label(root, "Role / Controller", 148, 354, { size = 12, color = th.textDim, depth = 47 })
  widgets.label(root, "Subfaction (9 KW Factions)", 356, 354, { size = 12, color = th.textDim, depth = 48 })
  widgets.label(root, "AI Stance", 680, 354, { size = 12, color = th.textDim, depth = 49 })

  for idx = 1, 4 do
    local sl = s.slots[idx]
    local ry = 378 + (idx - 1) * 48
    widgets.rect(root, 68, ry, 888, 42, th.bgAlt, 0.85, 50 + idx * 10)
    widgets.drawBorder(root, 68, ry, 888, 42, th.borderDim, 1)
    widgets.label(root, string.format("#%d", idx), 80, ry + 12, { size = 14, color = th.gold, depth = 51 + idx * 10 })

    local roleText = not sl.occupied and "Closed"
      or (sl.isHuman and "Human Commander" or (AI_DIFFS[(sl.aiDifficulty or 1) + 1] or AI_DIFFS[2]).label)
    makePanelButton(root, 144, ry + 4, 196, 34, roleText, function()
      if idx == 1 then
        -- Slot 1 stays Human Commander
        sl.occupied = true
        sl.isHuman = true
      else
        if not sl.occupied then
          sl.occupied = true
          sl.isHuman = false
          sl.aiDifficulty = 0
        elseif sl.aiDifficulty < 2 then
          sl.aiDifficulty = sl.aiDifficulty + 1
        elseif idx >= 3 then
          sl.occupied = false
        else
          sl.aiDifficulty = 0
        end
      end
      syncBackendLobby()
      renderLobbyPanel()
    end, { enabled = isFreeplay and idx > 1, active = sl.occupied and sl.isHuman, depth = 52 + idx * 10 })

    local facText = sl.occupied and subfactionLabel(sl.subfaction) or "---"
    makePanelButton(root, 352, ry + 4, 312, 34, facText, function()
      sl.subfaction = ((sl.subfaction or 0) + 1) % 9
      syncBackendLobby()
      renderLobbyPanel()
    end, { enabled = isFreeplay and sl.occupied, depth = 54 + idx * 10 })

    local persText = (not sl.occupied or sl.isHuman) and "---"
      or (AI_PERSONALITIES[(sl.aiPersonality or 0) + 1] or AI_PERSONALITIES[1]).label
    makePanelButton(root, 676, ry + 4, 268, 34, persText, function()
      sl.aiPersonality = ((sl.aiPersonality or 0) + 1) % #AI_PERSONALITIES
      syncBackendLobby()
      renderLobbyPanel()
    end, { enabled = isFreeplay and sl.occupied and not sl.isHuman, depth = 56 + idx * 10 })
  end

  -- Section 4: Bottom Action Bar
  makePanelButton(root, 68, 616, 170, 40, "Back to Menu", function()
    shell.back("main")
  end, { depth = 120 })

  makePanelButton(root, 254, 616, 210, 40, "Load Saved Conquest...", function()
    lobby.openLoadModal()
  end, { depth = 122 })

  makePanelButton(root, 480, 616, 210, 40, "Play Tutorial (Act I)", function()
    lobby.setActMode(1)
    lobby.startGame()
  end, { depth = 124 })

  makePanelButton(root, 706, 616, 250, 40, "LAUNCH CONQUEST", function()
    lobby.startGame()
  end, { accent = true, fontSize = 15, depth = 126 })
end

-- --- Public & Test Helpers -------------------------------------------------------------------------

function lobby.state()
  return s
end

function lobby.setActMode(actMode)
  if not s then
    return false
  end
  local act = math.max(0, math.min(3, tonumber(actMode) or 0))
  if game.kwMeta and game.kwMeta.configureLobby then
    game.kwMeta.configureLobby({ actMode = act })
    local st = game.kwMeta.lobbyState and game.kwMeta.lobbyState()
    if st then
      s.actMode = st.actMode or act
      s.slots = st.slots or s.slots
    else
      s.actMode = act
    end
  else
    s.actMode = act
  end
  if act == 0 then
    local anyOcc = false
    for _, sl in ipairs(s.slots or {}) do
      if sl.occupied then anyOcc = true break end
    end
    if not anyOcc then
      s.slots = {
        { occupied = true, isHuman = true, subfaction = 0, aiDifficulty = 1, aiPersonality = 0 },
        { occupied = true, isHuman = false, subfaction = 1, aiDifficulty = 1, aiPersonality = 0 },
        { occupied = true, isHuman = false, subfaction = 2, aiDifficulty = 1, aiPersonality = 0 },
        { occupied = false, isHuman = false, subfaction = 3, aiDifficulty = 1, aiPersonality = 0 },
      }
    end
  end
  syncBackendLobby()
  renderLobbyPanel()
  return true
end

function lobby.setSlot(slotIdx, spec)
  if not s or not s.slots or not s.slots[slotIdx] or type(spec) ~= "table" then
    return false
  end
  local dst = s.slots[slotIdx]
  if spec.occupied ~= nil then dst.occupied = spec.occupied and true or false end
  if spec.isHuman ~= nil then dst.isHuman = spec.isHuman and true or false end
  if spec.subfaction ~= nil then dst.subfaction = tonumber(spec.subfaction) or dst.subfaction end
  if spec.aiDifficulty ~= nil then dst.aiDifficulty = tonumber(spec.aiDifficulty) or dst.aiDifficulty end
  if spec.aiPersonality ~= nil then dst.aiPersonality = tonumber(spec.aiPersonality) or dst.aiPersonality end
  syncBackendLobby()
  renderLobbyPanel()
  return true
end

function lobby.openLoadModal()
  if not s then return false end
  s.loadModalOpen = true
  rebuildLoadModal()
  return true
end

function lobby.closeLoadModal()
  if not s then return false end
  s.loadModalOpen = false
  rebuildLoadModal()
  return true
end

function lobby.loadSelectedSave()
  if not s or not s.selectedSaveIdx or not s.savedList or not s.savedList[s.selectedSaveIdx] then
    return false
  end
  local sv = s.savedList[s.selectedSaveIdx]
  if game.kwMeta and game.kwMeta.loadSave then
    local ok, why = game.kwMeta.loadSave(sv.file)
    if not ok then
      dialogs.alert("Load Failed", tostring(why or "Unable to load Global Conquest save."))
      return false
    end
    return true
  end
  return false
end

function lobby.startGame()
  if not s or not game.kwMeta then
    return false
  end
  syncBackendLobby()
  local ok, why = game.kwMeta.startGlobalConquest()
  if not ok then
    dialogs.alert("Global Conquest", tostring(why or "Failed to launch strategic map."))
    return false
  end
  return true
end

-- --- Screen Lifecycle ------------------------------------------------------------------------------

function lobby.onShow(screen, args)
  args = args or {}
  screen:gotoAndStop(screen.frames or 17)
  shell.title(screen, "$MetaGameTitle")

  -- Keep native ShellEarth2 background (first child) & SkirmishTitle; hide placeholder clips
  local children = screen:children()
  for idx, ch in ipairs(children) do
    local nm = ch.name or ""
    if idx > 1 and nm ~= "SkirmishTitle" then
      ch.visible = false
      ch.enabled = false
    end
  end

  local subfactions = (game.kwMeta and game.kwMeta.subfactions and game.kwMeta.subfactions()) or {}
  local st = (game.kwMeta and game.kwMeta.lobbyState and game.kwMeta.lobbyState()) or {}
  local slots = st.slots
  if not slots or #slots == 0 then
    slots = {
      { occupied = true, isHuman = true, subfaction = 0, aiDifficulty = 1, aiPersonality = 0 },
      { occupied = true, isHuman = false, subfaction = 1, aiDifficulty = 1, aiPersonality = 0 },
      { occupied = true, isHuman = false, subfaction = 2, aiDifficulty = 1, aiPersonality = 0 },
      { occupied = false, isHuman = false, subfaction = 3, aiDifficulty = 1, aiPersonality = 0 },
    }
  end

  s = {
    screen = screen,
    subfactions = subfactions,
    actMode = (args.actMode ~= nil) and args.actMode or (st.actMode or 0),
    victoryMode = st.victoryConditionMode or 0,
    startingTiberium = st.startingTiberium or 6000,
    slots = slots,
    loadModalOpen = (args.openLoad == true),
  }

  if args.actMode ~= nil then
    lobby.setActMode(args.actMode)
  else
    syncBackendLobby()
    renderLobbyPanel()
  end
  if s.loadModalOpen then
    rebuildLoadModal()
  end
end

function lobby.onHide()
  widgets.resetScreenState("metagamelobby")
  if s then
    if s.loadModal and s.loadModal.alive then s.loadModal:remove() end
    if s.panel and s.panel.alive then s.panel:remove() end
  end
  s = nil
end

function lobby.onKey(screen, key, down, repeated, shift, caps)
  if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
    return true
  end
  if down and (key == "ESC" or key == "ESCAPE") then
    if s and s.loadModalOpen then
      lobby.closeLoadModal()
      return true
    end
    shell.back("main")
    return true
  end
  return false
end

return lobby
