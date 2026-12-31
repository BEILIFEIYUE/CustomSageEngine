-- cnc3/kw_metagame_lobby.lua -- Retail Kane's Wrath 1.02 Global Conquest Setup Lobby
-- (`metagamelobby` + `options_mc:loadMovie("metagamelobbyoptions")`).
--
-- Retail KW 1.02 IDA & APT contracts:
--   - `metagamelobby` settles at frame 10 (0-based f9 `_open` stop), keeping `ShellContent_ShellBackground`,
--     `SkirmishTitle.Header` (`$METAGAME`), `options_mc`, and `lobby.Nav` (`MainMenu` & `StartGame` `ShellButtons Small`).
--   - `options_mc` loads `"metagamelobbyoptions"` and settles at frame 6 (0-based f5 `_open` stop, alpha = 1):
--       * `main.<d25>` (`mg player pane`): 4 localized column headers (`$APT:Player`, `$APT:Faction`,
--         `$GUI:MetaGameID`, `$APT:AiPersonality`) and 3 commander rows `~0` (Human profile label + Faction),
--         `~1` & `~2` (AI Difficulty `Easy..Brutal`, Faction, AI Personality `Random` + faction SkirmishAI personalities).
--       * `0x0044022A` & `0x00458A2E`: 3 Global Conquest superpowers (`0 = GDI`, `1 = NOD`, `2 = Alien`) with automatic
--         1-to-1 faction swap when picking a faction held by another slot.
--       * `0x00458751`: live updates `main.cbImages.factionIcon0..2`, `main.cbImages.factionColor0..2`, and
--         `main.objectives_pane_mc.objItem0..2` (`_FactionIcon`, `_Name`, `_Objective1`, `_Objective2`).

local ui = require("ui")
local widgets = require("cnc3.widgets")
local shell = require("cnc3.shell")
local dialogs = require("cnc3.dialogs")

local lobby = {}

local s = nil

local THEATERS = {
  [0] = "data\\maps\\official\\metagameworld\\metagameworld.map",
  [1] = "data\\maps\\official\\metagameworldact1\\metagameworldact1.map",
  [2] = "data\\maps\\official\\metagameworldact2\\metagameworldact2.map",
  [3] = "data\\maps\\official\\metagameworldact3\\metagameworldact3.map",
}

-- Retail KW 1.02 Global Conquest 3 superpowers (0x0044022A, 0x00458751)
local MG_FACTIONS = {
  {
    subfaction = 0,
    key = "GDI",
    side = "GDI",
    nameKey = "INI:FactionGDI",
    fallback = "GDI",
    obj1Key = "MGOBJECTIVE:GDI1",
    obj1Fallback = "Maintain 33% of global territory under GDI control.",
    obj2Key = "MGOBJECTIVE:GDI3",
    obj2Fallback = "Eliminate all rival superpowers from the globe.",
  },
  {
    subfaction = 1,
    key = "NOD",
    side = "NOD",
    nameKey = "INI:FactionNOD",
    fallback = "Nod",
    obj1Key = "MGOBJECTIVE:NOD1",
    obj1Fallback = "Raise civil unrest to maximum in 24 cities worldwide.",
    obj2Key = "MGOBJECTIVE:NOD3",
    obj2Fallback = "Eliminate all rival superpowers from the globe.",
  },
  {
    subfaction = 2,
    key = "Alien",
    side = "Alien",
    nameKey = "INI:FactionAlien",
    fallback = "Scrin",
    obj1Key = "MGOBJECTIVE:Alien1",
    obj1Fallback = "Construct 9 Threshold Towers across the globe.",
    obj2Key = "MGOBJECTIVE:Alien3",
    obj2Fallback = "Eliminate all rival superpowers from the globe.",
  },
}

-- Retail KW 1.02 AI difficulties (0x00459888)
local AI_DIFFS = {
  { value = 0, key = "GUI:EasyAI",   fallback = "Easy AI" },
  { value = 1, key = "GUI:MediumAI", fallback = "Medium AI" },
  { value = 2, key = "GUI:HardAI",   fallback = "Hard AI" },
  { value = 3, key = "GUI:BrutalAI", fallback = "Brutal AI" },
}

