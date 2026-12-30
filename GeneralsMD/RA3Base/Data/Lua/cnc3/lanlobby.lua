-- cnc3/lanlobby.lua -- Unified Kane's Wrath ("kw") & C&C3: Tiberium Wars ("cc3") LAN Multiplayer controller.
--
-- Drives the 3-state synchronized LAN architecture inside `lanlobby.manifest` + `LanOpenPlay:loadMovie("lanopenplay")`:
--   1. `_lobby`: Local nickname `LanLobby::NameEntry`, sortable room list `AptLobby::GamesList` (double-click joins),
--      lobby player list `ChatPlayers`, wide chat `Chat` + `ChatEntry` + `EnterButton`, `JoinGame`, `CreateGame`,
--      `Refresh`, `MainButtons.MainMenu`, and `MainButtons.Options`.
--   2. `_host`: Host game setup (`HostMain`) reusing `MpGameSetup_Matrix` (8 slots `~0`..`~7` with Kick buttons 1..7,
--      Ready indicators, Player/AI, Faction, Personality, Team, Color, Handicap), `MpGameSetup_Settings` (Map & Rules
--      tabs with clickable 1..N start spots), narrow room chat, `MainButtons.CancelHost`, and `MainButtons.PlayGame`.
--   3. `_join`: Client game setup (`JoinMain`) reusing `MpGameSetup_Matrix` (with interactive Ready checkbox for local
--      slot and editable local Faction/Team/Color/Handicap), read-only `_client` Map & Rules view with clickable local
--      start-spot selection, narrow room chat, and `MainButtons.CancelJoin`.

local ui = require("ui")
local widgets = require("cnc3.widgets")
local dialogs = require("cnc3.dialogs")
local shell = require("cnc3.shell")

local lanlobby = {}

local SLOTS = 8
local LIST_SYNC_MS = 400
local MAX_CHAT_HISTORY = 120
local DEFAULT_SPEED = 30

local HOST_SLOT_STATES = { "open", "easy", "medium", "hard", "brutal", "closed" }
local STATE_KEYS = {
  open   = { key = "GUI:Open",     fallback = "Open" },
  easy   = { key = "GUI:EasyAI",   fallback = "Easy AI" },
  medium = { key = "GUI:MediumAI", fallback = "Medium AI" },
  hard   = { key = "GUI:HardAI",   fallback = "Hard AI" },
  brutal = { key = "GUI:BrutalAI", fallback = "Brutal AI" },
  closed = { key = "GUI:Closed",   fallback = "Closed" },
}

local s = nil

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

local function findDescendant(root, targetName, maxDepth)
  if not root or not root.alive or (maxDepth or 5) <= 0 then
    return nil
  end
  local direct = root:child(targetName)
  if direct then
    return direct
  end
  for _, ch in ipairs(root:children()) do
    if ch.kind == "movieclip" then
      local found = findDescendant(ch, targetName, (maxDepth or 5) - 1)
      if found then
        return found
      end
    end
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
    sx1, sy1 = widgets.toStage(holder, defaultW or 180, defaultH or 26)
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

local function destroyInputs()
  if not s then
    return
  end
  if s.nameDebounceTimer then
    ui.cancel(s.nameDebounceTimer)
    s.nameDebounceTimer = nil
  end
  if not s.textInputs then
    return
  end
  for _, inp in ipairs(s.textInputs) do
    if inp and inp.destroy then
      inp:destroy()
    end
  end
  s.textInputs = {}
end

