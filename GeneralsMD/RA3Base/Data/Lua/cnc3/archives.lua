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

local function collectTextFields(clip, out, maxDepth)
  out = out or {}
  if not clip or not clip.alive or (maxDepth or 0) < 0 then
    return out
  end
  for _, c in ipairs(clip:children()) do
    if c.kind == "text" then
      out[#out + 1] = c
    elseif c.kind == "movieclip" and (maxDepth or 0) > 0 then
      collectTextFields(c, out, (maxDepth or 0) - 1)
    end
  end
  return out
end

local function setupCc3IntelDatabase(screen)
  if (screen.frames or 1) >= 9 then
    screen:gotoAndStop(9)
  end
  hideDebugClips(screen, 0)

  local inGame = (s and s.args and s.args.inGame == true) or false
  local shell = nil
  if not inGame then
    shell = require("cnc3.shell")
    shell.title(screen, "$APT:IntelligenceDatabase")
  else
    local vw, vh = ui.viewport()
    local sc = (vw and vh and vw > 0 and vh > 0) and math.min(vw / 1024, vh / 768) or 1
    if sc <= 0 then sc = 1 end
    local dw, dh = (vw or 1024) / sc, (vh or 768) / sc
    local dl, dt = (1024 - dw) * 0.5, (768 - dh) * 0.5
    local dim = widgets.rect(screen, dl - 2, dt - 2, dw + 4, dh + 4, 0x000000, 0.72, 0, "cc3InGameIdbBackdrop")
    if dim then
      dim:on("press", function() end)
      dim:on("click", function() end)
      dim:on("rightClick", function() end)
    end
  end

  local idb = screen:child("IntelDatabase") or screen
  idb.alpha = 1
  local th = widgets.theme()

  -- Ensure top banner title (character 163 inside depth 92 clip) is localized
  for _, c in ipairs(idb:children()) do
    if c.name == "" and c.kind == "movieclip" then
      local tf = widgets.findText(c, 3)
      if tf then
        local cur = tostring(tf.text or "")
        if cur:sub(1, 1) == "$" or cur:find("Intelligence", 1, true) then
          tf.text = widgets.str("$APT:IntelligenceDatabase",
            widgets.str("$IDB:IntelligenceDatabse", "INTELLIGENCE DATABASE"))
        end
      end
    end
  end

  -- Bottom Back button
  local backClip = findDescendant(idb, "Back", 3)
  if backClip then
    local backLabel = inGame and "$APT:Close" or "$Back"
    s.btnBack = widgets.button(backClip, backLabel, function()
      if s and s.args and s.args.inGame and s.args.onBack then
        s.args.onBack()
      elseif shell then
        shell.back((s and s.args and s.args.from) or "main", s and s.args and s.args.fromArgs)
      end
    end)
  end

  -- Load & organize game.intelCatalog()
  local raw = (game.intelCatalog and game.intelCatalog()) or { categories = {}, entries = {} }
  local catMap = {}
  local allCategories = {}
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
      allCategories[#allCategories + 1] = obj
    end
  end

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
      allCategories[#allCategories + 1] = cat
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
      read = false,
    }
    if item.unlocked then
      cat.unlockedCount = cat.unlockedCount + 1
    end
    cat.entries[#cat.entries + 1] = item
  end

  -- Retail 0x0044591A: opening IntelDatabase from Campaign (or in-game mission HUD) filters to that campaign's faction;
  -- opening from MainMenu shows all factions' categories.
  local wantFac = nil
  if s.args and (s.args.from == "campaign" or s.args.inGame) and s.args.faction then
    local fl = string.lower(tostring(s.args.faction))
    if fl == "gdi" then
      wantFac = "GDI"
    elseif fl == "nod" then
      wantFac = "NOD"
    elseif fl == "alien" or fl == "scrin" then
      wantFac = "Alien"
    end
  end

  local categories = {}
  for _, c in ipairs(allCategories) do
    if #c.entries > 0 and (not wantFac or c.faction == wantFac) then
      categories[#categories + 1] = c
    end
  end
  if #categories == 0 then
    for _, c in ipairs(allCategories) do
      if #c.entries > 0 then
        categories[#categories + 1] = c
      end
    end
  end
  s.intelCategories = categories

  -- Right-side ActiveIntelWindow: frame 9 is settled _show, frame 20 is settled _hide ($IDB:IntelDbInstructions)
  local activeWin = idb:child("ActiveIntelWindow")
  local proseSlots = {}
  local VIS_PROSE = 13
  local PROSE_LINE_H = 21
  local PROSE_W = 432
  local PROSE_H = 286
  local proseReader = nil
  local proseSbTrack, proseSbThumb, proseSbUp, proseSbDn = nil, nil, nil, nil
  local proseState = {
    lines = {},
    scroll = 0,
    dragging = false,
    dragGrabY = 0,
  }

  local function syncActiveWinMode(showEntry)
    if not activeWin or not activeWin.alive then
      return nil
    end
    if showEntry then
      if not activeWin:gotoAndStop(9) then
        activeWin:gotoAndStop("_show")
      end
      local entryHolder = activeWin:child("ActiveIntelEntry")
      if entryHolder then
        entryHolder.visible = false
        entryHolder.enabled = false
      end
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
      if proseReader and proseReader.alive then
        proseReader.visible = true
      end
      return imgClip
    else
      if proseReader and proseReader.alive then
        proseReader.visible = false
      end
      if not activeWin:gotoAndStop(20) then
        activeWin:gotoAndStop("_hide")
      end
      local instrTf = widgets.findText(activeWin, 3)
      if instrTf then
        local instr = widgets.str("$IDB:IntelDbInstructions",
          "Please select a file from the menu to view stored intelligence.")
        local wrappedInstr = wrapTextLines(instr, 36)
        instrTf.text = table.concat(wrappedInstr, "\n")
      end
      return nil
    end
  end

  local function renderProse()
    if not proseReader or not proseReader.alive then
      return
    end
    proseReader:clearLines()
    local total = #proseState.lines
    local maxScroll = math.max(0, total - VIS_PROSE)
    proseState.scroll = math.max(0, math.min(maxScroll, proseState.scroll))
    local hasScroll = total > VIS_PROSE

    if proseSbTrack and proseSbTrack.alive then
      proseSbTrack.visible = hasScroll
      proseSbThumb.visible = hasScroll
      proseSbUp.visible = hasScroll
      proseSbDn.visible = hasScroll
      if hasScroll then
        local sbX = PROSE_W - 13
        local trackY, trackH = 15, PROSE_H - 30
        local cx = sbX + 6
        proseReader:drawLine({ cx - 3, 9, cx, 4, cx + 3, 9 }, th.accentBright, 1.4)
        proseReader:drawLine({ cx - 3, PROSE_H - 9, cx, PROSE_H - 4, cx + 3, PROSE_H - 9 }, th.accentBright, 1.4)
        local thH = math.max(18, math.floor(trackH * VIS_PROSE / total))
        local thY = trackY + math.floor((trackH - thH) * (proseState.scroll / math.max(1, maxScroll)))
        proseSbThumb.y = thY
        proseSbThumb.scaleY = thH / 100.0
      end
    end

    for i = 1, VIS_PROSE do
      local slot = proseSlots[i]
      local ln = proseState.lines[proseState.scroll + i]
      if slot then
        if ln then
          slot.setColor(ln.color or th.textBright)
          slot.setText(ln.text or "")
          slot.setVisible(true)
        else
          slot.setText("")
          slot.setVisible(false)
        end
      end
    end
  end

  local function scrollProseBy(delta)
    local maxScroll = math.max(0, #proseState.lines - VIS_PROSE)
    local nxt = math.max(0, math.min(maxScroll, proseState.scroll + delta))
    if nxt ~= proseState.scroll then
      proseState.scroll = nxt
      renderProse()
    end
  end

  if activeWin then
    syncActiveWinMode(true)
    proseReader = widgets.container(activeWin, "cc3IntelProse", 183, 24, 19500)
    if proseReader then
      local wheelCatch = widgets.rect(proseReader, 0, 0, PROSE_W, PROSE_H, 0x000000, 0.001, 1)
      if wheelCatch then
        wheelCatch:on("wheel", function(notches)
          scrollProseBy(-(tonumber(notches) or 0) * 2)
        end)
      end
      for i = 1, VIS_PROSE do
        local lbl = widgets.label(proseReader, "", 4, (i - 1) * PROSE_LINE_H, {
          size = 13,
          color = th.textBright,
          shadow = true,
          maxChars = 256,
          depth = 10 + i,
        })
        proseSlots[i] = lbl
      end
      local sbX = PROSE_W - 13
      proseSbTrack = widgets.rect(proseReader, sbX, 15, 12, PROSE_H - 30, th.track, 0.85, 40)
      proseSbThumb = widgets.rect(proseReader, sbX + 1, 16, 10, 24, th.accent, 0.92, 41)
      proseSbUp = widgets.rect(proseReader, sbX, 0, 12, 14, th.bgAlt, 0.92, 42)
      proseSbDn = widgets.rect(proseReader, sbX, PROSE_H - 14, 12, 14, th.bgAlt, 0.92, 43)
      if proseSbUp then
        proseSbUp:on("click", function() scrollProseBy(-1) end)
        proseSbUp:on("wheel", function(n) scrollProseBy(-(tonumber(n) or 0) * 2) end)
      end
      if proseSbDn then
        proseSbDn:on("click", function() scrollProseBy(1) end)
        proseSbDn:on("wheel", function(n) scrollProseBy(-(tonumber(n) or 0) * 2) end)
      end
      if proseSbTrack then
        proseSbTrack:on("click", function()
          local _, ry = widgets.mouseInClip(proseReader, wheelCatch)
          if proseSbThumb and ry < proseSbThumb.y then
            scrollProseBy(-VIS_PROSE)
          else
            scrollProseBy(VIS_PROSE)
          end
        end)
        proseSbTrack:on("wheel", function(n) scrollProseBy(-(tonumber(n) or 0) * 2) end)
      end
      if proseSbThumb then
        proseSbThumb:on("wheel", function(n) scrollProseBy(-(tonumber(n) or 0) * 2) end)
      end
    end
  end

  -- Select & display an IntelDB entry per retail 0x004480B6 (Header, Body, optional Footer, ActiveIntelDBImage)
  local entryNodes = {}
  local function refreshEntryStates()
    for _, en in ipairs(entryNodes) do
      en.render()
    end
  end

  local function selectCc3Entry(entry)
    if not s then
      return
    end
    s.selectedIntel = entry
    if not entry then
      syncActiveWinMode(false)
      refreshEntryStates()
      return
    end
    entry.read = true
    local imgClip = syncActiveWinMode(true)

    -- Build clean multi-line prose (53 display cols -> ~28 CJK chars/line so 25..27-char CSF lines never leave 1..2-char orphans)
    local lines = {}
    local hdr = (entry.header and entry.header ~= "") and entry.header or entry.title or ""
    if hdr ~= "" then
      for _, ln in ipairs(wrapTextLines(hdr, 53)) do
        lines[#lines + 1] = { text = ln, color = th.gold }
      end
      lines[#lines + 1] = { text = "", color = th.text }
    end

    local bodySrc = (entry.body and entry.body ~= "") and entry.body
      or widgets.str("IDB:" .. tostring(entry.categoryId) .. "_" .. tostring(entry.entryId) .. "_body",
        widgets.str("IDB:" .. tostring(entry.entryId) .. "_body", ""))
    for _, ln in ipairs(wrapTextLines(bodySrc, 53)) do
      lines[#lines + 1] = { text = ln, color = th.textBright }
    end

    if entry.footer and entry.footer ~= "" then
      lines[#lines + 1] = { text = "", color = th.text }
      for _, ln in ipairs(wrapTextLines(entry.footer, 53)) do
        lines[#lines + 1] = { text = ln, color = th.accentBright }
      end
    end

    proseState.lines = lines
    proseState.scroll = 0
    renderProse()

    if imgClip and imgClip.alive then
      local tex = tostring(entry.textureId or ""):gsub("^%s+", ""):gsub("%s+$", "")
      if tex ~= "" then
        imgClip.visible = true
        imgClip.imageFits = true
        imgClip.image = tex
      else
        imgClip.image = nil
        imgClip.visible = false
      end
    end

    refreshEntryStates()
  end

  -- Left-side native IntelDbInterface (Mask + IntelList + CategoryNode + ListEntryButton + ScrollBar)
  local leftPane = idb:child("IntelDbInterface")
  if not leftPane then
    return
  end
  local maskClip = leftPane:child("Mask")
  local intelList = leftPane:child("IntelList")
  local scrollBar = leftPane:child("ScrollBar")
  if maskClip then maskClip.visible = true end
  if intelList then
    intelList.visible = true
    intelList.y = 0.2
    -- Hide only the design-time "IntelDbList" placeholder inside IntelList (depth 1)
    for _, ch in ipairs(intelList:children()) do
      ch.visible = false
      ch.enabled = false
    end
  end
  if scrollBar then scrollBar.visible = true end

  local LINE_H = 35
  local VIS_ROWS = 17 -- Math.floor(596 / 35) in retail IntelDatabase.apt char 88
  local BAR_Y = 26
  local BAR_H = 544

  local listState = {
    totalRows = 0,
    scrollRow = 0,
    thumbDragging = false,
    thumbGrabOffset = 0,
  }

  local sbBarBg = scrollBar and scrollBar:child("BarBg") or nil
  local sbBar = scrollBar and scrollBar:child("Bar") or nil
  local sbUp = scrollBar and scrollBar:child("UpButton") or nil
  local sbDown = scrollBar and scrollBar:child("DownButton") or nil
  local sbThumb = scrollBar and scrollBar:child("Thumb") or nil

  local function syncLeftScrollBar()
    if not intelList or not intelList.alive then
      return
    end
    local maxRow = math.max(0, listState.totalRows - VIS_ROWS)
    listState.scrollRow = math.max(0, math.min(maxRow, listState.scrollRow))
    intelList.y = 0.2 - listState.scrollRow * LINE_H

    if not scrollBar or not scrollBar.alive then
      return
    end
    local enabled = listState.totalRows > VIS_ROWS
    if not enabled then
      if sbBarBg then if not sbBarBg:gotoAndStop(20) then sbBarBg:gotoAndStop("_disabled") end end
      if sbUp then if not sbUp:gotoAndStop(9) then sbUp:gotoAndStop("_disabled") end end
      if sbDown then if not sbDown:gotoAndStop(9) then sbDown:gotoAndStop("_disabled") end end
      if sbThumb then sbThumb.visible = false end
      return
    end

    if sbBarBg then if not sbBarBg:gotoAndStop(9) then sbBarBg:gotoAndStop("_enabled") end end
    if sbUp then if not sbUp:gotoAndStop(18) then sbUp:gotoAndStop("_up") end end
    if sbDown then if not sbDown:gotoAndStop(18) then sbDown:gotoAndStop("_up") end end
    if sbThumb then
      sbThumb.visible = true
      if not sbThumb:gotoAndStop(9) then
        sbThumb:gotoAndStop("_enabled")
      end
      local inc = BAR_H / math.max(1, listState.totalRows)
      local thumbH = math.max(24.0, math.min(BAR_H, inc * VIS_ROWS))
      local contact = sbThumb:child("Contact")
      local art = sbThumb:child("Art")
      if contact then
        contact.scaleY = thumbH / 24.0
      end
      if art then
        local top = art:child("Top")
        local mid = art:child("Middle")
        local bot = art:child("Bottom")
        local midMask = art:child("MiddleMask")
        if top then top.y = 0 end
        if mid then mid.y = 3 end
        if bot then bot.y = thumbH - 4 end
        if midMask then
          midMask.y = 3
          midMask.scaleY = math.max(0.01, (thumbH - 6) / 544.0)
        end
      end
      local availTrack = math.max(0.0, BAR_H - thumbH)
      local ratio = (maxRow > 0) and (listState.scrollRow / maxRow) or 0.0
      sbThumb.y = BAR_Y + availTrack * ratio
      listState.thumbH = thumbH
    end
  end

  local function scrollLeftBy(deltaRows)
    local maxRow = math.max(0, listState.totalRows - VIS_ROWS)
    local nxt = math.max(0, math.min(maxRow, listState.scrollRow + deltaRows))
    if nxt ~= listState.scrollRow then
      listState.scrollRow = nxt
      syncLeftScrollBar()
    end
  end

  local onLeftWheel = function(notches)
    scrollLeftBy(-(tonumber(notches) or 0) * 2)
  end

  -- Wheel catcher behind IntelList inside IntelDbInterface (depth 2, below IntelList at depth 3)
  local leftWheelBg = widgets.rect(leftPane, 0, 0, 464, 596, 0x000000, 0.001, 2, "cc3IdbWheelBg")
  if leftWheelBg then
    leftWheelBg:on("wheel", onLeftWheel)
  end

  -- Wire native ScrollBar UpButton, DownButton, Bar track, and Thumb drag
  local function wireScrollArrow(arrowClip, delta)
    if not arrowClip then return end
    arrowClip:on("wheel", onLeftWheel)
    for _, ch in ipairs(arrowClip:children()) do
      if ch.kind == "button" then
        ch:on("wheel", onLeftWheel)
        ch:on("enter", function()
          if listState.totalRows > VIS_ROWS then
            if not arrowClip:gotoAndStop(27) then arrowClip:gotoAndStop("_over") end
          end
        end)
        ch:on("leave", function()
          if listState.totalRows > VIS_ROWS then
            if not arrowClip:gotoAndStop(18) then arrowClip:gotoAndStop("_up") end
          end
        end)
        ch:on("press", function()
          if listState.totalRows > VIS_ROWS then
            if not arrowClip:gotoAndStop(40) then arrowClip:gotoAndStop("_press") end
          end
        end)
        ch:on("click", function()
          if listState.totalRows > VIS_ROWS then
            widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
            scrollLeftBy(delta)
            if not arrowClip:gotoAndStop(27) then arrowClip:gotoAndStop("_over") end
          end
        end)
      end
    end
  end

  if sbUp then
    if not sbUp:gotoAndStop(18) then sbUp:gotoAndStop("_up") end
    wireScrollArrow(sbUp, -2)
  end
  if sbDown then
    if not sbDown:gotoAndStop(18) then sbDown:gotoAndStop("_up") end
    wireScrollArrow(sbDown, 2)
  end
  if sbBar then
    sbBar:on("wheel", onLeftWheel)
    for _, ch in ipairs(sbBar:children()) do
      if ch.kind == "movieclip" then
        -- Retail IntelDatabase.apt char 94 frame 0 sets this._visible = false (design-time cyan guide box)
        ch.visible = false
      elseif ch.kind == "button" then
        ch:on("wheel", onLeftWheel)
        ch:on("press", function()
          if listState.totalRows <= VIS_ROWS or not sbThumb then return end
          local _, ry = widgets.mouseInClip(scrollBar, sbBar)
          local barLocalY = BAR_Y + ry * (BAR_H / 24.0)
          if barLocalY < sbThumb.y then
            scrollLeftBy(-VIS_ROWS)
          elseif barLocalY > sbThumb.y + (listState.thumbH or 24) then
            scrollLeftBy(VIS_ROWS)
          end
        end)
      end
    end
  end
  if sbThumb then
    if not sbThumb:gotoAndStop(9) then sbThumb:gotoAndStop("_enabled") end
    local contact = sbThumb:child("Contact")
    local art = sbThumb:child("Art")
    local function setThumbVisual(labelFrame)
      if not art then return end
      for _, partName in ipairs({ "Top", "Middle", "Bottom" }) do
        local p = art:child(partName)
        if p then p:gotoAndStop(labelFrame) end
      end
    end
    setThumbVisual(9) -- settled _up
    local hitBtn = contact and contact:children()[1] or contact
    if hitBtn then
      hitBtn:on("wheel", onLeftWheel)
      hitBtn:on("enter", function() if not listState.thumbDragging then setThumbVisual(19) end end)
      hitBtn:on("leave", function() if not listState.thumbDragging then setThumbVisual(9) end end)
      hitBtn:on("press", function()
        if listState.totalRows <= VIS_ROWS then return end
        setThumbVisual(30)
        local _, my = ui.mouse()
        listState.thumbDragging = true
        listState.thumbStartMouseY = my
        listState.thumbStartRow = listState.scrollRow
      end)
      hitBtn:on("click", function()
        listState.thumbDragging = false
        setThumbVisual(19)
      end)
      hitBtn:on("releaseOutside", function()
        listState.thumbDragging = false
        setThumbVisual(9)
      end)
    end
  end

  s.cc3UpdateScrollDrag = function()
    if not listState.thumbDragging or not scrollBar or not scrollBar.alive then
      return
    end
    if listState.totalRows <= VIS_ROWS then
      listState.thumbDragging = false
      return
    end
    local _, my = ui.mouse()
    local _, wy0, _, wy1 = scrollBar:bounds()
    if not wy0 or wy1 <= wy0 then
      return
    end
    local stageScaleY = (wy1 - wy0) / 596.0
    local dyStage = (my - (listState.thumbStartMouseY or my)) / math.max(0.1, stageScaleY)
    local maxRow = math.max(1, listState.totalRows - VIS_ROWS)
    local availTrack = math.max(1.0, BAR_H - (listState.thumbH or 24.0))
    local dRows = math.floor(dyStage * maxRow / availTrack + 0.5)
    local nxt = math.max(0, math.min(maxRow, (listState.thumbStartRow or 0) + dRows))
    if nxt ~= listState.scrollRow then
      listState.scrollRow = nxt
      syncLeftScrollBar()
    end
  end

  -- Build CategoryNode & ListEntryButton instances inside IntelList
  local catNodes = {}

  local function layoutCategories()
    local rowCursor = 0
    for _, cn in ipairs(catNodes) do
      if cn.clip and cn.clip.alive then
        cn.clip.y = rowCursor * LINE_H
        local rowsUsed = 1 + (cn.isOpen and #cn.entries or 0)
        rowCursor = rowCursor + rowsUsed
      end
    end
    listState.totalRows = rowCursor
    syncLeftScrollBar()
  end

  if intelList then
    for cIdx, cat in ipairs(categories) do
      local catClip = intelList:attach("inteldatabase:CategoryNode", "Category" .. tostring(cIdx - 1), 100 + cIdx)
      if catClip then
        local isOpen = (cIdx == 1)
        local cn = {
          cat = cat,
          clip = catClip,
          isOpen = isOpen,
          syncInd = nil,
          entries = {},
        }
        catNodes[#catNodes + 1] = cn

        local hdr = catClip:child("Header")
        if hdr then
          local facIcon = hdr:child("FactionIcon")
          if facIcon then
            local settled = (cat.faction == "NOD" and 19) or (cat.faction == "Alien" and 30) or 9
            if not facIcon:gotoAndStop(settled) then
              facIcon:gotoAndStop(cat.faction)
            end
          end
          local ind = hdr:child("Ind")
          local function syncInd()
            if not ind then return end
            if cn.isOpen then
              if not ind:gotoAndStop(20) then ind:gotoAndStop("_open") end
            else
              if not ind:gotoAndStop(9) then ind:gotoAndStop("_close") end
            end
          end
          cn.syncInd = syncInd
          syncInd()

          local disTxt = hdr:child("DisabledText")
          if disTxt then disTxt.visible = false end
          local txtClip = hdr:child("Text")
          if txtClip then
            txtClip.visible = true
            local tfs = collectTextFields(txtClip, {}, 2)
            if tfs[1] then
              tfs[1].text = cat.title
            end
            if tfs[2] then
              tfs[2].text = string.format("%d / %d", cat.unlockedCount, #cat.entries)
            end
          end

          local relTrans = hdr:child("ReleaseTrans")
          local downSt = hdr:child("DownState")
          local overSt = hdr:child("OverState")
          local upSt = hdr:child("UpState")
          if relTrans then relTrans.visible = false end
          local hState = { over = false, down = false }
          local function renderHeader()
            if downSt then downSt.visible = hState.down end
            if overSt then
              overSt.visible = (not hState.down) and hState.over
              if overSt.visible then overSt:gotoAndStop(1) end
            end
            if upSt then upSt.visible = (not hState.down) and (not hState.over) end
          end
          renderHeader()

          local hBtn = hdr:child("Bttn") or hdr
          hBtn:on("wheel", onLeftWheel)
          hBtn:on("enter", function()
            hState.over = true
            widgets.playSound("Gui_ShellButtonHover", "GuiShellButtonHover")
            renderHeader()
          end)
          hBtn:on("leave", function()
            hState.over = false
            hState.down = false
            renderHeader()
          end)
          hBtn:on("press", function()
            hState.down = true
            renderHeader()
          end)
          hBtn:on("releaseOutside", function()
            hState.down = false
            hState.over = false
            renderHeader()
          end)
          hBtn:on("click", function()
            hState.down = false
            widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
            cn.isOpen = not cn.isOpen
            syncInd()
            for _, ec in ipairs(cn.entries) do
              if ec.clip and ec.clip.alive then
                ec.clip.visible = cn.isOpen
                ec.clip.enabled = cn.isOpen
              end
            end
            renderHeader()
            layoutCategories()
          end)
        end

        -- Attach ListEntryButton rows under this CategoryNode
        for eIdx, entry in ipairs(cat.entries) do
          local eClip = catClip:attach("inteldatabase:ListEntryButton", "Entry" .. tostring(eIdx), 200 + eIdx)
          if eClip then
            eClip.x = 0
            eClip.y = eIdx * LINE_H
            eClip.visible = isOpen
            eClip.enabled = isOpen

            local newInd = eClip:child("NewInd")
            local relTrans = eClip:child("ReleaseTrans")
            local selSt = eClip:child("TabSelectedUpState")
            local downSt = eClip:child("DownState")
            local overSt = eClip:child("OverState")
            local upSt = eClip:child("UpState")
            local notRead = eClip:child("NotReadInd")
            local disTxt = eClip:child("DisabledText")
            local txtClip = eClip:child("Text")

            if newInd then newInd.visible = false end
            if relTrans then relTrans.visible = false end
            if disTxt then disTxt.visible = false end
            if txtClip then
              txtClip.visible = true
              local tf = widgets.findText(txtClip, 2)
              if tf then
                tf.text = entry.title
              end
            end

            local eState = { over = false, down = false }
            local function renderEntry()
              if not eClip.alive then return end
              local isSel = (s and s.selectedIntel == entry)
              if selSt then selSt.visible = isSel end
              if downSt then downSt.visible = (not isSel) and eState.down end
              if overSt then
                overSt.visible = (not isSel) and (not eState.down) and eState.over
                if overSt.visible then overSt:gotoAndStop(1) end
              end
              if upSt then upSt.visible = (not isSel) and (not eState.down) and (not eState.over) end
              if notRead then notRead.visible = (not isSel) and (not entry.read) end
            end

            local eNode = { clip = eClip, entry = entry, render = renderEntry }
            cn.entries[#cn.entries + 1] = eNode
            entryNodes[#entryNodes + 1] = eNode

            local eBtn = eClip:child("Bttn") or eClip
            eBtn:on("wheel", onLeftWheel)
            eBtn:on("enter", function()
              eState.over = true
              widgets.playSound("Gui_ShellButtonHover", "GuiShellButtonHover")
              renderEntry()
            end)
            eBtn:on("leave", function()
              eState.over = false
              eState.down = false
              renderEntry()
            end)
            eBtn:on("press", function()
              eState.down = true
              renderEntry()
            end)
            eBtn:on("releaseOutside", function()
              eState.down = false
              eState.over = false
              renderEntry()
            end)
            eBtn:on("click", function()
              eState.down = false
              widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
              selectCc3Entry(entry)
            end)

            renderEntry()
          end
        end
      end
    end
  end

  layoutCategories()

  -- If opened with an explicit entryId (e.g. clicking TacticalNewIntelligencePopUp), expand its category & select it
  local wantEntryId = s.args and s.args.selectEntryId and string.lower(tostring(s.args.selectEntryId)) or nil
  local matchedEntry = nil
  if wantEntryId and wantEntryId ~= "" then
    local rowCursor = 0
    for _, cn in ipairs(catNodes) do
      for eIdx, ec in ipairs(cn.entries) do
        if string.lower(tostring(ec.entry.entryId or "")) == wantEntryId then
          matchedEntry = ec.entry
          if not cn.isOpen then
            cn.isOpen = true
            if cn.syncInd then cn.syncInd() end
            for _, sub in ipairs(cn.entries) do
              if sub.clip and sub.clip.alive then
                sub.clip.visible = true
                sub.clip.enabled = true
              end
            end
            layoutCategories()
          end
          local targetRow = rowCursor + eIdx
          if targetRow >= VIS_ROWS then
            listState.scrollRow = math.max(0, targetRow - math.floor(VIS_ROWS * 0.5))
            syncLeftScrollBar()
          end
          break
        end
      end
      if matchedEntry then
        break
      end
      rowCursor = rowCursor + 1 + (cn.isOpen and #cn.entries or 0)
    end
  end

  if matchedEntry then
    selectCc3Entry(matchedEntry)
  elseif categories[1] and categories[1].entries[1] then
    selectCc3Entry(categories[1].entries[1])
  else
    selectCc3Entry(nil)
  end
end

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
  if widgets.isCC3() or (widgets.kwCampaignUiActive and widgets.kwCampaignUiActive()) then
    return setupCc3IntelDatabase(screen)
  end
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
      shell.back((s and s.args and s.args.from) or "main", s and s.args and s.args.fromArgs)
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

  local wantInitialFac = "ALL"
  if s.args and s.args.faction then
    local fl = string.lower(tostring(s.args.faction))
    if fl == "gdi" and factionsSeen.GDI then
      wantInitialFac = "GDI"
    elseif fl == "nod" and factionsSeen.NOD then
      wantInitialFac = "NOD"
    elseif (fl == "alien" or fl == "scrin") and factionsSeen.Alien then
      wantInitialFac = "Alien"
    end
  end
  s.intelFactionFilter = wantInitialFac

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
      local active = (pe.id == s.intelFactionFilter)
      pe.bg.image = string.format("color:%06x", active and th.bgSelected or th.bgAlt)
      pe.bg.imageFits = true
      pe.lbl.setColor(active and th.gold or th.text)
      widgets.drawBorder(pe.clip, 0, 0, pw, 22, active and th.accentBright or th.borderDim, 1)
    end
    topOffset = 30
  end

  -- Category ComboBox
  local initLabelPrefix = (s.intelFactionFilter == "Alien" and "SCRIN ") or (s.intelFactionFilter ~= "ALL" and (s.intelFactionFilter .. " ") or "")
  local comboItems = { { label = string.format("All %sCategories", initLabelPrefix), value = "ALL" } }
  for _, cat in ipairs(nonEmptyCats) do
    if s.intelFactionFilter == "ALL" or cat.faction == s.intelFactionFilter then
      comboItems[#comboItems + 1] = {
        label = string.format("%s (%d)", cat.title, #cat.entries),
        value = cat.id,
        side = cat.faction,
      }
    end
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

  rebuildIntelEntryList("ALL", s.intelFactionFilter)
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
      shell.back((s and s.args and s.args.from) or "main", s and s.args and s.args.fromArgs)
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
  if s.cc3UpdateScrollDrag then
    s.cc3UpdateScrollDrag()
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
    if s.args and s.args.inGame and s.args.onBack then
      s.args.onBack()
      return true
    end
    local shell = require("cnc3.shell")
    shell.back((s and s.args and s.args.from) or "main", s and s.args and s.args.fromArgs)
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