-- --- APT hierarchy & unscaled coordinate helpers ---------------------------------------------------

local function childAtDepth(parent, depth)
  if not parent or not parent.alive then
    return nil
  end
  for _, ch in ipairs(parent:children()) do
    if ch.depth == depth then
      return ch
    end
  end
  return nil
end

local function findChild(parent, name, fallbackDepth)
  if not parent or not parent.alive then
    return nil
  end
  if name and name ~= "" then
    local c = parent:child(name)
    if c then
      return c
    end
  end
  if fallbackDepth ~= nil then
    return childAtDepth(parent, fallbackDepth)
  end
  return nil
end

local function hideClip(clip)
  if clip and clip.alive then
    clip.visible = false
    clip.enabled = false
  end
end

local function hideZombies(root)
  if not root or not root.alive then
    return
  end
  for _, ch in ipairs(root:children()) do
    if ch.kind == "movieclip" then
      local tf = widgets.findText(ch, 2)
      if tf and tf.text and tf.text:find("AptZombieClass", 1, true) then
        hideClip(ch)
      end
    end
  end
end

-- Measure `holder` in 1024x768 stage pixels relative to unscaled `targetParent`
local function gadgetRectIn(holder, targetParent, defaultW, defaultH)
  if not holder or not holder.alive then
    return nil
  end
  local hp = holder.parent
  if not hp or not hp.alive then
    return nil
  end
  local parent = (targetParent and targetParent.alive) and targetParent or hp
  local lx0, ly0, lx1, ly1 = holder:localBounds()
  local sx0, sy0, sx1, sy1
  if lx0 and lx1 and math.abs(lx1 - lx0) > 2 and math.abs(ly1 - ly0) > 2 then
    sx0, sy0 = widgets.toStage(hp, lx0, ly0)
    sx1, sy1 = widgets.toStage(hp, lx1, ly1)
  else
    sx0, sy0 = widgets.toStage(holder, 0, 0)
    sx1, sy1 = widgets.toStage(holder, defaultW or 167, defaultH or 27)
  end
  local px0, py0 = widgets.toStage(parent, 0, 0)
  holder.visible = false
  holder.enabled = false
  return {
    parent = parent,
    x = math.min(sx0, sx1) - px0,
    y = math.min(sy0, sy1) - py0,
    w = math.max(8, math.abs(sx1 - sx0)),
    h = math.max(8, math.abs(sy1 - sy0)),
    screenName = holder.screen,
  }
end

local function parentSuperpowerOf(subfaction)
  local sf = tonumber(subfaction) or 0
  if sf == 1 or sf == 5 or sf == 6 then
    return 1 -- NOD
  elseif sf == 2 or sf == 7 or sf == 8 then
    return 2 -- Alien
  end
  return 0 -- GDI
end

local function factionMetaForSubfaction(subfaction)
  local p = parentSuperpowerOf(subfaction)
  return MG_FACTIONS[p + 1] or MG_FACTIONS[1]
end