local function trackInput(inp)
  if s and inp then
    s.textInputs[#s.textInputs + 1] = inp
  end
  return inp
end

-- --- Shared Chat & LAN helpers ---------------------------------------------------------------------

local function appendChat(line, colorHex)
  if not s or not line or line == "" then
    return
  end
  local th = widgets.theme()
  s.chatHistory[#s.chatHistory + 1] = {
    label = tostring(line),
    color = colorHex or th.text,
  }
  while #s.chatHistory > MAX_CHAT_HISTORY do
    table.remove(s.chatHistory, 1)
  end
  if s.chatList then
    s.chatList:setItems(s.chatHistory, nil)
    s.chatList:scrollTo(#s.chatHistory)
  end
end

local function reportLanResult(ok, why)
  if not ok and why and why ~= "" then
    local th = widgets.theme()
    appendChat("[!] " .. tostring(why), th.gold)
  end
  return ok, why
end

local function sendChatMessage()
  if not s or not s.chatInput then
    return
  end
  local msg = s.chatInput:text():gsub("^%s+", ""):gsub("%s+$", "")
  if msg == "" then
    return
  end
  local ok, why = game.lan.chat(msg)
  if ok then
    s.chatInput:setText("")
  else
    reportLanResult(ok, why)
  end
end

local function findMap(fileOrName)
  if not s or not fileOrName or fileOrName == "" then
    return nil
  end
  local q = string.lower(tostring(fileOrName))
  for _, m in ipairs(s.maps) do
    if string.lower(m.file or "") == q or string.lower(m.name or "") == q then
      return m
    end
  end
  local stem = q:match("([^\\/]+)%.map$")
  if stem then
    for _, m in ipairs(s.maps) do
      if string.lower(m.name or "") == stem then
        return m
      end
    end
  end
  return nil
end

local function mapTitleOf(fileOrName)
  local m = findMap(fileOrName)
  if m then
    return m.title or m.name or fileOrName
  end
  return (tostring(fileOrName or ""):match("([^\\/]+)%.map$")) or tostring(fileOrName or "")
end

local function bindChatPanel(chatPanel, isLobbyWide)
  if not chatPanel or not chatPanel.alive then
    return
  end
  -- `_lobby` wide frame settles at Lua frame 13; `_gameSetup` narrow frame settles at Lua frame 24
  chatPanel:gotoAndStop(isLobbyWide and 13 or 24)
  local hdr = childAtDepth(chatPanel, 4)
  if hdr then
    widgets.setText(hdr, widgets.str("$HeaderChat", "Chat"))
  end

  local listHolder = chatPanel:child("Chat")
  if listHolder then
    s.chatList = widgets.listbox(nil, {
      rect = gadgetRectIn(listHolder, chatPanel, isLobbyWide and 624 or 393, 178),
      rowHeight = 20,
      fontSize = 12,
    })
    s.chatList:setItems(s.chatHistory, nil)
    if #s.chatHistory > 0 then
      s.chatList:scrollTo(#s.chatHistory)
    end
  end

  local entryHolder = chatPanel:child("ChatEntry")
  if entryHolder then
    s.chatInput = trackInput(widgets.textinput(nil, "", nil, {
      rect = gadgetRectIn(entryHolder, chatPanel, isLobbyWide and 588 or 365, 24),
      maxLength = 120,
      placeholder = widgets.str("GUI:ChatPrompt", "Type message and press Enter..."),
      onEnter = function()
        sendChatMessage()
      end,
    }))
  end

  local enterClip = chatPanel:child("EnterButton")
  if enterClip then
    s.chatSendBtn = widgets.button(enterClip, "", function()
      sendChatMessage()
    end, { isKick = true })
  end
end

-- --- View 1: `_lobby` ------------------------------------------------------------------------------

local function updateLobbyActionButtons()
  if not s or s.viewMode ~= "_lobby" then
    return
  end
  local open = game.lan.isOpen and game.lan.isOpen() or false
  local selIdx = s.gamesList and s.gamesList:selected() or nil
  local g = selIdx and s.displayedGames and s.displayedGames[selIdx] or nil
  if s.joinBtn then
    s.joinBtn.setEnabled(open and g ~= nil and not g.inProgress and (g.open or 0) > 0)
  end
  if s.hostBtn then
    s.hostBtn.setEnabled(open)
  end
end

local function joinSelectedGame(rowOverride)
  if not s then
    return false
  end
  if s.nameInput then
    local typed = s.nameInput:text():gsub("^%s+", ""):gsub("%s+$", "")
    if typed ~= "" and typed ~= game.lan.name() then
      game.lan.setName(typed)
    end
  end
  local entry = rowOverride
  if not entry and s.gamesList then
    local idx = s.gamesList:selected()
    entry = idx and s.displayedGames and s.displayedGames[idx] or nil
  end
  if not entry or not entry.rawIndex then
    return false
  end
  local ok, why = game.lan.join(entry.rawIndex)
  if not ok then
    reportLanResult(ok, why)
    dialogs.notify(tostring(why or "Unable to join LAN game."))
  end
  return ok, why
end

local function hostLanGame()
  if not s then
    return false
  end
  if s.nameInput then
    local typed = s.nameInput:text():gsub("^%s+", ""):gsub("%s+$", "")
    if typed ~= "" and typed ~= game.lan.name() then
      game.lan.setName(typed)
    end
  end
  local ok, why = game.lan.host()
  if not ok then
    reportLanResult(ok, why)
    dialogs.alert("$Warning", tostring(why or "Unable to host LAN game."))
  end
  return ok, why
end

local function refreshLobbyLists(force)
  if not s or s.viewMode ~= "_lobby" then
    return
  end
  local th = widgets.theme()
  local rawPlayers = (game.lan.players and game.lan.players()) or {}
  local rawGames = (game.lan.games and game.lan.games()) or {}

  -- Compute lightweight change signature so idle frames don't interrupt double-clicks or scrolling
  local sigParts = { "P", tostring(#rawPlayers) }
  for _, p in ipairs(rawPlayers) do
    sigParts[#sigParts + 1] = tostring(p.name) .. "@" .. tostring(p.ip)
  end
  sigParts[#sigParts + 1] = "|G" .. tostring(s.gameSortMode) .. (s.gameSortDesc and "-" or "+")
  for _, g in ipairs(rawGames) do
    sigParts[#sigParts + 1] = string.format("%s:%s:%s:%d:%d:%s",
      tostring(g.ip), tostring(g.name), tostring(g.map), g.players or 0, g.open or 0, tostring(g.inProgress))
  end
  local sig = table.concat(sigParts, ";")
  if not force and sig == s.lastLobbySig then
    updateLobbyActionButtons()
    return
  end
  s.lastLobbySig = sig

  -- Players list
  if s.playersList then
    local myName = (game.lan.name and game.lan.name()) or ""
    local pRows = {}
    for i, p in ipairs(rawPlayers) do
      local isMe = (p.name == myName)
      pRows[i] = {
        label = p.name or "Player",
        color = isMe and th.gold or th.text,
        swatch = isMe and th.gold or nil,
      }
    end
    s.playersList:setItems(pRows, nil)
  end

  -- Games list (sorted while preserving rawIndex for `game.lan.join(rawIndex)`)
  local prevIdx = s.gamesList and s.gamesList:selected() or nil
  local prevIp = prevIdx and s.displayedGames and s.displayedGames[prevIdx] and s.displayedGames[prevIdx].ip or nil

  local entries = {}
  for idx, g in ipairs(rawGames) do
    local statusStr = g.inProgress and widgets.str("GUI:InProgress", "In Game")
      or ((g.open or 0) <= 0 and widgets.str("GUI:Full", "Full") or widgets.str("GUI:Open", "Open"))
    entries[idx] = {
      rawIndex = idx,
      name = g.name or "Host",
      map = g.map or "",
      mapTitle = mapTitleOf(g.map),
      ip = g.ip,
      players = g.players or 0,
      open = g.open or 0,
      inProgress = g.inProgress and true or false,
      statusText = statusStr,
    }
  end

  local mode = s.gameSortMode or "status"
  local asc = not s.gameSortDesc
  table.sort(entries, function(a, b)
    if mode == "name" then
      local na, nb = string.lower(a.name), string.lower(b.name)
      if na ~= nb then
        if asc then return na < nb else return na > nb end
      end
    elseif mode == "map" then
      local ma, mb = string.lower(a.mapTitle), string.lower(b.mapTitle)
      if ma ~= mb then
        if asc then return ma < mb else return ma > mb end
      end
    elseif mode == "players" then
      if a.players ~= b.players then
        if asc then return a.players < b.players else return a.players > b.players end
      end
    else
      local sa = a.inProgress and 2 or (a.open <= 0 and 1 or 0)
      local sb = b.inProgress and 2 or (b.open <= 0 and 1 or 0)
      if sa ~= sb then
        if asc then return sa < sb else return sa > sb end
      end
    end
    return a.rawIndex < b.rawIndex
  end)

  s.displayedGames = entries
  if s.gamesList then
    local gRows = {}
    local nextSel = (#entries > 0) and 1 or nil
    for i, e in ipairs(entries) do
      local statusColor = e.inProgress and th.textDim or (e.open <= 0 and th.accent or th.gold)
      local countStr = string.format("%d/%d", e.players, e.players + e.open)
      gRows[i] = {
        label = string.format("[%s] %s - %s (%s)", e.statusText, e.name, e.mapTitle, countStr),
        cols = { e.statusText, e.name, e.mapTitle, countStr },
        colColors = { statusColor, e.inProgress and th.textDim or nil, nil, th.gold },
        game = e,
        rawIndex = e.rawIndex,
      }
      if prevIp and e.ip == prevIp then
        nextSel = i
      end
    end
    s.gamesList:setItems(gRows, nextSel)
  end

  updateLobbyActionButtons()
end

-- --- Views 2 & 3: `_host` / `_join` (`MpGameSetup`) ------------------------------------------------

local setViewMode
local refreshSetupView

local function isOccupied(slot)
  return slot and slot.state ~= "closed" and slot.state ~= "open"
end

local function isAIState(st)
  return st == "easy" or st == "medium" or st == "hard" or st == "brutal"
end

local function isPlaying(slot)
  return isOccupied(slot) and slot.faction ~= -2
end

local function factionSideMatches(ps, factionEntry)
  if not ps or not factionEntry then
    return false
  end
  local a = string.lower(tostring(ps)):gsub("^faction", "")
  local bSide = string.lower(tostring(factionEntry.side or "")):gsub("^faction", "")
  local bName = string.lower(tostring(factionEntry.name or "")):gsub("^faction", "")
  return (a ~= "" and (a == bSide or a == bName))
end

local function filteredPersonalities(factionTemplate)
  local fEntry = nil
  for _, f in ipairs((s and s.factions) or {}) do
    if f.template == factionTemplate then
      fEntry = f
      break
    end
  end
  local specific, universal, seenLabels = {}, {}, {}
  for _, p in ipairs((s and s.personalities) or {}) do
    local sides = p.sides or {}
    if #sides == 0 then
      universal[#universal + 1] = p
    else
      local isRandomSide, matches = false, false
      for _, ps in ipairs(sides) do
        local clean = string.lower(tostring(ps)):gsub("^faction", "")
        if clean == "random" then
          isRandomSide = true
        end
        if fEntry and factionSideMatches(ps, fEntry) then
          matches = true
        end
      end
      if factionTemplate == -1 and isRandomSide then
        universal[#universal + 1] = p
      elseif matches then
        specific[#specific + 1] = p
        if p.label and p.label ~= "" then
          seenLabels[p.label] = true
        end
      end
    end
  end
  local out = {}
  if factionTemplate >= 0 and #specific > 0 then
    for _, p in ipairs(specific) do
      out[#out + 1] = p
    end
    for _, p in ipairs(universal) do
      if not (p.label and seenLabels[p.label]) then
        out[#out + 1] = p
      end
    end
  else
    for _, p in ipairs(universal) do
      out[#out + 1] = p
    end
  end
  return out
end

local function currentLanMap()
  local st = s and s.lanSetup
  if st and st.map then
    local m = findMap(st.map)
    if m then
      return m
    end
  end
  return s and s.maps and s.maps[1] or nil
end

local function contrastTextColor(rgb)
  if not rgb then
    return 0xFFFFFF
  end
  local r = (rgb >> 16) & 0xFF
  local g = (rgb >> 8) & 0xFF
  local b = rgb & 0xFF
  return (0.299 * r + 0.587 * g + 0.114 * b) > 155 and 0x120808 or 0xFFFFFF
end

local function lanSlotDisplayColor(slotIdx)
  local st = s and s.lanSetup
  local sl = st and st.slots and st.slots[slotIdx]
  if sl and sl.color and sl.color >= 0 and s.colors and s.colors[sl.color + 1] then
    return s.colors[sl.color + 1].color
  end
  local th = widgets.theme()
  return (sl and sl["local"]) and th.gold or th.accent
end

local function cycleLanStartPosition(pos0)
  local st = s and s.lanSetup
  if not st or st.starting then
    return
  end
  local slots = st.slots or {}
  local isHost = st.host and true or false
  local localIdx = st.localSlot or 1

  local function controllable(i)
    local sl = slots[i]
    return sl and ((i == localIdx) or (isHost and isAIState(sl.state)))
  end

  local function assignSpot(i, p)
    if i == localIdx then
      reportLanResult(game.lan.setMine({ position = p }))
    else
      reportLanResult(game.lan.setSlotOptions(i, { position = p }))
    end
  end

  local owner = nil
  for i = 1, SLOTS do
    local sl = slots[i]
    if sl and isPlaying(sl) and sl.position == pos0 then
      owner = i
      break
    end
  end

  if owner and not controllable(owner) then
    return
  end

  if not isHost then
    assignSpot(localIdx, (owner == localIdx) and -1 or pos0)
  else
    local m = currentLanMap()
    local cap = math.min(SLOTS, (m and m.players) or SLOTS)
    local nextSlot = nil
    for i = (owner or 0) + 1, cap do
      if controllable(i) and isPlaying(slots[i]) then
        nextSlot = i
        break
      end
    end
    if owner then
      assignSpot(owner, -1)
    end
    if nextSlot then
      assignSpot(nextSlot, pos0)
    end
  end

  s.lanSetup = game.lan.setup() or s.lanSetup
  refreshSetupView()
end

local function rebuildLanStartMarkers()
  if not s then
    return
  end
  if s.markersRoot and s.markersRoot.alive then
    s.markersRoot:remove()
  end
  s.markersRoot = nil
  s.positionButtons = {}

  if s.activeTab ~= "map" or not s.previewClip or not s.previewClip.alive then
    return
  end

  local m = currentLanMap()
  if not m then
    return
  end
  if m.preview and m.preview ~= "" then
    s.previewClip.image = "file:" .. m.preview
    s.previewClip.imageFits = true
  end

  local anchor = s.setupContainer or s.screen
  if not anchor or not anchor.alive then
    return
  end
  local hp = s.previewClip.parent
  local lx0, ly0, lx1, ly1 = s.previewClip:localBounds()
  local sx0, sy0, sx1, sy1
  if hp and lx0 and lx1 and math.abs(lx1 - lx0) > 4 then
    sx0, sy0 = widgets.toStage(hp, lx0, ly0)
    sx1, sy1 = widgets.toStage(hp, lx1, ly1)
  else
    sx0, sy0 = widgets.toStage(s.previewClip, 0, 0)
    sx1, sy1 = widgets.toStage(s.previewClip, 128, 128)
  end
  local ax0, ay0 = widgets.toStage(anchor, 0, 0)
  local px = math.min(sx0, sx1) - ax0
  local py = math.min(sy0, sy1) - ay0
  local pw = math.max(32, math.abs(sx1 - sx0))
  local ph = math.max(32, math.abs(sy1 - sy0))

  local root = widgets.container(anchor, "lan_start_spots", px, py)
  if not root then
    return
  end
  s.markersRoot = root

  local th = widgets.theme()
  local slots = (s.lanSetup and s.lanSetup.slots) or {}
  local count = math.min(SLOTS, math.max(m.players or 2, #(m.starts or {})))
  local badgeSize = 22
  local half = 11

  for k = 1, count do
    local pos0 = k - 1
    local st = m.starts and m.starts[k]
    local nx, ny
    if st and type(st.x) == "number" and type(st.y) == "number" then
      nx, ny = st.x, st.y
    else
      local ang = ((k - 1) / math.max(1, count)) * math.pi * 2 - math.pi * 0.75
      nx, ny = 0.5 + 0.34 * math.cos(ang), 0.5 + 0.34 * math.sin(ang)
    end
    local cx = math.max(half + 2, math.min(pw - half - 2, math.floor(nx * pw + 0.5)))
    local cy = math.max(half + 2, math.min(ph - half - 2, math.floor(ny * ph + 0.5)))

    local owner = nil
    for i = 1, SLOTS do
      local sl = slots[i]
      if sl and isPlaying(sl) and sl.position == pos0 then
        owner = i
        break
      end
    end

    local marker = widgets.container(root, "lanspot_" .. tostring(k), cx - half, cy - half, 100 + k * 4)
    local fillCol = owner and lanSlotDisplayColor(owner) or th.bg
    widgets.rect(marker, 0, 0, badgeSize, badgeSize, fillCol, owner and 0.96 or 0.84, 1)
    local lbl = widgets.label(marker, owner and tostring(owner) or "X", 0, 0, {
      size = 13,
      align = "center",
      width = badgeSize,
      boxHeight = badgeSize,
      color = owner and contrastTextColor(fillCol) or th.textDim,
      outline = owner == nil,
      shadow = owner ~= nil,
      depth = 2,
    })
    local hit = widgets.rect(marker, 0, 0, badgeSize, badgeSize, 0x000000, 0.001, 5)
    local over = false
    local function drawBorder()
      if not marker.alive then
        return
      end
      marker:clearLines()
      widgets.drawBorder(marker, 0, 0, badgeSize, badgeSize, over and th.gold or (owner and 0xFFFFFF or th.border), over and 1.8 or 1.2)
      if not owner and lbl then
        lbl.setColor(over and th.gold or th.textDim)
      end
    end
    if hit then
      hit:on("enter", function()
        over = true
        drawBorder()
      end)
      hit:on("leave", function()
        over = false
        drawBorder()
      end)
      hit:on("click", function()
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        cycleLanStartPosition(pos0)
      end)
    end
    drawBorder()
    s.positionButtons[k] = {
      clip = marker,
      owner = owner,
      position = pos0,
      click = function()
        cycleLanStartPosition(pos0)
      end,
    }
  end
end

local function sortedSetupMaps()
  local list = {}
  for i, m in ipairs((s and s.maps) or {}) do
    list[i] = m
  end
  local mode = (s and s.mapSortMode) or "players"
  local asc = not (s and s.mapSortDesc)
  table.sort(list, function(a, b)
    if mode == "name" then
      local ta, tb = string.lower(a.title or a.name or ""), string.lower(b.title or b.name or "")
      if ta ~= tb then
        if asc then return ta < tb else return ta > tb end
      end
    end
    local pa, pb = (a.players or 0), (b.players or 0)
    if pa ~= pb then
      if asc then return pa < pb else return pa > pb end
    end
    local ta, tb = string.lower(a.title or a.name or ""), string.lower(b.title or b.name or "")
    if ta ~= tb then
      return ta < tb
    end
    return tostring(a.file or "") < tostring(b.file or "")
  end)
  return list
end

local function refreshLanMapTab()
  if not s or s.activeTab ~= "map" then
    return
  end
  local m = currentLanMap()
  if s.mapList then
    s.displayedMaps = sortedSetupMaps()
    local th = widgets.theme()
    local rows = {}
    local sel = 1
    for i, entry in ipairs(s.displayedMaps) do
      local pTag = string.format("[%dP]", entry.players or 2)
      rows[i] = {
        label = string.format("%s %s", pTag, entry.title or entry.name or ""),
        cols = { entry.title or entry.name or "", pTag },
        colColors = { nil, th.gold },
        map = entry,
      }
      if m and string.lower(entry.file or "") == string.lower(m.file or "") then
        sel = i
      end
    end
    s.mapList:setItems(rows, sel)
    s.mapList:setEnabled(s.lanSetup and s.lanSetup.host and not s.lanSetup.starting)
  end
  if s.clientMapHeaderClip then
    widgets.setText(s.clientMapHeaderClip, widgets.str("$Map", "Selected Map"))
  end
  if s.clientMapTitleClip then
    local titleStr = m and string.format("%s [%dP]", m.title or m.name or "", m.players or 2) or mapTitleOf(s.lanSetup and s.lanSetup.map)
    widgets.setText(s.clientMapTitleClip, titleStr)
  end
  rebuildLanStartMarkers()
end

local function refreshLanRulesTab()
  if not s or s.activeTab ~= "rules" then
    return
  end
  local st = s.lanSetup
  local editable = st and st.host and not st.starting or false
  if s.moneyMenu then
    local sel = 1
    for i, v in ipairs(s.moneyValues or {}) do
      if st and v == st.money then
        sel = i
        break
      end
    end
    s.moneyMenu:select(sel)
    s.moneyMenu:setEnabled(editable)
  end
  if s.speedSlider then
    s.speedSlider.setValue(s.gameSpeed or DEFAULT_SPEED)
    s.speedSlider.setEnabled(editable)
  end
  if s.cratesCheck then
    s.cratesCheck.setChecked(st and st.randomCrates and true or false)
    s.cratesCheck.setEnabled(editable)
  end
  if s.defaultsBtn then
    s.defaultsBtn.setEnabled(editable)
  end
end

local function refreshLanMatrix()
  if not s or not s.rows then
    return
  end
  local st = s.lanSetup
  if not st then
    return
  end
  local isHost = st.host and true or false
  local starting = st.starting and true or false
  local m = currentLanMap()
  local mapPlayers = (m and m.players) or 8

  for i = 1, SLOTS do
    local row = s.rows[i]
    local sl = (st.slots and st.slots[i]) or {
      state = "closed", name = "", personality = "", faction = -1, color = -1,
      team = -1, position = -1, handicap = 0, accepted = false, hasMap = true, ["local"] = false,
    }
    if row then
      local occ = isOccupied(sl)
      local playing = isPlaying(sl)
      local isMine = sl["local"] and true or (st.localSlot == i)
      local canEditOptions = (not starting) and (isMine or (isHost and isAIState(sl.state)))

      -- 1. Player / Slot State
      if row.status then
        if sl.state == "player" then
          local pname = (sl.name and sl.name ~= "") and sl.name or ("Player " .. tostring(i))
          if isHost and not isMine and not starting then
            row.status:setItems({
              { label = pname, value = "player" },
              { label = widgets.str(STATE_KEYS.open.key, STATE_KEYS.open.fallback), value = "open" },
              { label = widgets.str(STATE_KEYS.closed.key, STATE_KEYS.closed.fallback), value = "closed" },
            }, 1)
            row.status:setEnabled(true)
          else
            row.status:setItems({ { label = pname, value = "player" } }, 1)
            row.status:setEnabled(false)
          end
        elseif isHost and not starting and i <= mapPlayers then
          local items, sel = {}, 1
          for idx, stateId in ipairs(HOST_SLOT_STATES) do
            local sp = STATE_KEYS[stateId]
            items[idx] = { label = widgets.str(sp.key, sp.fallback), value = stateId }
            if stateId == sl.state then
              sel = idx
            end
          end
          row.status:setItems(items, sel)
          row.status:setEnabled(true)
        else
          local sp = STATE_KEYS[sl.state] or STATE_KEYS.closed
          row.status:setItems({ { label = widgets.str(sp.key, sp.fallback), value = sl.state } }, 1)
          row.status:setEnabled(false)
        end
      end

      -- 2. Faction
      if row.faction then
        if occ then
          local fItems = {}
          local randomLabel = widgets.str("GUI:RandomSide", "Random")
          local observerLabel = widgets.str("INI:FactionObserver", "Observer")
          for _, f in ipairs(s.factions or {}) do
            if f.template == -1 and f.label and f.label ~= "" then
              randomLabel = f.label
            elseif f.template == -2 and f.label and f.label ~= "" then
              observerLabel = f.label
            end
          end
          fItems[#fItems + 1] = { label = randomLabel, value = -1, side = "Random" }
          for _, f in ipairs(s.factions or {}) do
            if f.template >= 0 then
              fItems[#fItems + 1] = {
                label = (f.label and f.label ~= "") and f.label or widgets.str(f.name, f.side or f.name),
                value = f.template,
                side = f.side or f.name,
              }
            end
          end
          if sl.state == "player" then
            fItems[#fItems + 1] = { label = observerLabel, value = -2, side = "Observer" }
          end
          local fSel = 1
          for idx, it in ipairs(fItems) do
            if it.value == sl.faction then
              fSel = idx
              break
            end
          end
          row.faction:setItems(fItems, fSel)
          row.faction:setEnabled(canEditOptions)
        else
          row.faction:setItems({ { label = "-", value = -1 } }, 1)
          row.faction:setEnabled(false)
        end
      end

      -- 3. AI Personality
      if row.personality then
        if occ and isAIState(sl.state) then
          local pList = filteredPersonalities(sl.faction)
          local pItems = { { label = widgets.str("GUI:Random", "Random"), value = "" } }
          local pSel = 1
          for _, p in ipairs(pList) do
            pItems[#pItems + 1] = { label = widgets.str(p.label, p.name), value = p.name }
            if p.name == sl.personality then
              pSel = #pItems
            end
          end
          row.personality:setItems(pItems, pSel)
          row.personality:setEnabled((not starting) and isHost and #pItems > 1)
        else
          row.personality:setItems({ { label = "-", value = "" } }, 1)
          row.personality:setEnabled(false)
        end
      end

      -- 4. Team (-1 none, 0..3 Team 1..4)
      if row.team then
        local tItems = {
          { label = widgets.str("Team:0", "-"), value = -1 },
          { label = widgets.str("Team:1", "1"), value = 0 },
          { label = widgets.str("Team:2", "2"), value = 1 },
          { label = widgets.str("Team:3", "3"), value = 2 },
          { label = widgets.str("Team:4", "4"), value = 3 },
        }
        local tSel = 1
        for idx, it in ipairs(tItems) do
          if it.value == sl.team then
            tSel = idx
            break
          end
        end
        row.team:setItems(tItems, occ and tSel or 1)
        row.team:setEnabled(playing and canEditOptions)
      end

      -- 5. Color
      if row.color then
        local taken = {}
        for k = 1, SLOTS do
          if k ~= i then
            local other = st.slots and st.slots[k]
            if other and isPlaying(other) and other.color and other.color >= 0 then
              taken[other.color] = true
            end
          end
        end
        local cItems = { { label = "?", value = -1 } }
        local cSel = 1
        for idx, c in ipairs(s.colors or {}) do
          local cIdx = idx - 1
          if not taken[cIdx] or sl.color == cIdx then
            cItems[#cItems + 1] = { label = c.label or tostring(idx), value = cIdx, color = c.color }
            if sl.color == cIdx then
              cSel = #cItems
            end
          end
        end
        row.color:setItems(cItems, playing and cSel or 1)
        row.color:setEnabled(playing and canEditOptions)
      end

      -- 6. Handicap
      if row.handicap then
        local hVal = sl.handicap or 0
        if hVal > 0 then
          hVal = -hVal
        end
        local hItems, hSel = {}, 1
        for step = 0, 95, 5 do
          local v = (step == 0) and 0 or -step
          hItems[#hItems + 1] = {
            label = widgets.str("GUI:Handicap" .. tostring(step), step == 0 and "0%" or ("-" .. tostring(step) .. "%")),
            value = v,
          }
          if v == hVal then
            hSel = #hItems
          end
        end
        row.handicap:setItems(hItems, playing and hSel or 1)
        row.handicap:setEnabled(playing and ((not starting) and (isMine or isHost)))
      end

      -- 7. Native Ready indicator / interactive accept button
      if row.readyClip and row.readyClip.alive then
        if sl.state == "player" then
          row.readyClip.visible = true
          if (isHost and i == 1) or (isHost and isMine) then
            row.readyClip:gotoAndStop(70) -- `_disabledChecked`
            row.readyClickable = false
          elseif isMine and not isHost then
            if sl.accepted then
              row.readyClip:gotoAndStop(70) -- `_disabledChecked`
              row.readyClickable = false
            elseif sl.hasMap and not starting then
              row.readyClip:gotoAndStop(24) -- `_enabledUnchecked`
              row.readyClickable = true
            else
              row.readyClip:gotoAndStop(54) -- `_disabledUnchecked`
              row.readyClickable = false
            end
          else
            row.readyClip:gotoAndStop(sl.accepted and 70 or 54)
            row.readyClickable = false
          end
        else
          row.readyClip:gotoAndStop(9) -- `_none`
          row.readyClip.visible = false
          row.readyClickable = false
        end
      end

      -- 8. Host Kick button (slots 2..8)
      if s.kickButtons and s.kickButtons[i] then
        local canKick = isHost and not starting and i > 1 and not isMine and isOccupied(sl)
        s.kickButtons[i].setEnabled(canKick)
      end
    end
  end

  if s.playBtn then
    s.playBtn.setEnabled(isHost and not starting)
  end
end

refreshSetupView = function()
  if not s or (s.viewMode ~= "_host" and s.viewMode ~= "_join") then
    return
  end
  s.lanSetup = game.lan.setup() or s.lanSetup
  refreshLanMatrix()
  if s.activeTab == "map" then
    refreshLanMapTab()
  else
    refreshLanRulesTab()
  end
end

local function bindLanSettingsTabs(settings)
  if not settings or not settings.alive then
    return
  end
  local twoTabsFrame = childAtDepth(settings, 15)
  if twoTabsFrame then
    twoTabsFrame:gotoAndStop("_twoTabs")
  end
  local tabButtons = settings:child("TabButtons")
  if not tabButtons then
    return
  end
  hideClip(tabButtons:child("BroadcastTab"))

  local mapLabel = widgets.str("$TabMap", "Map")
  local rulesLabel = widgets.str("$TabRules", "Rules")

  local mapTabBtn = tabButtons:child("MapTab")
  if mapTabBtn then
    widgets.setText(mapTabBtn, mapLabel)
    mapTabBtn.visible = (s.activeTab ~= "map")
    local hit = mapTabBtn:child("bttn") or mapTabBtn
    hit:on("click", function()
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      lanlobby.selectTab("map")
    end)
  end

  local rulesTabBtn = tabButtons:child("RulesTab")
  if rulesTabBtn then
    widgets.setText(rulesTabBtn, rulesLabel)
    rulesTabBtn.visible = (s.activeTab ~= "rules")
    local hit = rulesTabBtn:child("bttn") or rulesTabBtn
    hit:on("click", function()
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      lanlobby.selectTab("rules")
    end)
  end

  local activeMapHdr = settings:child("TabMap")
  if activeMapHdr then
    widgets.setText(activeMapHdr, mapLabel)
  end
  local activeRulesHdr = settings:child("TabRules")
  if activeRulesHdr then
    widgets.setText(activeRulesHdr, rulesLabel)
  end
end

local function buildLanSettingsTab()
  if not s or not s.settings or not s.settings.alive then
    return
  end
  if s.moneyMenu and s.moneyMenu.close then
    s.moneyMenu:close(true)
  end
  if s.markersRoot and s.markersRoot.alive then
    s.markersRoot:remove()
  end
  s.markersRoot = nil
  s.mapList = nil
  s.previewClip = nil
  s.clientMapHeaderClip = nil
  s.clientMapTitleClip = nil
  s.moneyMenu = nil
  s.speedSlider = nil
  s.cratesCheck = nil
  s.defaultsBtn = nil

  local settings = s.settings
  local isHost = (s.viewMode == "_host")

  if s.activeTab == "map" then
    settings:gotoAndStop(14) -- `_MapTabSelected`
    bindLanSettingsTabs(settings)

    local mapsTab = settings:child("MapsTabSelected")
    if mapsTab then
      mapsTab:gotoAndStop(isHost and 10 or 21) -- `_host` (10) vs `_client` (21)
      if isHost then
        local assorted = mapsTab:child("MapsTab_Assorted")
        if assorted then
          local sortNameClip = assorted:child("MapName")
          if sortNameClip then
            widgets.button(sortNameClip, widgets.str("$Name", "Map Name"), function()
              if s.mapSortMode == "name" then
                s.mapSortDesc = not s.mapSortDesc
              else
                s.mapSortMode = "name"
                s.mapSortDesc = false
              end
              refreshLanMapTab()
            end)
          end
          local sortPlayersClip = assorted:child("Players")
          if sortPlayersClip then
            widgets.button(sortPlayersClip, widgets.str("$Players", "Players"), function()
              if s.mapSortMode == "players" then
                s.mapSortDesc = not s.mapSortDesc
              else
                s.mapSortMode = "players"
                s.mapSortDesc = false
              end
              refreshLanMapTab()
            end)
          end
          local mapListClip = findDescendant(assorted, "MapList", 3)
          if mapListClip then
            s.mapList = widgets.listbox(nil, {
              rect = gadgetRectIn(mapListClip, assorted, 342, 158),
              rowHeight = 22,
              fontSize = 13,
              columns = {
                { width = 266, left = 2 },
                { width = 52, left = 4 },
              },
              onSelect = function(_, row)
                if row and row.map and s.lanSetup and s.lanSetup.host and not s.lanSetup.starting then
                  reportLanResult(game.lan.setMap(row.map.file))
                  s.lanSetup = game.lan.setup() or s.lanSetup
                  refreshSetupView()
                end
              end,
            })
          end
        end
      else
        local clientInfo = childAtDepth(mapsTab, 7)
        if clientInfo then
          s.clientMapHeaderClip = childAtDepth(clientInfo, 2)
          s.clientMapTitleClip = childAtDepth(clientInfo, 3)
        end
      end

      local picker = childAtDepth(mapsTab, 1)
      if picker then
        local promptClip = childAtDepth(picker, 5)
        if promptClip then
          widgets.setText(promptClip, widgets.str("$SelectStartPoint", "Select Start Spot"))
        end
        s.previewClip = findDescendant(picker, "CurrentMap", 3)
      end
    end

    refreshLanMapTab()
  else
    settings:gotoAndStop(29) -- `_SettingsTabSelected`
    bindLanSettingsTabs(settings)

    local resetClip = settings:child("ResetBttn")
    if resetClip then
      s.defaultsBtn = widgets.button(resetClip, "$Defaults", function()
        if not (s.lanSetup and s.lanSetup.host and not s.lanSetup.starting) then
          return
        end
        local rules = (game.skirmishRules and game.skirmishRules()) or { money = { 10000 }, defaultMoney = 10000 }
        local defCash = rules.defaultMoney or (rules.money and rules.money[1]) or 10000
        reportLanResult(game.lan.setMoney(defCash))
        reportLanResult(game.lan.setRandomCrates(false))
        s.gameSpeed = DEFAULT_SPEED
        s.lanSetup = game.lan.setup() or s.lanSetup
        refreshSetupView()
      end, { enabled = isHost })
    end

    local rulesContainer = childAtDepth(settings, 60)
    if rulesContainer then
      for _, ch in ipairs(rulesContainer:children()) do
        if ch.name == "" then
          hideClip(ch)
        end
      end

      -- Row 0: Starting Cash
      local row0 = rulesContainer:child("0")
      if row0 then
        row0.visible = true
        hideClip(row0:child("RuleHorzSlider"))
        hideClip(row0:child("RuleCheckBox"))
        widgets.setText(row0:child("RuleText"), widgets.str("GUI:StartingCash", "Starting Cash"))
        local cbWrap = row0:child("RuleComboBox")
        local gadget = cbWrap and cbWrap:child("Gadget")
        if gadget then
          local rules = (game.skirmishRules and game.skirmishRules()) or { money = { 10000 }, defaultMoney = 10000 }
          s.moneyValues = rules.money or { 10000 }
          local items = {}
          for idx, val in ipairs(s.moneyValues) do
            items[idx] = { label = tostring(math.floor(val)), value = val }
          end
          s.moneyMenu = widgets.combobox(nil, items, 1, function(_, val)
            if s.lanSetup and s.lanSetup.host then
              reportLanResult(game.lan.setMoney(val))
              s.lanSetup = game.lan.setup() or s.lanSetup
              refreshSetupView()
            end
          end, { rect = gadgetRectIn(gadget, row0, 268, 26), enabled = isHost })
        end
      end

      -- Row 1: Game Speed
      local row1 = rulesContainer:child("1")
      if row1 then
        row1.visible = true
        hideClip(row1:child("RuleComboBox"))
        hideClip(row1:child("RuleCheckBox"))
        local rt = row1:child("RuleText")
        local baseSpeedLbl = widgets.str("GUI:GameSpeed", "Game Speed")
        widgets.setText(rt, string.format("%s (%d FPS)", baseSpeedLbl, s.gameSpeed or DEFAULT_SPEED))
        local slWrap = row1:child("RuleHorzSlider")
        local gadget = slWrap and slWrap:child("Gadget")
        if gadget then
          s.speedSlider = widgets.slider(nil, 15, 60, s.gameSpeed or DEFAULT_SPEED, function(val)
            s.gameSpeed = val
            widgets.setText(rt, string.format("%s (%d FPS)", baseSpeedLbl, val))
          end, {
            rect = gadgetRectIn(gadget, row1, 268, 24),
            step = 5,
            enabled = isHost,
            onDrag = function(val)
              widgets.setText(rt, string.format("%s (%d FPS)", baseSpeedLbl, val))
            end,
          })
        end
      end

      -- Row 2: Random Crates
      local row2 = rulesContainer:child("2")
      if row2 then
        row2.visible = true
        hideClip(row2:child("RuleHorzSlider"))
        hideClip(row2:child("RuleComboBox"))
        widgets.setText(row2:child("RuleText"), widgets.str("GUI:RandomCrates", "Random Crates"))
        local chkWrap = row2:child("RuleCheckBox")
        local gadget = chkWrap and chkWrap:child("Gadget")
        if gadget then
          s.cratesCheck = widgets.checkbox(nil, s.lanSetup and s.lanSetup.randomCrates, function(checked)
            if s.lanSetup and s.lanSetup.host then
              reportLanResult(game.lan.setRandomCrates(checked and true or false))
              s.lanSetup = game.lan.setup() or s.lanSetup
              refreshSetupView()
            end
          end, { rect = gadgetRectIn(gadget, row2, 26, 26), enabled = isHost })
        end
      end

      for idx = 3, 5 do
        hideClip(rulesContainer:child(tostring(idx)))
      end
    end

    refreshLanRulesTab()
  end
end

local function buildLanMatrix(matrix, isHost)
  if not matrix or not matrix.alive then
    return
  end
  local hdrFrame = childAtDepth(matrix, 1)
  if hdrFrame then
    local hdrMap = {
      Player        = { "$Player",        "Player" },
      Faction       = { "$HeaderFaction", "Faction" },
      AiPersonality = { "$AiPersonality", "AI Personality" },
      Team          = { "$GUI:Team",      "Team" },
      Colors        = { "$Color",         "Color" },
      Handicap      = { "$HdrHandicap",   "Handicap" },
    }
    for hName, spec in pairs(hdrMap) do
      local hc = findDescendant(hdrFrame, hName, 3)
      if hc then
        widgets.setText(hc, widgets.str(spec[1], spec[2]))
      end
    end
  end

  local readyCol = matrix:child("ReadyColumn")
  if readyCol then
    readyCol:gotoAndStop("_ready")
    local rTxt = readyCol:child("Ready")
    if rTxt then
      widgets.setText(rTxt, widgets.str("$HeaderReady", "Ready"))
    end
  end

  s.kickButtons = {}
  local kickCol = childAtDepth(matrix, 11) or childAtDepth(matrix, 10)
  if kickCol then
    if isHost then
      kickCol:gotoAndStop("_showKick")
      local kickGroup = childAtDepth(kickCol, 4) or childAtDepth(kickCol, 1)
      if kickGroup then
        for k = 1, 7 do
          local slotIdx = k + 1
          local kClip = kickGroup:child(tostring(k))
          if kClip then
            s.kickButtons[slotIdx] = widgets.button(kClip, "", function()
              reportLanResult(game.lan.setSlot(slotIdx, "open", ""))
              s.lanSetup = game.lan.setup() or s.lanSetup
              refreshSetupView()
            end, { isKick = true })
          end
        end
      end
    else
      kickCol:gotoAndStop("_show")
    end
  end

  local playerList = matrix:child("PlayerList") or childAtDepth(matrix, 16) or childAtDepth(matrix, 123)
  s.rows = {}
  if not playerList then
    return
  end

  for i = 1, SLOTS do
    local rowClip = playerList:child("~" .. tostring(i - 1))
    if rowClip then
      hideClip(rowClip:child("ConnectionIcon"))
      local row = { holder = rowClip, readyClickable = false }

      local pHolder = rowClip:child("Player")
      local fHolder = rowClip:child("PlayerTemplate")
      local aHolder = rowClip:child("AiPersonality")
      local tHolder = rowClip:child("Team")
      local cHolder = rowClip:child("Color")
      local hHolder = rowClip:child("Handicap")
      local readyClip = rowClip:child("Ready")

      if pHolder then
        row.status = widgets.combobox(nil, {}, 1, function(_, val)
          local st = s.lanSetup
          local sl = st and st.slots and st.slots[i]
          if st and st.host and sl and val ~= "player" and val ~= sl.state then
            local pers = isAIState(val) and (isAIState(sl.state) and sl.personality or "") or ""
            reportLanResult(game.lan.setSlot(i, val, pers))
            s.lanSetup = game.lan.setup() or s.lanSetup
            refreshSetupView()
          end
        end, { rect = gadgetRectIn(pHolder, rowClip, 233, 27), maxVisible = 6 })
      end

      local function changeOption(optKey, val)
        local st = s.lanSetup
        local sl = st and st.slots and st.slots[i]
        if not st or not sl then
          return
        end
        local isMine = sl["local"] or (st.localSlot == i)
        if optKey == "handicap" then
          reportLanResult(game.lan.setHandicap(i, val))
        else
          local opts = { [optKey] = val }
          if isMine then
            reportLanResult(game.lan.setMine(opts))
          elseif st.host then
            reportLanResult(game.lan.setSlotOptions(i, opts))
          end
        end
        s.lanSetup = game.lan.setup() or s.lanSetup
        refreshSetupView()
      end

      if fHolder then
        row.faction = widgets.combobox(nil, {}, 1, function(_, val)
          changeOption("faction", val)
        end, { rect = gadgetRectIn(fHolder, rowClip, 167, 27), popupWidth = 186, maxVisible = 11 })
      end

      if aHolder then
        row.personality = widgets.combobox(nil, {}, 1, function(_, val)
          local st = s.lanSetup
          local sl = st and st.slots and st.slots[i]
          if st and st.host and sl and isAIState(sl.state) then
            reportLanResult(game.lan.setSlot(i, sl.state, val or ""))
            s.lanSetup = game.lan.setup() or s.lanSetup
            refreshSetupView()
          end
        end, { rect = gadgetRectIn(aHolder, rowClip, 191, 27), maxVisible = 8 })
      end

      if tHolder then
        row.team = widgets.combobox(nil, {}, 1, function(_, val)
          changeOption("team", val)
        end, { rect = gadgetRectIn(tHolder, rowClip, 57, 27), maxVisible = 5 })
      end

      if cHolder then
        row.color = widgets.combobox(nil, {}, 1, function(_, val)
          changeOption("color", val)
        end, { rect = gadgetRectIn(cHolder, rowClip, 56, 27), colorOnly = true, maxVisible = 9 })
      end

      if hHolder then
        row.handicap = widgets.combobox(nil, {}, 1, function(_, val)
          changeOption("handicap", val)
        end, { rect = gadgetRectIn(hHolder, rowClip, 89, 27), maxVisible = 8 })
      end

      if readyClip then
        row.readyClip = readyClip
        readyClip:on("click", function()
          if row.readyClickable then
            widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
            reportLanResult(game.lan.accept())
            s.lanSetup = game.lan.setup() or s.lanSetup
            refreshSetupView()
          end
        end)
      end

      s.rows[i] = row
    end
  end
end

local function leaveLanSetup()
  if game.lan.setup and game.lan.setup() then
    reportLanResult(game.lan.leave())
  end
  if not (game.lan.setup and game.lan.setup()) then
    setViewMode("_lobby")
  end
end

-- --- Master 3-State View Switcher (`_lobby` / `_host` / `_join`) -----------------------------------

setViewMode = function(mode)
  if not s or not s.screen or not s.screen.alive then
    return
  end
  destroyInputs()
  widgets.resetScreenState("lanlobby")
  if s.markersRoot and s.markersRoot.alive then
    s.markersRoot:remove()
  end

  s.viewMode = mode
  s.markersRoot = nil
  s.playersList = nil
  s.gamesList = nil
  s.nameInput = nil
  s.joinBtn = nil
  s.hostBtn = nil
  s.refreshBtn = nil
  s.backBtn = nil
  s.optionsBtn = nil
  s.playBtn = nil
  s.chatList = nil
  s.chatInput = nil
  s.chatSendBtn = nil
  s.rows = nil
  s.settings = nil
  s.setupContainer = nil
  s.mapList = nil
  s.previewClip = nil
  s.positionButtons = {}
  s.lastLobbySig = nil

  local screen = s.screen
  local openPlay = s.lanOpenPlay
  local mainButtons = screen:child("MainButtons")

  if mode == "_lobby" then
    screen:gotoAndStop(13) -- `_lobby` stop frame
    shell.title(screen, "$Network")
    mainButtons = screen:child("MainButtons")
    if mainButtons then
      mainButtons.alpha = 1
      mainButtons:gotoAndStop(1) -- `_lobby`
      s.backBtn = widgets.button(mainButtons:child("MainMenu"), "$MainMenu", function()
        game.lan.close()
        shell.go("main")
      end)
      s.optionsBtn = widgets.button(mainButtons:child("Options"), "$Options", function()
        if shell.has("options") then
          shell.go("options")
        else
          refreshLobbyLists(true)
        end
      end)
    end

    if openPlay then
      openPlay:gotoAndStop(8) -- `_lobby` stop frame
      hideZombies(openPlay)
      hideClip(openPlay:child("DebugButtons"))
      local lobbyMain = openPlay:child("LobbyMain")
      if lobbyMain then
        lobbyMain.alpha = 1

        -- Top-right: Nickname input + Refresh + Join Game + Create Game
        local topRight = lobbyMain:child("TopRightFrame")
        if topRight then
          local nickHdr = findDescendant(topRight, "NickName", 3)
          if nickHdr then
            widgets.setText(nickHdr, widgets.str("$NickNameNoCaps", "Nickname"))
          end
          local nameHolder = topRight:child("LanLobby::NameEntry")
          if nameHolder then
            local initName = (game.lan.name and game.lan.name()) or "Commander"
            s.nameInput = trackInput(widgets.textinput(nil, initName, function(val)
              if s.nameDebounceTimer then
                ui.cancel(s.nameDebounceTimer)
                s.nameDebounceTimer = nil
              end
              local trimmed = val:gsub("^%s+", ""):gsub("%s+$", "")
              if trimmed ~= "" then
                s.nameDebounceTimer = ui.after(350, function()
                  if s then
                    s.nameDebounceTimer = nil
                  end
                  if game.lan.isOpen and game.lan.isOpen() and trimmed ~= game.lan.name() then
                    game.lan.setName(trimmed)
                  end
                end)
              end
            end, {
              rect = gadgetRectIn(nameHolder, topRight, 185, 25),
              maxLength = 20,
              onEnter = function(val)
                if s.nameDebounceTimer then
                  ui.cancel(s.nameDebounceTimer)
                  s.nameDebounceTimer = nil
                end
                local trimmed = val:gsub("^%s+", ""):gsub("%s+$", "")
                if trimmed ~= "" then
                  local ok, why = game.lan.setName(trimmed)
                  if ok then
                    refreshLobbyLists(true)
                  else
                    reportLanResult(ok, why)
                  end
                end
                if s.nameInput then
                  s.nameInput:focus(false)
                end
              end,
            }))
          end

          -- Compact Refresh button in the open 48px vertical gap between NameEntry and JoinGame
          local th = widgets.theme()
          local tx0, ty0 = widgets.toStage(topRight, 0, 0)
          local refRoot = widgets.container(topRight, "lan_refresh_btn", 789.2 - tx0, 231 - ty0, 90)
          if refRoot then
            local rw, rh = 168, 28
            local rBg = widgets.rect(refRoot, 0, 0, rw, rh, th.bgAlt, 0.94, 1)
            local rLbl = widgets.label(refRoot, widgets.str("GUI:Refresh", "Refresh List"), 0, 0, {
              size = 13,
              align = "center",
              width = rw,
              boxHeight = rh,
              color = th.textBright,
              depth = 2,
            })
            local rHit = widgets.rect(refRoot, 0, 0, rw, rh, 0x000000, 0.001, 4)
            local rOver = false
            local function drawRef()
              if not refRoot.alive then
                return
              end
              refRoot:clearLines()
              rBg.image = string.format("color:%06x", rOver and th.bgHover or th.bgAlt)
              rBg.imageFits = true
              widgets.drawBorder(refRoot, 0, 0, rw, rh, rOver and th.accentBright or th.border, 1.2)
              rLbl.setColor(rOver and th.gold or th.textBright)
            end
            if rHit then
              rHit:on("enter", function()
                rOver = true
                widgets.playSound("Gui_ShellButtonHover", "GuiShellButtonHover")
                drawRef()
              end)
              rHit:on("leave", function()
                rOver = false
                drawRef()
              end)
              rHit:on("click", function()
                widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
                refreshLobbyLists(true)
              end)
            end
            drawRef()
            s.refreshBtn = {
              clip = refRoot,
              click = function()
                refreshLobbyLists(true)
              end,
            }
          end

          s.joinBtn = widgets.button(topRight:child("JoinGame"), "$JoinGame", function()
            joinSelectedGame()
          end)
          s.hostBtn = widgets.button(topRight:child("CreateGame"), "$CreateGame", function()
            hostLanGame()
          end)
        end

        -- Top-left: Games list + 4 column sort headers
        local gamesWrap = childAtDepth(lobbyMain, 99)
        if gamesWrap then
          local sortDefs = {
            { name = "OnSortStatus",  mode = "status",  label = widgets.str("$Status", "Status") },
            { name = "OnSortName",    mode = "name",    label = widgets.str("$GameName", "Host") },
            { name = "OnSortMap",     mode = "map",     label = widgets.str("$Map", "Map") },
            { name = "OnSortPlayers", mode = "players", label = widgets.str("$Players", "Players") },
          }
          for _, sd in ipairs(sortDefs) do
            local sc = gamesWrap:child(sd.name)
            if sc then
              widgets.button(sc, sd.label, function()
                if s.gameSortMode == sd.mode then
                  s.gameSortDesc = not s.gameSortDesc
                else
                  s.gameSortMode = sd.mode
                  s.gameSortDesc = false
                end
                refreshLobbyLists(true)
              end)
            end
          end

          local gamesHolder = gamesWrap:child("AptLobby::GamesList")
          if gamesHolder then
            s.gamesList = widgets.listbox(nil, {
              rect = gadgetRectIn(gamesHolder, gamesWrap, 664, 216),
              rowHeight = 23,
              fontSize = 13,
              columns = {
                { width = 104, left = 2 },
                { width = 236, left = 2 },
                { width = 224, left = 2 },
                { width = 76, left = 2 },
              },
              onSelect = function()
                updateLobbyActionButtons()
              end,
              onDoubleClick = function(_, row)
                if row and row.game then
                  joinSelectedGame(row.game)
                end
              end,
            })
          end
        end

        -- Bottom-left: Lobby Players list
        local playersWrap = lobbyMain:child("PlayersList")
        if playersWrap then
          local pHdr = childAtDepth(playersWrap, 3)
          if pHdr then
            widgets.setText(pHdr, widgets.str("$HeaderPlayers", "Players"))
          end
          local pHolder = playersWrap:child("ChatPlayers")
          if pHolder then
            s.playersList = widgets.listbox(nil, {
              rect = gadgetRectIn(pHolder, playersWrap, 302, 226),
              rowHeight = 22,
              fontSize = 13,
            })
          end
        end

        -- Bottom-right: Wide Lobby Chat
        bindChatPanel(lobbyMain:child("Chat"), true)
      end
    end

    refreshLobbyLists(true)
  else
    local isHost = (mode == "_host")
    s.activeTab = "map"
    s.lanSetup = game.lan.setup() or s.lanSetup

    screen:gotoAndStop(isHost and 55 or 36)
    shell.title(screen, "$GameSetup")
    mainButtons = screen:child("MainButtons")
    if mainButtons then
      mainButtons.alpha = 1
      mainButtons:gotoAndStop(isHost and 21 or 11)
      if isHost then
        s.backBtn = widgets.button(mainButtons:child("CancelHost"), "$Cancel", function()
          leaveLanSetup()
        end)
        s.playBtn = widgets.button(mainButtons:child("PlayGame"), "$PlayGame", function()
          local ok, why = game.lan.start()
          if not ok then
            reportLanResult(ok, why)
            dialogs.notify(tostring(why or "Cannot start LAN game yet."))
          end
          refreshSetupView()
        end)
      else
        s.backBtn = widgets.button(mainButtons:child("CancelJoin"), "$Cancel", function()
          leaveLanSetup()
        end)
      end
    end

    if openPlay then
      openPlay:gotoAndStop(isHost and 33 or 21)
      hideZombies(openPlay)
      hideClip(openPlay:child("DebugButtons"))
      local container = openPlay:child(isHost and "HostMain" or "JoinMain")
      s.setupContainer = container
      if container then
        container.alpha = 1
        local matrix = childAtDepth(container, 1)
        if matrix and #matrix:children() == 0 then
          matrix:loadMovie("mpgamesetup")
        end
        local settings = findChild(container, "MpMapAndSettings", isHost and 316 or 330)
        if settings and #settings:children() == 0 then
          settings:loadMovie("mpgamesetup")
        end
        s.settings = settings

        buildLanMatrix(matrix, isHost)
        buildLanSettingsTab()
        bindChatPanel(container:child("Chat"), false)
      end
    end

    refreshSetupView()
  end
end

-- --- Real-time Event Polling & Lifecycle -----------------------------------------------------------

local function processLanEvents(dt)
  if not s then
    return
  end
  local th = widgets.theme()
  local events = (game.lan.events and game.lan.events()) or {}
  local lobbyDirty = false
  local setupDirty = false

  for _, e in ipairs(events) do
    if e.kind == "chat" then
      local line
      local col = th.text
      if e.chatType == "emote" then
        line = string.format("* %s %s", tostring(e.player or ""), tostring(e.text or ""))
        col = th.accentBright
      elseif e.chatType == "system" then
        line = tostring(e.text or "")
        col = th.gold
      else
        line = string.format("[%s] %s", tostring(e.player or ""), tostring(e.text or ""))
      end
      appendChat(line, col)
    elseif e.kind == "lobby" then
      lobbyDirty = true
    elseif e.kind == "created" then
      s.lanSetup = game.lan.setup()
      setViewMode("_host")
      return
    elseif e.kind == "joined" then
      s.lanSetup = game.lan.setup()
      setViewMode("_join")
      return
    elseif e.kind == "changed" then
      setupDirty = true
    elseif e.kind == "timer" then
      local tmpl = widgets.str("LAN:GameStartTimerPlural", "Game starts in %d seconds...")
      appendChat(tmpl:gsub("%%d", tostring(e.seconds or 0)), th.gold)
      setupDirty = true
    elseif e.kind == "left" or e.kind == "hostLeft" then
      if e.kind == "hostLeft" then
        local msg = widgets.str("LAN:HostLeft", "The host has left the game.")
        appendChat("[!] " .. msg, th.gold)
        dialogs.notify(msg)
      end
      setViewMode("_lobby")
      return
    elseif e.kind == "joinFailed" or e.kind == "error" then
      local prefix = (e.kind == "joinFailed")
        and widgets.str("LAN:JoinFailed", "Unable to join game")
        or widgets.str("LAN:Error", "Network notice")
      local msg = string.format("%s: %s", prefix, tostring(e.text or "unknown"))
      appendChat("[!] " .. msg, th.gold)
      dialogs.notify(msg)
      lobbyDirty = true
    end
  end

  if s.viewMode == "_host" or s.viewMode == "_join" then
    local liveSetup = game.lan.setup and game.lan.setup() or nil
    if not liveSetup then
      if not (game.lan.isOpen and game.lan.isOpen()) then
        shell.go("main")
      else
        setViewMode("_lobby")
      end
      return
    end
    if setupDirty then
      refreshSetupView()
    end
  else
    s.syncAccum = (s.syncAccum or 0) + (dt or 16)
    if lobbyDirty or s.syncAccum >= LIST_SYNC_MS then
      s.syncAccum = 0
      refreshLobbyLists(lobbyDirty)
    end
  end
end

function lanlobby.onShow(screen)
  s = {
    screen = screen,
    maps = (game.maps and game.maps()) or {},
    factions = (game.factions and game.factions()) or {},
    colors = (game.colors and game.colors()) or {},
    personalities = (game.personalities and game.personalities()) or {},
    chatHistory = {},
    textInputs = {},
    displayedGames = {},
    displayedMaps = {},
    positionButtons = {},
    viewMode = "_lobby",
    activeTab = "map",
    gameSortMode = "status",
    gameSortDesc = false,
    mapSortMode = "players",
    mapSortDesc = false,
    gameSpeed = DEFAULT_SPEED,
    syncAccum = 0,
  }

  hideZombies(screen)
  hideClip(screen:child("Difficulty"))
  hideClip(screen:child("LanStrategic"))
  hideClip(childAtDepth(screen, 829)) -- Online-only MessengerButton

  local ok, why = game.lan.open()
  if not ok then
    reportLanResult(ok, why)
  end

  local openPlay = screen:child("LanOpenPlay")
  if openPlay then
    if #openPlay:children() == 0 then
      openPlay:loadMovie("lanopenplay")
    end
    s.lanOpenPlay = openPlay
  end

  local curSetup = game.lan.setup and game.lan.setup() or nil
  if curSetup then
    s.lanSetup = curSetup
    setViewMode(curSetup.host and "_host" or "_join")
  else
    setViewMode("_lobby")
  end
end

function lanlobby.onUpdate(_, dt)
  processLanEvents(dt)
end

function lanlobby.onHide()
  destroyInputs()
  widgets.resetScreenState("lanlobby")
  s = nil
end

function lanlobby.onKey(screen, key, down, repeated, shift, caps)
  if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
    return true
  end
  if not down then
    return false
  end
  if key == "ESC" or key == "ESCAPE" then
    if s and (s.viewMode == "_host" or s.viewMode == "_join") then
      leaveLanSetup()
    else
      game.lan.close()
      shell.go("main")
    end
    return true
  end
  return false
end

-- --- Test & external helpers -----------------------------------------------------------------------

function lanlobby.selectTab(tab)
  if not s or (s.viewMode ~= "_host" and s.viewMode ~= "_join") then
    return false
  end
  local t = string.lower(tostring(tab or ""))
  local target
  if t == "2" or t == "settings" or t == "_settings" or t == "rules" or t == "_rules" or t == "_settingstabselected" then
    target = "rules"
  elseif t == "1" or t == "players" or t == "_players" or t == "map" or t == "_map" or t == "_maptabselected" then
    target = "map"
  else
    return false
  end
  if s.activeTab ~= target then
    s.activeTab = target
    buildLanSettingsTab()
  end
  refreshSetupView()
  return true
end

function lanlobby.setMapIndex(index)
  if not s or s.viewMode ~= "_host" then
    return false
  end
  local list = s.displayedMaps or s.maps
  local m = list and list[index]
  if not m then
    return false
  end
  local ok = reportLanResult(game.lan.setMap(m.file))
  s.lanSetup = game.lan.setup() or s.lanSetup
  refreshSetupView()
  return ok
end

function lanlobby.choose(index)
  if not s or s.viewMode ~= "_lobby" or not s.gamesList or not s.displayedGames[index] then
    return false
  end
  s.gamesList:select(index)
  updateLobbyActionButtons()
  return true
end

function lanlobby.games()
  return (s and s.displayedGames) or (game.lan.games and game.lan.games()) or {}
end

function lanlobby.setup()
  return (s and s.lanSetup) or (game.lan.setup and game.lan.setup()) or nil
end

function lanlobby.ui()
  if not s then
    return nil
  end
  return {
    mode = s.viewMode,
    activeTab = s.activeTab,
    nameInput = s.nameInput,
    players = s.playersList,
    games = s.gamesList,
    chatList = s.chatList,
    chatInput = s.chatInput,
    chatSend = s.chatSendBtn,
    join = s.joinBtn,
    create = s.hostBtn,
    refresh = s.refreshBtn,
    back = s.backBtn,
    options = s.optionsBtn,
    play = s.playBtn,
    mapList = s.mapList,
    preview = s.previewClip,
    slots = s.rows,
    positions = s.positionButtons,
    money = s.moneyMenu,
    speed = s.speedSlider,
    crates = s.cratesCheck,
    defaults = s.defaultsBtn,
  }
end

return lanlobby
