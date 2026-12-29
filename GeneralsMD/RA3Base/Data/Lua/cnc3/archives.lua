-- cnc3/archives.lua -- Unified C&C3: Tiberium Wars ("cc3") & Kane's Wrath ("kw") Archives controller.
--
-- Dispatches cleanly by screen name:
--   1. "inteldatabase"   : Intelligence Database (game.intelCatalog() categories + entries, fresh-profile browseable,
--                          header/title/footer, scrollable word-wrapped body, and ActiveIntelDBImage texture viewer)
--   2. "transmissionlog" : Transmission Log / Video Archive (combines game.movieArchive() + campaign movies extracted
--                          from game.campaigns(), deduplicated & grouped by faction/act, description panel, and VP6 playback)

local ui = require("ui")
local widgets = require("cnc3.widgets")
local dialogs = require("cnc3.dialogs")

local archives = {}

local s = nil

local DEBUG_STRINGS = {
  ["AptZombieClass"] = true,
  ["IntelDbList"] = true,
}

local SUBTITLE_Y = 696
local SUBTITLE_FONT = 16
local STAGE_CENTER_X = 512

local function hideDebugClips(clip, depth)
  if not clip or not clip.alive or (depth or 0) > 5 then
    return
  end
  if clip.kind == "text" then
    local t = tostring(clip.text or ""):gsub("[\r\n]+$", "")
    if DEBUG_STRINGS[t] then
      clip.visible = false
    end
    return
  end
  if clip.kind == "movieclip" then
    for _, c in ipairs(clip:children()) do
      local tf = (c.kind == "text" and c) or (c.kind == "movieclip" and #c:children() == 1 and c:children()[1])
      if tf and tf.kind == "text" then
        local t = tostring(tf.text or ""):gsub("[\r\n]+$", "")
        if DEBUG_STRINGS[t] then
          c.visible = false
        end
      end
      hideDebugClips(c, (depth or 0) + 1)
    end
  end
end

local function findDescendant(clip, wantName, maxDepth)
  if not clip or not clip.alive or clip.kind ~= "movieclip" then
    return nil
  end
  local direct = clip:child(wantName)
  if direct then
    return direct
  end
  local limit = maxDepth or 5
  if limit <= 1 then
    return nil
  end
  local wantLower = string.lower(wantName)
  for _, c in ipairs(clip:children()) do
    if string.lower(c.name or "") == wantLower then
      return c
    end
    if c.kind == "movieclip" then
      local found = findDescendant(c, wantName, limit - 1)
      if found then
        return found
      end
    end
  end
  return nil
end

-- UTF-8 safe word & CJK line wrapper so multi-paragraph lore never splits multi-byte codepoints
local function utf8Tokens(line)
  local tokens = {}
  local i, n = 1, #line
  local asciiBuf = {}

  local function flushAscii()
    if #asciiBuf > 0 then
      tokens[#tokens + 1] = { text = table.concat(asciiBuf), cols = #asciiBuf, cjk = false }
      asciiBuf = {}
    end
  end

  while i <= n do
    local b = line:byte(i)
    if b == 32 or b == 9 then
      flushAscii()
      tokens[#tokens + 1] = { text = " ", cols = 1, space = true }
      i = i + 1
    elseif b < 0x80 then
      asciiBuf[#asciiBuf + 1] = line:sub(i, i)
      i = i + 1
    else
      flushAscii()
      local step = (b >= 0xF0 and 4) or (b >= 0xE0 and 3) or (b >= 0xC0 and 2) or 1
      local ch = line:sub(i, math.min(n, i + step - 1))
      tokens[#tokens + 1] = { text = ch, cols = (step >= 3 and 1.85 or 1.1), cjk = (step >= 3) }
      i = i + step
    end
  end
  flushAscii()
  return tokens
end

local function wrapTextLines(rawText, maxCols)
  local out = {}
  local sText = tostring(rawText or ""):gsub("\r\n", "\n"):gsub("\r", "\n")
  if sText == "" then
    return out
  end
  local limit = math.max(16, maxCols or 58)
  for para in (sText .. "\n"):gmatch("(.-)\n") do
    local trimmed = para:gsub("%s+$", "")
    if trimmed == "" then
      if #out > 0 and out[#out] ~= "" then
        out[#out + 1] = ""
      end
    else
      local tokens = utf8Tokens(trimmed)
      local cur, curCols = "", 0
      for _, tk in ipairs(tokens) do
        if tk.space then
          if cur ~= "" and curCols + 1 <= limit then
            cur = cur .. " "
            curCols = curCols + 1
          end
        elseif curCols + tk.cols <= limit then
          cur = cur .. tk.text
          curCols = curCols + tk.cols
        else
          if cur ~= "" then
            out[#out + 1] = (cur:gsub("%s+$", ""))
          end
          if tk.cols > limit and not tk.cjk then
            local rem = tk.text
            while #rem > limit do
              out[#out + 1] = rem:sub(1, limit)
              rem = rem:sub(limit + 1)
            end
            cur = rem
            curCols = #rem
          else
            cur = tk.text
            curCols = tk.cols
          end
        end
      end
      if cur ~= "" then
        out[#out + 1] = (cur:gsub("%s+$", ""))
      end
    end
  end
  return out
end

local function inferCategoryFaction(catId)
  local low = string.lower(tostring(catId or ""))
  if low:find("gdi", 1, true) then
    return "GDI"
  elseif low:find("alien", 1, true) or low:find("scrin", 1, true) then
    return "Alien"
  elseif low:find("nod", 1, true) then
    return "NOD"
  end
  return widgets.isKW() and "NOD" or "GDI"
end

-- ===================================================================================================
-- 1. INTEL DATABASE ("inteldatabase")
-- ===================================================================================================

local function selectIntelEntry(entry)
  if not s or not entry then
    return
  end
  s.selectedIntel = entry
  local th = widgets.theme()
  local facInfo = widgets.factionInfo(entry.faction)

  if s.intelTitleLbl then
    s.intelTitleLbl.setColor(th.gold)
    s.intelTitleLbl.setText(entry.title or entry.entryId or "")
  end
  if s.intelHeaderLbl then
    local statusBadge = entry.unlocked and "[UNLOCKED]" or "[ARCHIVE PREVIEW]"
    local hdr = (entry.header and entry.header ~= "") and entry.header or entry.categoryTitle or ""
    s.intelHeaderLbl.setColor(facInfo.color or th.accentBright)
    s.intelHeaderLbl.setText(string.format("[%s] %s  %s", entry.faction or "INTEL", hdr, statusBadge))
  end
  if s.intelFooterLbl then
    local ftr = (entry.footer and entry.footer ~= "") and entry.footer
      or (entry.textureId ~= "" and ("Ref: " .. entry.entryId .. "  |  Asset: " .. entry.textureId) or ("Ref: " .. entry.entryId))
    s.intelFooterLbl.setColor(th.textDim)
    s.intelFooterLbl.setText(ftr)
  end

  if s.intelBodyList then
    local bodyRows = {}
    if entry.header and entry.header ~= "" and entry.header ~= entry.title then
      for _, ln in ipairs(wrapTextLines(entry.header, 58)) do
        bodyRows[#bodyRows + 1] = { label = ln, color = th.gold, isHeader = true }
      end
      bodyRows[#bodyRows + 1] = { label = "", isHeader = true }
    end
    local bodySrc = (entry.body and entry.body ~= "") and entry.body
      or widgets.str("IDB:" .. tostring(entry.entryId) .. "_Body", "No additional intelligence transcript recorded.")
    for _, ln in ipairs(wrapTextLines(bodySrc, 60)) do
      bodyRows[#bodyRows + 1] = { label = ln, color = th.text, disabled = true }
    end
    if entry.footer and entry.footer ~= "" then
      bodyRows[#bodyRows + 1] = { label = "", isHeader = true }
      for _, ln in ipairs(wrapTextLines("-- " .. entry.footer, 58)) do
        bodyRows[#bodyRows + 1] = { label = ln, color = th.accentBright, isHeader = true }
      end
    end
    s.intelBodyList.scrollOffset = 0
    s.intelBodyList:setItems(bodyRows, nil)
  end

  if s.intelImageClip and s.intelImageClip.alive then
    local tex = tostring(entry.textureId or ""):gsub("^%s+", ""):gsub("%s+$", "")
    if tex ~= "" then
      s.intelImageClip.visible = true
      s.intelImageClip.imageFits = true
      s.intelImageClip.image = tex
      if s.intelNoImgLbl then
        s.intelNoImgLbl.setVisible(false)
      end
    else
      s.intelImageClip.visible = false
      if s.intelNoImgLbl then
        s.intelNoImgLbl.setText(widgets.str("$NoImageAvailable", "NO VISUAL ATTACHMENT"))
        s.intelNoImgLbl.setVisible(true)
      end
    end
  end
end

local function rebuildIntelEntryList(catFilterId, factionFilter)
  if not s or not s.intelEntryList then
    return
  end
  local th = widgets.theme()
  local rows = {}
  local firstSelectableIdx = nil
  local keepSelectIdx = nil

  for _, cat in ipairs(s.intelCategories or {}) do
    local facMatch = (not factionFilter or factionFilter == "ALL" or string.lower(cat.faction) == string.lower(factionFilter))
    local catMatch = (not catFilterId or catFilterId == "ALL" or cat.id == catFilterId)
    if facMatch and catMatch and #cat.entries > 0 then
      local finfo = widgets.factionInfo(cat.faction)
      rows[#rows + 1] = {
        isHeader = true,
        label = string.format("[%s] %s  (%d/%d)", finfo.tag or cat.faction, cat.title, cat.unlockedCount, #cat.entries),
        color = th.gold,
      }
      for _, e in ipairs(cat.entries) do
        local prefix = e.unlocked and "[UNLOCKED] " or (s.anyIntelUnlocked and "[ARCHIVE] " or "[NEW] ")
        rows[#rows + 1] = {
          label = prefix .. tostring(e.title or e.entryId),
          swatch = finfo.color,
          color = e.unlocked and th.textBright or th.text,
          entry = e,
        }
        if not firstSelectableIdx then
          firstSelectableIdx = #rows
        end
        if s.selectedIntel and s.selectedIntel.entryId == e.entryId and s.selectedIntel.categoryId == e.categoryId then
          keepSelectIdx = #rows
        end
      end
    end
  end

  local sel = keepSelectIdx or firstSelectableIdx
  s.intelEntryList.scrollOffset = 0
  s.intelEntryList:setItems(rows, sel)
  if sel and rows[sel] and rows[sel].entry then
    selectIntelEntry(rows[sel].entry)
  end
end

local function setupIntelDatabase(screen)
  if (screen.frames or 1) >= 9 then
    screen:gotoAndStop(9)
  end
  hideDebugClips(screen, 0)

  local shell = require("cnc3.shell")
  shell.title(screen, "$IntelDatabase")

  local idb = screen:child("IntelDatabase") or screen
  idb.alpha = 1
  local th = widgets.theme()

  -- Native header title clip inside IntelDatabase (depth 92)
  for _, c in ipairs(idb:children()) do
    if c.name == "" and c.kind == "movieclip" then
      local tf = widgets.findText(c, 3)
      if tf and tostring(tf.text or ""):find("Intelligence") then
        tf.text = widgets.str("$IDB:IntelligenceDatabse",
          widgets.str("$APT:IntelligenceDatabase", "INTELLIGENCE DATABASE")) .. "&DropShadow"
      end
    end
  end

  -- Back button
  local backClip = findDescendant(idb, "Back", 3)
  if backClip then
    s.btnBack = widgets.button(backClip, "$Back", function()
      shell.go("main")
    end)
  end

  -- Load & organize game.intelCatalog()
  local raw = (game.intelCatalog and game.intelCatalog()) or { categories = {}, entries = {} }
  local catMap = {}
  local categories = {}
  for _, c in ipairs(raw.categories or {}) do
    local cid = tostring(c.id or "")
    if cid ~= "" and not catMap[cid] then
      local obj = {
        id = cid,
        title = (c.title and c.title ~= "" and c.title) or widgets.str("IDB:" .. cid, cid),
        faction = inferCategoryFaction(cid),
        entries = {},
        unlockedCount = 0,
      }
      catMap[cid] = obj
      categories[#categories + 1] = obj
    end
  end

  local anyUnlocked = false
  local factionsSeen = {}
  for _, e in ipairs(raw.entries or {}) do
    local cid = tostring(e.categoryId or "General")
    local cat = catMap[cid]
    if not cat then
      cat = {
        id = cid,
        title = widgets.str("IDB:" .. cid, cid),
        faction = inferCategoryFaction(cid),
        entries = {},
        unlockedCount = 0,
      }
      catMap[cid] = cat
      categories[#categories + 1] = cat
    end
    local item = {
      categoryId = cid,
      categoryTitle = cat.title,
      faction = cat.faction,
      entryId = tostring(e.entryId or ""),
      textureId = tostring(e.textureId or ""),
      title = (e.title and e.title ~= "" and e.title) or tostring(e.entryId or ""),
      header = tostring(e.header or ""),
      body = tostring(e.body or ""),
      footer = tostring(e.footer or ""),
      unlocked = e.unlocked and true or false,
    }
    if item.unlocked then
      cat.unlockedCount = cat.unlockedCount + 1
      anyUnlocked = true
    end
    factionsSeen[cat.faction] = true
    cat.entries[#cat.entries + 1] = item
  end

  -- Filter out empty categories
  local nonEmptyCats = {}
  for _, c in ipairs(categories) do
    if #c.entries > 0 then
      nonEmptyCats[#nonEmptyCats + 1] = c
    end
  end
  s.intelCategories = nonEmptyCats
  s.anyIntelUnlocked = anyUnlocked
  s.intelFactionFilter = "ALL"
  s.intelCatFilter = "ALL"

  -- Hide native accordion placeholder & unused scrollbar inside IntelDbInterface
  local leftPane = idb:child("IntelDbInterface")
  if leftPane then
    for _, cname in ipairs({ "Mask", "IntelList", "ScrollBar" }) do
      local sub = leftPane:child(cname)
      if sub then
        sub.visible = false
        sub.enabled = false
      end
    end
  end

  -- Build left-pane controls inside IntelDbInterface's exact stage frame (34..498, 75..671)
  local leftHost = leftPane or idb
  local ox = leftPane and 0 or 33.5
  local oy = leftPane and 0 or 75

  -- Optional Faction filter pills when catalog spans multiple factions (CC3 has GDI + NOD + Alien = 109 entries)
  local multiFaction = (factionsSeen.GDI and 1 or 0) + (factionsSeen.NOD and 1 or 0) + (factionsSeen.Alien and 1 or 0) > 1
  local topOffset = 4
  if multiFaction then
    local pillDefs = {
      { id = "ALL",   label = "ALL" },
      { id = "GDI",   label = "GDI" },
      { id = "NOD",   label = "NOD" },
      { id = "Alien", label = "SCRIN" },
    }
    s.factionPills = {}
    local pw = 110
    for idx, pd in ipairs(pillDefs) do
      local px = ox + 4 + (idx - 1) * (pw + 5)
      local pill = widgets.container(leftHost, "facPill_" .. pd.id, px, oy + 4, 19200 + idx)
      local pBg = widgets.rect(pill, 0, 0, pw, 22, th.bgAlt, 0.95, 1)
      local pLbl = widgets.label(pill, pd.label, 12, 3, { size = 12, color = th.textBright, depth = 2 })
      local pHit = widgets.rect(pill, 0, 0, pw, 22, 0x000000, 0.001, 5)
      local pEntry = { id = pd.id, clip = pill, bg = pBg, lbl = pLbl }
      s.factionPills[#s.factionPills + 1] = pEntry
      pHit:on("click", function()
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        s.intelFactionFilter = pd.id
        s.intelCatFilter = "ALL"
        -- Rebuild category combobox for selected faction
        local cItems = { { label = string.format("All %s Categories", pd.id == "ALL" and "" or (pd.label .. " ")), value = "ALL" } }
        for _, cat in ipairs(s.intelCategories) do
          if pd.id == "ALL" or cat.faction == pd.id then
            cItems[#cItems + 1] = {
              label = string.format("%s (%d)", cat.title, #cat.entries),
              value = cat.id,
              side = cat.faction,
            }
          end
        end
        if s.intelCatCombo then
          s.intelCatCombo:setItems(cItems, 1)
        end
        for _, pe in ipairs(s.factionPills) do
          local active = (pe.id == pd.id)
          pe.clip:clearLines()
          pe.bg.image = string.format("color:%06x", active and th.bgSelected or th.bgAlt)
          pe.bg.imageFits = true
          pe.lbl.setColor(active and th.gold or th.text)
          widgets.drawBorder(pe.clip, 0, 0, pw, 22, active and th.accentBright or th.borderDim, 1)
        end
        rebuildIntelEntryList("ALL", pd.id)
      end)
    end
    for _, pe in ipairs(s.factionPills) do
      local active = (pe.id == "ALL")
      pe.bg.image = string.format("color:%06x", active and th.bgSelected or th.bgAlt)
      pe.bg.imageFits = true
      pe.lbl.setColor(active and th.gold or th.text)
      widgets.drawBorder(pe.clip, 0, 0, pw, 22, active and th.accentBright or th.borderDim, 1)
    end
    topOffset = 30
  end

  -- Category ComboBox
  local comboItems = { { label = string.format("All Categories (%d entries)", #(raw.entries or {})), value = "ALL" } }
  for _, cat in ipairs(nonEmptyCats) do
    comboItems[#comboItems + 1] = {
      label = string.format("%s (%d)", cat.title, #cat.entries),
      value = cat.id,
      side = cat.faction,
    }
  end
  s.intelCatCombo = widgets.combobox(nil, comboItems, 1, function(_, val)
    s.intelCatFilter = val or "ALL"
    rebuildIntelEntryList(s.intelCatFilter, s.intelFactionFilter)
  end, {
    rect = {
      parent = leftHost,
      x = ox + 4,
      y = oy + topOffset,
      w = 456,
      h = 26,
      screenName = screen.screen,
    },
    name = "intelCatCombo",
    maxVisible = 10,
  })

  -- Entries ListBox
  local listY = topOffset + 30
  s.intelEntryList = widgets.listbox(nil, {
    rect = {
      parent = leftHost,
      x = ox + 4,
      y = oy + listY,
      w = 456,
      h = 592 - listY,
      screenName = screen.screen,
    },
    name = "intelEntryList",
    rowHeight = 23,
    fontSize = 13,
    onSelect = function(_, row)
      if row and row.entry then
        selectIntelEntry(row.entry)
      end
    end,
  })

  -- Right-side ActiveIntelWindow (_show settles at frame 9)
  local activeWin = idb:child("ActiveIntelWindow")
  if activeWin then
    if not activeWin:gotoAndStop(9) then
      activeWin:gotoAndStop("_show")
    end
    local entryHolder = activeWin:child("ActiveIntelEntry")
    if entryHolder then
      entryHolder.visible = false
      entryHolder.enabled = false
    end

    -- Find ActiveIntelDBImage RenderImage clip inside ActiveIntelWindow (depth 2, _imageMap="ActiveIntelDBImage")
    local imgClip = nil
    for _, c in ipairs(activeWin:children()) do
      local p = c.kind == "movieclip" and c:params() or nil
      if (p and p._imageMap == "ActiveIntelDBImage") or (p and p._type == "RenderImage") then
        imgClip = c
        break
      end
    end
    if not imgClip then
      for _, c in ipairs(activeWin:children()) do
        if c.depth == 2 and c.kind == "movieclip" then
          imgClip = c
          break
        end
      end
    end
    s.intelImageClip = imgClip

    -- Upper reading frame inside ActiveIntelWindow is (177..619, 19..315) -> 442 x 296
    local reader = widgets.container(activeWin, "intelReader", 178, 20, 19500)
    if reader then
      widgets.rect(reader, 0, 0, 440, 50, th.bgAlt, 0.92, 1)
      s.intelTitleLbl = widgets.label(reader, "", 8, 4, {
        size = 16,
        color = th.gold,
        shadow = true,
        maxChars = 50,
        depth = 2,
      })
      s.intelHeaderLbl = widgets.label(reader, "", 8, 27, {
        size = 12,
        color = th.accentBright,
        shadow = true,
        maxChars = 64,
        depth = 3,
      })
      s.intelBodyList = widgets.listbox(nil, {
        rect = {
          parent = reader,
          x = 0,
          y = 52,
          w = 440,
          h = 220,
          screenName = screen.screen,
        },
        name = "intelBodyList",
        rowHeight = 20,
        fontSize = 13,
        maxChars = 72,
      })
      widgets.rect(reader, 0, 273, 440, 21, th.bgAlt, 0.92, 4)
      s.intelFooterLbl = widgets.label(reader, "", 8, 276, {
        size = 11,
        color = th.textDim,
        maxChars = 68,
        depth = 5,
      })
    end

    s.intelNoImgLbl = widgets.label(activeWin, "", 310, 448, {
      size = 14,
      color = th.textDim,
      shadow = true,
      depth = 19550,
    })
    if s.intelNoImgLbl then
      s.intelNoImgLbl.setVisible(false)
    end
  end

  rebuildIntelEntryList("ALL", "ALL")
end

-- ===================================================================================================
-- 2. TRANSMISSION LOG ("transmissionlog")
-- ===================================================================================================

local function estimateSubtitleWidth(str, fontSize)
  local w = 0
  local i, len = 1, #(str or "")
  while i <= len do
    local b = str:byte(i)
    local step = (b >= 0xF0 and 4) or (b >= 0xE0 and 3) or (b >= 0xC0 and 2) or 1
    w = w + ((step >= 3) and (fontSize * 1.02) or (fontSize * 0.58))
    i = i + step
  end
  return math.max(24, w)
end

local function hideSubtitle()
  if not s then
    return
  end
  s.curSubtitle = nil
  if s.subBg and s.subBg.alive then s.subBg.visible = false end
  if s.subLbl then s.subLbl.setVisible(false) end
end

local function updateMovieSubtitle(mv)
  if not s or not s.subLbl then
    return
  end
  if not (mv and mv.playing) or mv.showSubtitles == false or not s.movieSubtitles or #s.movieSubtitles == 0 then
    hideSubtitle()
    return
  end
  local sec = tonumber(mv.seconds) or 0
  local active = nil
  for _, sub in ipairs(s.movieSubtitles) do
    if sec >= sub.startTime and sec < sub.endTime then
      active = sub.text
    end
  end
  if not active or active == "" then
    hideSubtitle()
    return
  end
  if s.curSubtitle ~= active then
    s.curSubtitle = active
    s.subLbl.setText(active)
  end
  local tw = estimateSubtitleWidth(active, SUBTITLE_FONT)
  local boxW = math.min(980, tw + 20)
  if s.subBg and s.subBg.alive then
    s.subBg.x = STAGE_CENTER_X - boxW * 0.5
    s.subBg.y = SUBTITLE_Y
    s.subBg.scaleX = boxW / 100.0
    s.subBg.scaleY = 26 / 100.0
    s.subBg.visible = true
  end
  if s.subLbl.clip and s.subLbl.clip.alive then
    s.subLbl.clip.x = math.max(24, STAGE_CENTER_X - tw * 0.5)
    s.subLbl.clip.y = SUBTITLE_Y + 3
  end
  s.subLbl.setVisible(true)
end

local function stopMoviePlayback()
  if not s or not s.playingMovie then
    return false
  end
  s.playingMovie = false
  s.movieQueue = {}
  s.movieQueuePos = 0
  if game.stopMovie then
    game.stopMovie()
  end
  if s.movieSurface and s.movieSurface.alive then
    s.movieSurface.surface = nil
    s.movieSurface.visible = false
  end
  if s.movieSkipHit and s.movieSkipHit.alive then
    s.movieSkipHit.visible = false
    s.movieSkipHit.enabled = false
  end
  hideSubtitle()
  local shell = require("cnc3.shell")
  shell.ensureMusic()
  return true
end

local function advanceMovieQueue()
  if not s or not s.playingMovie then
    return false
  end
  while s.movieQueuePos < #s.movieQueue do
    s.movieQueuePos = s.movieQueuePos + 1
    local f = s.movieQueue[s.movieQueuePos]
    if f and f ~= "" and game.playMovie and game.playMovie(f) then
      s.playingFile = f
      hideSubtitle()
      s.movieSubtitles = (game.movieSubtitles and game.movieSubtitles(f)) or {}
      return true
    end
  end
  local attempted = s.movieQueue[1]
  stopMoviePlayback()
  if not s.playedAnyInBatch then
    dialogs.notify("Movie file not available in current archive: " .. tostring(attempted or ""))
  end
  return false
end

local function playMovieItems(items)
  if not s or not items or #items == 0 then
    return false
  end
  if #items == 1 then
    local item = items[1]
    local files = (item.files and #item.files > 0) and item.files or { item.file }
    local firstFile = files[1] or item.file or ""
    local ok = game.playMovie and game.playMovie(firstFile)
    if not ok then
      dialogs.notify("Movie file not available in current archive: " .. tostring(firstFile))
      return false
    end
    if game.music then
      game.music("")
    end
    if s.movieSurface and s.movieSurface.alive then
      s.movieSurface.image = nil
      s.movieSurface.imageFits = false
      s.movieSurface.color = 0xFFFFFF
      s.movieSurface.alpha = 1
      s.movieSurface.surface = "movie"
      s.movieSurface.visible = true
    end
    if s.movieSkipHit and s.movieSkipHit.alive then
      s.movieSkipHit.visible = true
      s.movieSkipHit.enabled = true
    end
    s.playingMovie = true
    s.playedAnyInBatch = true
    s.playingFile = firstFile
    s.movieQueue = files
    s.movieQueuePos = 1
    hideSubtitle()
    s.movieSubtitles = (game.movieSubtitles and game.movieSubtitles(firstFile)) or {}
    return true
  end

  local queue = {}
  for _, it in ipairs(items) do
    local files = (it.files and #it.files > 0) and it.files or { it.file }
    for _, f in ipairs(files) do
      if f and f ~= "" then
        queue[#queue + 1] = f
      end
    end
  end
  if #queue == 0 then
    return false
  end

  -- Test until we find the first playable file before blanking UI
  local startIdx = nil
  for idx, f in ipairs(queue) do
    if game.playMovie and game.playMovie(f) then
      startIdx = idx
      break
    end
  end
  if not startIdx then
    dialogs.notify("Movie file not available in current archive: " .. tostring(queue[1]))
    return false
  end

  if game.music then
    game.music("")
  end
  if s.movieSurface and s.movieSurface.alive then
    s.movieSurface.image = nil
    s.movieSurface.imageFits = false
    s.movieSurface.color = 0xFFFFFF
    s.movieSurface.alpha = 1
    s.movieSurface.surface = "movie"
    s.movieSurface.visible = true
  end
  if s.movieSkipHit and s.movieSkipHit.alive then
    s.movieSkipHit.visible = true
    s.movieSkipHit.enabled = true
  end
  s.playingMovie = true
  s.playedAnyInBatch = true
  s.playingFile = queue[startIdx]
  s.movieQueue = queue
  s.movieQueuePos = startIdx
  hideSubtitle()
  s.movieSubtitles = (game.movieSubtitles and game.movieSubtitles(queue[startIdx])) or {}
  return true
end

local function buildMovieCatalog()
  local groups = {}
  local groupOrder = {}
  local seenKey = {}
  local allMovies = {}

  local function ensureGroup(gkey, glabel, faction)
    if not groups[gkey] then
      groups[gkey] = { key = gkey, label = glabel, faction = faction, items = {} }
      groupOrder[#groupOrder + 1] = groups[gkey]
    end
    return groups[gkey]
  end

  local function addMovie(gkey, glabel, faction, spec)
    local primary = tostring(spec.file or (spec.files and spec.files[1]) or spec.eventName or ""):gsub("^%s+", ""):gsub("%s+$", "")
    if primary == "" then
      return
    end
    local dedup = string.lower(primary)
    if seenKey[dedup] then
      return
    end
    seenKey[dedup] = true

    local files = {}
    if type(spec.files) == "table" and #spec.files > 0 then
      for _, f in ipairs(spec.files) do
        if f and f ~= "" then
          files[#files + 1] = tostring(f)
        end
      end
    end
    if #files == 0 then
      files[1] = primary
    end

    local grp = ensureGroup(gkey, glabel, faction)
    local entry = {
      faction = faction,
      groupLabel = glabel,
      title = spec.title or primary,
      description = spec.description or "",
      file = files[1],
      files = files,
      eventName = spec.eventName or primary,
      unlocked = spec.unlocked ~= false,
    }
    grp.items[#grp.items + 1] = entry
    allMovies[#allMovies + 1] = entry
  end

  -- 1. game.movieArchive() entries
  local arch = (game.movieArchive and game.movieArchive()) or {}
  for _, m in ipairs(arch) do
    local fac = (m.faction and m.faction ~= "" and m.faction) or (widgets.isKW() and "NOD" or "GDI")
    local finfo = widgets.factionInfo(fac)
    local title = (m.title and m.title ~= "" and m.title)
      or (m.titleKey and m.titleKey ~= "" and widgets.str(m.titleKey, nil))
      or m.fileName or m.file
    local desc = (m.description and m.description ~= "" and m.description)
      or (m.descriptionKey and m.descriptionKey ~= "" and widgets.str(m.descriptionKey, nil))
      or ""
    addMovie("arch_" .. fac, string.format("%s Transmissions", finfo.tag or fac), fac, {
      title = title,
      description = desc,
      file = m.file or m.fileName,
      files = m.files,
      eventName = m.fileName,
      unlocked = m.unlocked,
    })
  end

  -- 2. Campaign movies extracted from game.campaigns()
  local campaigns = (game.campaigns and game.campaigns()) or {}
  for _, cf in ipairs(campaigns) do
    local fac = tostring(cf.faction or (widgets.isKW() and "NOD" or "GDI"))
    local facTitle = widgets.str(cf.displayNameKey, cf.displayName ~= "" and cf.displayName or fac)
    local towNames = {}
    for _, tw in ipairs(cf.tows or {}) do
      local tname = widgets.str(tw.displayNameKey, tw.displayName ~= "" and tw.displayName or tw.id)
      towNames[tonumber(tw.index) or 0] = tname
    end

    for _, m in ipairs(cf.missions or {}) do
      local mTitle = widgets.str(m.displayNameKey, m.displayName ~= "" and m.displayName or m.title ~= "" and m.title or m.id)
      local actName = towNames[tonumber(m.towIndex) or -1]
      local gkey = actName and (fac .. "_tow_" .. tostring(m.towIndex)) or (fac .. "_missions")
      local glabel = actName and string.format("%s  —  %s", facTitle, actName) or string.format("%s Campaign", facTitle)
      local briefSummary = widgets.str(m.briefingTextKey, m.briefingText)

      local function tryCampaignClip(evName, evFiles, suffix)
        local hasFiles = type(evFiles) == "table" and #evFiles > 0
        if (not evName or evName == "") and not hasFiles then
          return
        end
        local evTitle = (evName and evName ~= "") and ui.string("VIDEO:" .. evName .. "_Title") or nil
        local evDesc = (evName and evName ~= "") and ui.string("VIDEO:" .. evName .. "_Desc") or nil
        local finalTitle = (evTitle and evTitle ~= "" and evTitle:gsub("[\r\n]+$", ""))
          or string.format("%02d. %s (%s)", tonumber(m.index) or 1, mTitle, suffix)
        local finalDesc = (evDesc and evDesc ~= "" and evDesc:gsub("[\r\n]+$", ""))
          or ((briefSummary and briefSummary ~= "") and briefSummary or string.format("%s — %s", glabel, finalTitle))
        addMovie(gkey, glabel, fac, {
          title = finalTitle,
          description = finalDesc,
          file = hasFiles and evFiles[1] or evName,
          files = hasFiles and evFiles or { evName },
          eventName = evName,
          unlocked = true,
        })
      end

      tryCampaignClip(m.introMovieName, m.introMovieFiles, "Intro")
      tryCampaignClip(m.briefingMovie, m.briefingMovieFiles, "Briefing")
      tryCampaignClip(m.overviewTalkingHead, m.talkingHeadFiles, "Transmission")
      tryCampaignClip(m.victoryMovieName, m.victoryMovieFiles, "Conclusion")
    end

    if (cf.finalMovieName and cf.finalMovieName ~= "") or (cf.finalMovieFiles and #cf.finalMovieFiles > 0) then
      local ev = cf.finalMovieName or ""
      local evTitle = ev ~= "" and ui.string("VIDEO:" .. ev .. "_Title") or nil
      local evDesc = ev ~= "" and ui.string("VIDEO:" .. ev .. "_Desc") or nil
      addMovie(fac .. "_finale", string.format("%s  —  Finale", facTitle), fac, {
        title = (evTitle and evTitle ~= "" and evTitle:gsub("[\r\n]+$", "")) or (facTitle .. " Finale"),
        description = (evDesc and evDesc ~= "" and evDesc:gsub("[\r\n]+$", "")) or (facTitle .. " Campaign Finale Transmission."),
        file = (cf.finalMovieFiles and cf.finalMovieFiles[1]) or ev,
        files = cf.finalMovieFiles,
        eventName = ev,
        unlocked = true,
      })
    end
    if (cf.alternateFinalMovieName and cf.alternateFinalMovieName ~= "") or (cf.alternateFinalMovieFiles and #cf.alternateFinalMovieFiles > 0) then
      local ev = cf.alternateFinalMovieName or ""
      local evTitle = ev ~= "" and ui.string("VIDEO:" .. ev .. "_Title") or nil
      local evDesc = ev ~= "" and ui.string("VIDEO:" .. ev .. "_Desc") or nil
      addMovie(fac .. "_finale", string.format("%s  —  Finale", facTitle), fac, {
        title = (evTitle and evTitle ~= "" and evTitle:gsub("[\r\n]+$", "")) or (facTitle .. " Alternate Finale"),
        description = (evDesc and evDesc ~= "" and evDesc:gsub("[\r\n]+$", "")) or (facTitle .. " Alternate Finale Transmission."),
        file = (cf.alternateFinalMovieFiles and cf.alternateFinalMovieFiles[1]) or ev,
        files = cf.alternateFinalMovieFiles,
        eventName = ev,
        unlocked = true,
      })
    end
  end

  return groupOrder, allMovies
end

local function selectMovieEntry(item)
  if not s or not item then
    return
  end
  s.selectedMovie = item
  if s.btnPlay then
    s.btnPlay.setEnabled(true)
  end
  if s.descList then
    local th = widgets.theme()
    local rows = {}
    local filesLabel = table.concat(item.files or { item.file }, ", ")
    rows[#rows + 1] = {
      isHeader = true,
      label = string.format("%s   [Files: %s]", item.title or "", filesLabel),
      color = th.gold,
    }
    local desc = (item.description and item.description ~= "") and item.description
      or string.format("%s — %s", item.groupLabel or "Transmission", item.title or "")
    for _, ln in ipairs(wrapTextLines(desc, 78)) do
      rows[#rows + 1] = { label = ln, color = th.text, disabled = true }
    end
    s.descList.scrollOffset = 0
    s.descList:setItems(rows, nil)
  end
end

local function setupTransmissionLog(screen)
  hideDebugClips(screen, 0)
  -- Hide off-screen dev test buttons on root (depths 3, 5, 7)
  for _, c in ipairs(screen:children()) do
    if c.name ~= "TransmissionLog" and (c.x or 0) < 0 then
      c.visible = false
      c.enabled = false
    end
  end

  local shell = require("cnc3.shell")
  shell.title(screen, "$VIDEO:TransmissionLog")

  local tl = screen:child("TransmissionLog") or screen
  if tl ~= screen and (tl.frames or 1) >= 15 then
    tl:gotoAndStop(15)
  end
  tl.alpha = 1

  local mf = tl:child("MainFrame") or tl
  mf.alpha = 1
  local descClip = mf:child("Description")
  if descClip and (descClip.frames or 1) >= 20 then
    descClip:gotoAndStop(20)
  end

  local groups, flatMovies = buildMovieCatalog()
  s.movieGroups = groups
  s.allMovies = flatMovies

  local th = widgets.theme()
  local movieHolder = mf:child("MovieListBox")
  s.movieList = widgets.listbox(movieHolder, {
    name = "movieList",
    rowHeight = 24,
    fontSize = 13,
    columns = {
      { width = 560, maxChars = 66 },
      { width = 180, maxChars = 22 },
      { width = 130, maxChars = 16 },
    },
    onSelect = function(_, row)
      if row and row.movie then
        selectMovieEntry(row.movie)
      end
    end,
    onDoubleClick = function(_, row)
      if row and row.movie then
        selectMovieEntry(row.movie)
        playMovieItems({ row.movie })
      end
    end,
  })

  local descHolder = descClip and descClip:child("DescriptionListBox") or nil
  if descHolder then
    s.descList = widgets.listbox(descHolder, {
      name = "descList",
      rowHeight = 20,
      fontSize = 13,
      maxChars = 86,
    })
  end

  local backClip = findDescendant(mf, "Back", 3)
  local playClip = findDescendant(mf, "Play", 3)
  local playAllClip = findDescendant(mf, "PlayAll", 3)

  if backClip then
    s.btnBack = widgets.button(backClip, "$Back", function()
      shell.go("main")
    end)
  end
  if playClip then
    s.btnPlay = widgets.button(playClip, widgets.str("$VIDEO:Play", "PLAY"), function()
      if not s or not s.selectedMovie then
        return
      end
      playMovieItems({ s.selectedMovie })
    end, { enabled = false, visible = true })
  end
  if playAllClip then
    s.btnPlayAll = widgets.button(playAllClip, widgets.str("$VIDEO:PlayAll", "PLAY ALL"), function()
      if not s or not s.allMovies or #s.allMovies == 0 then
        return
      end
      playMovieItems(s.allMovies)
    end, { enabled = #flatMovies > 0, visible = true })
  end

  -- Populate MovieListBox with grouped section headers + movies
  local rows = {}
  local firstSel = nil
  for _, grp in ipairs(groups) do
    if #grp.items > 0 then
      local finfo = widgets.factionInfo(grp.faction)
      rows[#rows + 1] = {
        isHeader = true,
        cols = { "=== " .. grp.label .. " ===", "", string.format("%d Clips", #grp.items) },
        color = th.gold,
      }
      for _, mv in ipairs(grp.items) do
        local filesBadge = (#(mv.files or {}) > 1)
          and string.format("%s (+%d)", mv.file, #mv.files - 1)
          or tostring(mv.file or "")
        rows[#rows + 1] = {
          cols = {
            "  " .. tostring(mv.title or mv.file),
            tostring(grp.faction or ""),
            filesBadge,
          },
          colColors = { th.textBright, finfo.color or th.accentBright, th.textDim },
          movie = mv,
        }
        if not firstSel then
          firstSel = #rows
        end
      end
    end
  end

  if s.movieList then
    s.movieList:setItems(rows, firstSel)
    if firstSel and rows[firstSel] and rows[firstSel].movie then
      selectMovieEntry(rows[firstSel].movie)
    end
  end

  -- Fullscreen 1024x768 VP6 playback surface + click-to-stop shield + subtitle bar
  s.movieSurface = widgets.rect(screen, 0, 0, 1024, 768, 0xFFFFFF, 1.0, 60000, "archiveMovieSurface")
  if s.movieSurface then
    s.movieSurface.image = nil
    s.movieSurface.visible = false
  end
  s.movieSkipHit = widgets.rect(screen, 0, 0, 1024, 768, 0x000000, 0.001, 60010, "archiveMovieHit")
  if s.movieSkipHit then
    s.movieSkipHit.visible = false
    s.movieSkipHit.enabled = false
    s.movieSkipHit:on("click", function()
      stopMoviePlayback()
    end)
  end
  s.subBg = widgets.rect(screen, 200, SUBTITLE_Y, 624, 26, 0x000000, 0.65, 60020, "archiveSubBg")
  if s.subBg then
    s.subBg.visible = false
  end
  s.subLbl = widgets.label(screen, "", 220, SUBTITLE_Y + 3, {
    size = SUBTITLE_FONT,
    color = 0xFFFFFF,
    outline = true,
    depth = 60021,
  })
  if s.subLbl then
    s.subLbl.setVisible(false)
  end
end

-- ===================================================================================================
-- Lifecycle & Exports
-- ===================================================================================================

function archives.onShow(screen, args)
  local sname = string.lower((screen and screen.screen) or "")
  local mode = (sname == "transmissionlog" or (args and args.screenMode == "movies")) and "movies" or "intel"

  s = {
    screen = screen,
    sname = sname,
    mode = mode,
    args = type(args) == "table" and args or {},
    playingMovie = false,
    movieQueue = {},
    movieQueuePos = 0,
  }

  if mode == "movies" then
    setupTransmissionLog(screen)
  else
    setupIntelDatabase(screen)
  end
end

function archives.onUpdate(screen)
  if not s or s.screen ~= screen then
    return
  end
  if s.playingMovie then
    local mv = game.movie and game.movie() or nil
    if not mv or mv.ended then
      advanceMovieQueue()
    else
      updateMovieSubtitle(mv)
    end
  end
end

function archives.onKey(screen, key, down, repeated, shift, caps)
  if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
    return true
  end
  if not down or not s then
    return false
  end
  if key == "ESC" or key == "ESCAPE" then
    if s.playingMovie then
      stopMoviePlayback()
      return true
    end
    local shell = require("cnc3.shell")
    shell.go("main")
    return true
  elseif (key == "ENTER" or key == "RETURN") and s.mode == "movies" and not s.playingMovie and s.selectedMovie then
    playMovieItems({ s.selectedMovie })
    return true
  end
  return false
end

function archives.onHide()
  if s and s.playingMovie then
    if game.stopMovie then
      game.stopMovie()
    end
    s.playingMovie = false
  end
  s = nil
end

function archives.state()
  return s and {
    mode = s.mode,
    screen = s.sname,
    intelCategories = s.intelCategories and #s.intelCategories or 0,
    selectedIntel = s.selectedIntel,
    movieCount = s.allMovies and #s.allMovies or 0,
    selectedMovie = s.selectedMovie,
    playingMovie = s.playingMovie,
  } or nil
end

return archives