local function personalitiesForSuperpower(parentFaction)
  local fMeta = MG_FACTIONS[(parentFaction or 0) + 1] or MG_FACTIONS[1]
  local wantSide = string.lower(fMeta.side)
  local out = {
    { label = widgets.str("GUI:RandomSide", "Random"), value = -1 },
  }
  local seen = {}
  local idx = 0
  for _, p in ipairs((s and s.personalities) or {}) do
    local sides = p.sides or {}
    local match = false
    for _, ps in ipairs(sides) do
      local clean = string.lower(tostring(ps)):gsub("^faction", "")
      if clean == wantSide then
        match = true
        break
      end
    end
    if match then
      local lbl = (p.label and p.label ~= "" and widgets.str(p.label, p.name)) or p.name or ("AI " .. tostring(idx + 1))
      if not seen[lbl] then
        seen[lbl] = true
        out[#out + 1] = { label = lbl, value = idx }
        idx = idx + 1
      end
    end
  end
  if #out == 1 then
    local fallbacks = {
      { key = "AIPersonality:Balanced",    fb = "Balanced",    value = 0 },
      { key = "AIPersonality:Rusher",      fb = "Rusher",      value = 1 },
      { key = "AIPersonality:Turtle",      fb = "Turtle",      value = 2 },
      { key = "AIPersonality:Guerilla",    fb = "Guerilla",    value = 3 },
      { key = "AIPersonality:Steamroller", fb = "Steamroller", value = 4 },
    }
    for _, f in ipairs(fallbacks) do
      out[#out + 1] = { label = widgets.str(f.key, f.fb), value = f.value }
    end
  end
  return out
end

local function ensureThreeWaySlots()
  if not s or not s.slots then
    return
  end
  for i = 1, 3 do
    if not s.slots[i] then
      s.slots[i] = {
        occupied = true,
        isHuman = (i == 1),
        subfaction = i - 1,
        aiDifficulty = 1,
        aiPersonality = -1,
      }
    end
    s.slots[i].occupied = true
    s.slots[i].isHuman = (i == 1)
    s.slots[i].aiDifficulty = math.max(0, math.min(3, tonumber(s.slots[i].aiDifficulty) or 1))
    if s.slots[i].aiPersonality == nil then
      s.slots[i].aiPersonality = -1
    end
  end
  if not s.slots[4] then
    s.slots[4] = { occupied = false, isHuman = false, subfaction = 3, aiDifficulty = 1, aiPersonality = -1 }
  elseif (s.actMode or 0) == 0 then
    s.slots[4].occupied = false
  end

  if (s.actMode or 0) == 0 then
    local used = {}
    for i = 1, 3 do
      local p = parentSuperpowerOf(s.slots[i].subfaction)
      if used[p] then
        for cand = 0, 2 do
          if not used[cand] then
            s.slots[i].subfaction = cand
            p = cand
            break
          end
        end
      end
      used[p] = true
    end
  end
end

local function syncBackendLobby()
  if not s or not game.kwMeta or not game.kwMeta.configureLobby then
    return
  end
  local act = math.max(0, math.min(3, tonumber(s.actMode) or 0))
  game.kwMeta.configureLobby({
    actMode = act,
    mapPath = THEATERS[act] or THEATERS[0],
    victoryConditionMode = s.victoryMode or 0,
    startingTiberium = s.startingTiberium or 6000,
    slots = s.slots,
  })
end

-- --- Native APT Refresh (`mg player pane` + `cbImages` + `objectives_pane_mc`) ---------------------

local function refreshNativeLobby()
  if not s or not s.screen or not s.screen.alive then
    return
  end
  ensureThreeWaySlots()

  local isFreeplay = ((s.actMode or 0) == 0)
  local facItems = {}
  for idx, fm in ipairs(MG_FACTIONS) do
    facItems[idx] = {
      label = widgets.str(fm.nameKey, fm.fallback),
      value = fm.subfaction,
    }
  end

  local diffItems = {}
  for idx, d in ipairs(AI_DIFFS) do
    diffItems[idx] = {
      label = widgets.str(d.key, d.fallback),
      value = d.value,
    }
  end

  for i = 1, 3 do
    local row = s.rows and s.rows[i]
    local sl = s.slots[i]
    local parentFac = parentSuperpowerOf(sl.subfaction)
    local fMeta = factionMetaForSubfaction(sl.subfaction)

    if row then
      if row.playerText then
        widgets.setText(row.playerText, s.playerName)
      end
      if row.status then
        local diffSel = 2
        for di, d in ipairs(diffItems) do
          if d.value == sl.aiDifficulty then
            diffSel = di
            break
          end
        end
        row.status:setItems(diffItems, diffSel)
        row.status:setEnabled(isFreeplay)
      end
      if row.faction then
        row.faction:setItems(facItems, parentFac + 1)
        row.faction:setEnabled(isFreeplay)
      end
      if row.personality then
        local pItems = personalitiesForSuperpower(parentFac)
        local pSel = 1
        for pi, p in ipairs(pItems) do
          if p.value == sl.aiPersonality then
            pSel = pi
            break
          end
        end
        sl.aiPersonality = pItems[pSel] and pItems[pSel].value or -1
        row.personality:setItems(pItems, pSel)
        row.personality:setEnabled(isFreeplay)
      end
    end

    -- KW 1.02 0x00458751: sync ID icons, color swatches, and victory objectives pane
    if s.cbImages and s.cbImages.alive then
      local iconClip = s.cbImages:child("factionIcon" .. tostring(i - 1))
      if iconClip and iconClip.alive then
        iconClip:gotoAndStop(fMeta.key)
      end
      local colorClip = s.cbImages:child("factionColor" .. tostring(i - 1))
      if colorClip and colorClip.alive then
        colorClip:gotoAndStop(fMeta.key)
      end
    end

    if s.objPane and s.objPane.alive then
      local objItem = s.objPane:child("objItem" .. tostring(i - 1))
      if objItem and objItem.alive then
        local objIcon = objItem:child("_FactionIcon")
        if objIcon and objIcon.alive then
          objIcon:gotoAndStop(fMeta.key)
        end
        widgets.setText(objItem:child("_Name"), widgets.str(fMeta.nameKey, fMeta.fallback))
        widgets.setText(objItem:child("_Objective1"), widgets.str(fMeta.obj1Key, fMeta.obj1Fallback))
        widgets.setText(objItem:child("_Objective2"), widgets.str(fMeta.obj2Key, fMeta.obj2Fallback))
      end
    end
  end
end

-- KW 1.02 0x00458A2E: selecting a faction held by another slot swaps the two slots' factions
local function onSelectSlotFaction(slotIdx, newSubfaction)
  if not s or not s.slots or not s.slots[slotIdx] then
    return
  end
  local newParent = parentSuperpowerOf(newSubfaction)
  local oldParent = parentSuperpowerOf(s.slots[slotIdx].subfaction)
  if newParent == oldParent then
    return
  end
  for j = 1, 3 do
    if j ~= slotIdx and parentSuperpowerOf(s.slots[j].subfaction) == newParent then
      s.slots[j].subfaction = oldParent
    end
  end
  s.slots[slotIdx].subfaction = newParent
  syncBackendLobby()
  refreshNativeLobby()
end

local function buildNativeOptions(main)
  if not main or not main.alive then
    return
  end
  hideZombies(main)
  -- Hide authoring/MP rules subclip at depth 105 (`MpGameSetup_MetaGame`, hidden by clipaction in retail)
  hideClip(childAtDepth(main, 105))

  s.objPane = main:child("objectives_pane_mc")
  s.cbImages = main:child("cbImages")

  local pane = childAtDepth(main, 25)
  if not pane or not pane.alive then
    return
  end
  hideZombies(pane)

  -- Localize 4 column headers (`Player`, `Faction`, `ID`, `AiPersonality`)
  local hdr = childAtDepth(pane, 42)
  if hdr and hdr.alive then
    widgets.setText(hdr:child("Player"), widgets.str("APT:Player", "Player"))
    widgets.setText(hdr:child("Faction"), widgets.str("APT:Faction", "Faction"))
    widgets.setText(hdr:child("ID"), widgets.str("GUI:MetaGameID", "ID"))
    widgets.setText(hdr:child("AiPersonality"), widgets.str("APT:AiPersonality", "AI Personality"))
  end

  local rowsClip = findChild(pane, "rows", 12)
  s.rows = {}
  if not rowsClip or not rowsClip.alive then
    return
  end

  -- Allocate higher depths on `main` for top rows so open dropdown popups layer cleanly over lower rows & `cbImages`
  local rowBaseDepths = { 18600, 18400, 18200 }

  for i = 1, 3 do
    local rowClip = rowsClip:child("~" .. tostring(i - 1))
    if rowClip and rowClip.alive then
      local row = { holder = rowClip }
      local pHolder = rowClip:child("Player")
      local fHolder = rowClip:child("PlayerTemplate")
      local aHolder = rowClip:child("AiPersonality")
      local pLabel = rowClip:child("playerLabel")
      local baseDepth = rowBaseDepths[i]

      if i == 1 then
        -- Human Commander slot (`~0`): show profile name in `playerLabel`, hide AI ComboBox placeholders
        hideClip(pHolder)
        hideClip(aHolder)
        if pLabel and pLabel.alive then
          pLabel.visible = true
          row.playerText = pLabel:child("playerText") or pLabel
          widgets.setText(row.playerText, s.playerName)
        end
      else
        -- AI Competitor slots (`~1`, `~2`): hide `playerLabel`, bind AI Difficulty & AI Personality ComboBoxes
        hideClip(pLabel)
        if pHolder then
          row.status = widgets.combobox(nil, {}, 2, function(_, val)
            s.slots[i].aiDifficulty = tonumber(val) or 1
            syncBackendLobby()
            refreshNativeLobby()
          end, {
            rect = gadgetRectIn(pHolder, main, 233, 27),
            depth = baseDepth + 10,
            maxVisible = 4,
          })
        end
        if aHolder then
          row.personality = widgets.combobox(nil, {}, 1, function(_, val)
            s.slots[i].aiPersonality = tonumber(val) or -1
            syncBackendLobby()
            refreshNativeLobby()
          end, {
            rect = gadgetRectIn(aHolder, main, 196, 27),
            depth = baseDepth + 30,
            maxVisible = 6,
          })
        end
      end

      if fHolder then
        row.faction = widgets.combobox(nil, {}, i, function(_, val)
          onSelectSlotFaction(i, val)
        end, {
          rect = gadgetRectIn(fHolder, main, 182, 27),
          depth = baseDepth + 20,
          maxVisible = 3,
        })
      end

      s.rows[i] = row
    end
  end
end

-- --- Load Global Conquest Modal (`Load Global Conquest` from MainMenu) -----------------------------

local function makeModalButton(parent, x, y, w, h, text, onClick, opts)
  opts = opts or {}
  local th = widgets.theme()
  local d = opts.depth or widgets.allocDepth(parent, 19500)
  local root = widgets.container(parent, opts.name, x, y, d)
  if not root then
    return nil
  end
  local bg = widgets.rect(root, 0, 0, w, h, opts.accent and th.bgSelected or th.bgAlt, 0.95, 1)
  local fsz = opts.fontSize or 13
  local lbl = widgets.label(root, text, 10, math.max(2, math.floor((h - fsz - 4) * 0.5)), {
    size = fsz,
    color = opts.accent and th.gold or th.textBright,
    width = w - 16,
    depth = 2,
  })
  local hit = widgets.rect(root, 0, 0, w, h, 0x000000, 0.001, 5)
  local handle = {
    clip = root,
    enabled = opts.enabled ~= false,
    over = false,
  }
  local function render()
    if not root.alive then
      return
    end
    root:clearLines()
    local bcol = not handle.enabled and th.borderDim or (handle.over and th.borderFocus or th.border)
    widgets.drawBorder(root, 0, 0, w, h, bcol, handle.over and 1.5 or 1)
    if bg and bg.alive then
      local c = not handle.enabled and th.bg or (handle.over and th.bgHover or (opts.accent and th.bgSelected or th.bgAlt))
      bg.image = string.format("color:%06x", c)
      bg.alpha = handle.enabled and 0.95 or 0.45
    end
    if lbl then
      lbl.setColor(not handle.enabled and th.textDim or (opts.accent and th.gold or th.textBright))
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
  render()
  return handle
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
  widgets.label(ov, widgets.str("APT:LoadMetagame", "LOAD GLOBAL CONQUEST"), bx + 22, by + 16, {
    size = 18,
    color = th.gold,
    depth = 3,
  })

  local saves = (game.kwMeta and game.kwMeta.listSaves and game.kwMeta.listSaves()) or {}
  s.savedList = saves
  s.selectedSaveIdx = (#saves > 0) and 1 or nil

  local rows = {}
  for i, sv in ipairs(saves) do
    local stamp = ((sv.date and sv.date ~= "") and (sv.date .. " " .. (sv.time or "")) or "")
    rows[i] = {
      cols = { sv.name or sv.file or "Save", sv.mapName or widgets.str("APT:MetaGame", "Global Conquest"), stamp },
      raw = sv,
    }
  end
  if #rows == 0 then
    rows[1] = { cols = { widgets.str("APT:NoSaveGames", "(No Global Conquest saves found)"), "", "" }, disabled = true }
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

  makeModalButton(ov, bx + 22, by + bh - 56, 150, 36, widgets.str("APT:Load", "Load"), function()
    lobby.loadSelectedSave()
  end, { accent = true, enabled = s.selectedSaveIdx ~= nil, depth = 40 })

  makeModalButton(ov, bx + 186, by + bh - 56, 140, 36, widgets.str("APT:Delete", "Delete"), function()
    if not s.selectedSaveIdx or not s.savedList[s.selectedSaveIdx] then
      return
    end
    local sv = s.savedList[s.selectedSaveIdx]
    if game.kwMeta and game.kwMeta.deleteSave then
      game.kwMeta.deleteSave(sv.file)
    end
    rebuildLoadModal()
  end, { enabled = s.selectedSaveIdx ~= nil, depth = 45 })

  makeModalButton(ov, bx + bw - 162, by + bh - 56, 140, 36, widgets.str("APT:Cancel", "Close"), function()
    lobby.closeLoadModal()
  end, { depth = 50 })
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
  s.actMode = act
  if game.kwMeta and game.kwMeta.configureLobby then
    game.kwMeta.configureLobby({ actMode = act, mapPath = THEATERS[act] or THEATERS[0] })
    local st = game.kwMeta.lobbyState and game.kwMeta.lobbyState()
    if st and st.slots then
      s.slots = st.slots
    end
  end
  ensureThreeWaySlots()
  syncBackendLobby()
  refreshNativeLobby()
  return true
end

function lobby.setSlot(slotIdx, spec)
  if not s or not s.slots or not s.slots[slotIdx] or type(spec) ~= "table" then
    return false
  end
  local dst = s.slots[slotIdx]
  if spec.occupied ~= nil then dst.occupied = spec.occupied and true or false end
  if spec.isHuman ~= nil then dst.isHuman = spec.isHuman and true or false end
  if spec.subfaction ~= nil then
    local newSf = tonumber(spec.subfaction) or dst.subfaction
    if (s.actMode or 0) == 0 and slotIdx >= 1 and slotIdx <= 3 and newSf >= 0 and newSf <= 2 then
      local oldParent = parentSuperpowerOf(dst.subfaction)
      for j = 1, 3 do
        if j ~= slotIdx and parentSuperpowerOf(s.slots[j].subfaction) == newSf then
          s.slots[j].subfaction = oldParent
        end
      end
    end
    dst.subfaction = newSf
  end
  if spec.aiDifficulty ~= nil then dst.aiDifficulty = math.max(0, math.min(3, tonumber(spec.aiDifficulty) or dst.aiDifficulty)) end
  if spec.aiPersonality ~= nil then dst.aiPersonality = tonumber(spec.aiPersonality) or dst.aiPersonality end
  syncBackendLobby()
  refreshNativeLobby()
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
      dialogs.alert("$Warning", tostring(why or "Unable to load Global Conquest save."))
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
    dialogs.alert("$Warning", tostring(why or "Failed to launch Global Conquest."))
    return false
  end
  if s and s.playBtn then
    s.playBtn.setEnabled(false)
  end
  return true
end

-- --- Screen Lifecycle ------------------------------------------------------------------------------

function lobby.onShow(screen, args)
  args = args or {}
  local subfactions = (game.kwMeta and game.kwMeta.subfactions and game.kwMeta.subfactions()) or {}
  local personalities = (game.personalities and game.personalities()) or {}
  local st = (game.kwMeta and game.kwMeta.lobbyState and game.kwMeta.lobbyState()) or {}
  local slots = st.slots
  if not slots or #slots == 0 then
    slots = {
      { occupied = true,  isHuman = true,  subfaction = 0, aiDifficulty = 1, aiPersonality = -1 },
      { occupied = true,  isHuman = false, subfaction = 1, aiDifficulty = 1, aiPersonality = -1 },
      { occupied = true,  isHuman = false, subfaction = 2, aiDifficulty = 1, aiPersonality = -1 },
      { occupied = false, isHuman = false, subfaction = 3, aiDifficulty = 1, aiPersonality = -1 },
    }
  end

  s = {
    screen = screen,
    subfactions = subfactions,
    personalities = personalities,
    playerName = (game.currentProfile and game.currentProfile()) or widgets.str("APT:Player", "Player"),
    actMode = (args.actMode ~= nil) and args.actMode or (st.actMode or 0),
    victoryMode = st.victoryConditionMode or 0,
    startingTiberium = st.startingTiberium or 6000,
    slots = slots,
    rows = {},
    loadModalOpen = (args.openLoad == true),
  }

  -- Settle `metagamelobby` root timeline at `_open` stop frame (0-based f9 -> Lua frame 10)
  screen:gotoAndStop(10)
  hideZombies(screen)
  hideClip(screen:child("Difficulty"))

  -- Clear ShellBackground's unused 'TITLE\r' and set SkirmishTitle.Header to $METAGAME
  shell.title(screen, "")
  local titleClip = screen:child("SkirmishTitle")
  if titleClip and titleClip.alive then
    titleClip.alpha = 1
    widgets.setText(
      titleClip:child("Header") or titleClip,
      widgets.str("APT:MetaGame", widgets.str("$METAGAME", "Global Conquest"))
    )
  end

  -- Load `metagamelobbyoptions` into `options_mc` and settle at `_open` stop frame (0-based f5 -> Lua frame 6)
  local optClip = screen:child("options_mc")
  if optClip and optClip.alive then
    optClip.visible = true
    optClip.enabled = true
    if #optClip:children() == 0 then
      optClip:loadMovie("metagamelobbyoptions")
    end
    optClip:gotoAndStop(6)
    hideZombies(optClip)
    local main = optClip:child("main") or childAtDepth(optClip, 1)
    if main and main.alive then
      main.visible = true
      main.alpha = 1
      buildNativeOptions(main)
    end
  end

  -- Wire native bottom `ShellButtons Small` (`lobby.Nav.MainMenu` & `lobby.Nav.StartGame`)
  local nav = screen:find("lobby.Nav")
  if nav and nav.alive then
    nav.visible = true
    s.backBtn = widgets.button(nav:child("MainMenu"), "$MainMenu", function()
      syncBackendLobby()
      shell.back("main")
    end)
    s.playBtn = widgets.button(nav:child("StartGame"), "$APT:StartGame", function()
      lobby.startGame()
    end)
  end

  if args.actMode ~= nil then
    lobby.setActMode(args.actMode)
  else
    ensureThreeWaySlots()
    syncBackendLobby()
    refreshNativeLobby()
  end

  if s.loadModalOpen then
    rebuildLoadModal()
  end
end

function lobby.onHide()
  if s then
    for _, row in pairs(s.rows or {}) do
      if row.status and row.status.close then row.status:close(true) end
      if row.faction and row.faction.close then row.faction:close(true) end
      if row.personality and row.personality.close then row.personality:close(true) end
    end
    if s.loadModal and s.loadModal.alive then
      s.loadModal:remove()
    end
  end
  widgets.resetScreenState("metagamelobby")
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
    syncBackendLobby()
    shell.back("main")
    return true
  end
  return false
end

return lobby
