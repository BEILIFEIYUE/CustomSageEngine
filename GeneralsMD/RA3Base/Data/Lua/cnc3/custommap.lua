-- cnc3/custommap.lua -- Kane's Wrath ("kw") & C&C3 Custom Map selection controller (`loadcustommap`).
--
-- Wires `loadcustommap.manifest` (`CustomMap.CustomeMapTitle`, `CustomMap.Contents.<d25>.MapList`,
-- `CustomMap.Contents.<d3>.<d17>.<d3>.CurrentMap`, Official / Custom / All filter tabs, localized map
-- metadata & description, `NavBar` difficulty spinner, `Back`, and `StartGame` / double-click to launch
-- into `shell.go("skirmish", { selectedMap = map.file })`).

local widgets = require("cnc3.widgets")
local shell = require("cnc3.shell")

local custommap = {}

local DIFFICULTIES = {
  { value = "easy",   key = "$GUI:EasyCaps",   fallback = "EASY DIFFICULTY" },
  { value = "medium", key = "$GUI:MediumCaps", fallback = "MEDIUM DIFFICULTY" },
  { value = "hard",   key = "$GUI:HardCaps",   fallback = "HARD DIFFICULTY" },
  { value = "brutal", key = "$GUI:BrutalCaps", fallback = "BRUTAL DIFFICULTY" },
}

local s = nil

-- --- APT hierarchy & coordinate helpers ------------------------------------------------------------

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
    sx1, sy1 = widgets.toStage(holder, defaultW or 220, defaultH or 200)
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

local function wrapLines(text, maxChars, maxLines)
  local out = {}
  local raw = tostring(text or ""):gsub("\r\n", "\n"):gsub("\r", "\n")
  for para in (raw .. "\n"):gmatch("([^\n]*)\n") do
    local line = ""
    for word in para:gmatch("%S+") do
      if line == "" then
        line = word
      elseif #line + 1 + #word <= maxChars then
        line = line .. " " .. word
      else
        out[#out + 1] = line
        if maxLines and #out >= maxLines then
          return out
        end
        line = word
      end
    end
    if line ~= "" or #out == 0 then
      out[#out + 1] = line
      if maxLines and #out >= maxLines then
        return out
      end
    end
  end
  return out
end

local function mapDescriptionText(m)
  if not m then
    return ""
  end
  if m.description and m.description ~= "" then
    return m.description
  end
  local kind = m.official and widgets.str("GUI:Official", "Official") or widgets.str("GUI:Custom", "Custom")
  return string.format("%s %d-player tactical map (%s).", kind, m.players or 2, m.name or "")
end

-- --- Preview, Filter & Selection -------------------------------------------------------------------

local function updateDifficultyText()
  if not s or not s.diffTextClip then
    return
  end
  local d = DIFFICULTIES[s.diffIndex] or DIFFICULTIES[2]
  widgets.setText(s.diffTextClip, widgets.str(d.key, d.fallback))
end

local function updatePreview(m)
  if not s then
    return
  end
  s.selectedMap = m
  if s.acceptBtn then
    s.acceptBtn.setEnabled(m ~= nil)
  end
  if not m then
    if s.previewClip and s.previewClip.alive then
      s.previewClip.image = "color:090405"
      s.previewClip.imageFits = true
    end
    if s.infoTitle then
      s.infoTitle.setText(widgets.str("GUI:NoMaps", "No maps in this category"))
    end
    if s.infoMeta then
      s.infoMeta.setText("")
    end
    for _, dl in ipairs(s.infoDesc or {}) do
      dl.setText("")
    end
    return
  end

  if s.previewClip and s.previewClip.alive then
    if m.preview and m.preview ~= "" then
      s.previewClip.image = "file:" .. m.preview
      s.previewClip.imageFits = true
    else
      s.previewClip.image = "color:090405"
      s.previewClip.imageFits = true
    end
  end
  if s.infoTitle then
    s.infoTitle.setText(m.title or m.name or "")
  end
  if s.infoMeta then
    local kind = m.official and widgets.str("GUI:Official", "Official") or widgets.str("GUI:Custom", "Custom")
    s.infoMeta.setText(string.format("%s: %d  |  %s", widgets.str("$Players", "Max Players"), m.players or 2, kind))
  end
  local lines = wrapLines(mapDescriptionText(m), 38, #(s.infoDesc or {}))
  for idx, dl in ipairs(s.infoDesc or {}) do
    dl.setText(lines[idx] or "")
  end
end

local function populateList()
  if not s or not s.mapList then
    return
  end
  local th = widgets.theme()
  s.filteredMaps = {}
  for _, m in ipairs(s.allMaps) do
    if s.filterMode == "all"
       or (s.filterMode == "official" and m.official)
       or (s.filterMode == "custom" and not m.official) then
      s.filteredMaps[#s.filteredMaps + 1] = m
    end
  end

  for _, fb in ipairs(s.filterTabs or {}) do
    fb.setActive(fb.id == s.filterMode)
  end

  local rows = {}
  local selIdx = (#s.filteredMaps > 0) and 1 or nil
  local targetKey = s.selectedMap and string.lower(s.selectedMap.file or "") or s.initialMapKey
  for i, m in ipairs(s.filteredMaps) do
    local tag = m.official and widgets.str("GUI:Official", "Official") or widgets.str("GUI:Custom", "Custom")
    local pBadge = string.format("[%dP]", m.players or 2)
    rows[i] = {
      label = string.format("%s  %s", pBadge, m.title or m.name or ""),
      cols = { pBadge, m.title or m.name or "", tag },
      colColors = { th.gold, nil, m.official and th.textDim or th.accentBright },
      map = m,
    }
    if targetKey and (string.lower(m.file or "") == targetKey or string.lower(m.name or "") == targetKey) then
      selIdx = i
    end
  end

  s.mapList:setItems(rows, selIdx)
  updatePreview(selIdx and s.filteredMaps[selIdx] or nil)
end

function custommap.accept()
  if not s or not s.selectedMap then
    return false
  end
  local diff = DIFFICULTIES[s.diffIndex] and DIFFICULTIES[s.diffIndex].value or "medium"
  return shell.go("skirmish", {
    selectedMap = s.selectedMap.file,
    difficulty = diff,
  })
end

-- --- Screen lifecycle ------------------------------------------------------------------------------

function custommap.onShow(screen, args)
  local maps = (game.maps and game.maps()) or {}
  local customCount = 0
  for _, m in ipairs(maps) do
    if not m.official then
      customCount = customCount + 1
    end
  end

  s = {
    screen = screen,
    allMaps = maps,
    filteredMaps = {},
    filterMode = "all",
    diffIndex = 2, -- Medium default
    selectedMap = nil,
    initialMapKey = (type(args) == "table" and args.selectedMap) and string.lower(tostring(args.selectedMap)) or nil,
    filterTabs = {},
    infoDesc = {},
  }

  -- Settle root `loadcustommap` timeline at f9 (Lua frame 10, alpha = 1)
  screen:gotoAndStop(10)
  hideZombies(screen)
  shell.title(screen)

  local rootPanel = screen:child("CustomMap") or screen
  hideClip(rootPanel:child("Difficulty"))

  -- Settle & localize `CustomeMapTitle.<d1>.Header`
  local titleAnim = rootPanel:child("CustomeMapTitle")
  if titleAnim then
    titleAnim:gotoAndStop(6)
    local hdr = findDescendant(titleAnim, "Header", 3)
    if hdr then
      widgets.setText(hdr, widgets.str("$CustomMapTitle", "Custom Maps"))
    end
  end

  local contents = rootPanel:child("Contents")
  if contents then
    -- Left panel: MapList + Header + All / Official / Custom filter tabs
    local listWrap = childAtDepth(contents, 25)
    if listWrap then
      local listTitle = childAtDepth(listWrap, 6)
      if listTitle then
        widgets.setText(listTitle, widgets.str("$CustomMapListboxTitle", "Select Map"))
      end
      local mapListClip = listWrap:child("MapList")
      if mapListClip then
        s.mapList = widgets.listbox(nil, {
          rect = gadgetRectIn(mapListClip, listWrap, 447.5, 252),
          rowHeight = 24,
          fontSize = 13,
          columns = {
            { width = 54, left = 2 },
            { width = 304, left = 2 },
            { width = 66, left = 2 },
          },
          onSelect = function(_, row)
            if row and row.map then
              updatePreview(row.map)
            end
          end,
          onDoubleClick = function(_, row)
            if row and row.map then
              s.selectedMap = row.map
              custommap.accept()
            end
          end,
        })
      end
    end

    -- Build Official / Custom / All filter toggle tabs directly beneath MapList (stage x=118.6, y=538)
    local th = widgets.theme()
    local cx0, cy0 = widgets.toStage(contents, 0, 0)
    local filterBar = widgets.container(contents, "custommap_filters", 118.6 - cx0, 538 - cy0)
    if filterBar then
      local officialCount = #maps - customCount
      local tabSpecs = {
        { id = "all",      text = string.format("%s (%d)", widgets.str("GUI:All", "All"), #maps) },
        { id = "official", text = string.format("%s (%d)", widgets.str("GUI:Official", "Official"), officialCount) },
        { id = "custom",   text = string.format("%s (%d)", widgets.str("GUI:Custom", "Custom"), customCount) },
      }
      local tabW, tabH, gap = 145, 26, 6
      for idx, ts in ipairs(tabSpecs) do
        local tx = (idx - 1) * (tabW + gap)
        local tRoot = widgets.container(filterBar, "ftab_" .. ts.id, tx, 0, 10 + idx)
        local tBg = widgets.rect(tRoot, 0, 0, tabW, tabH, th.bgAlt, 0.94, 1)
        local tLbl = widgets.label(tRoot, ts.text, 10, 5, { size = 12, color = th.text, depth = 2 })
        local tHit = widgets.rect(tRoot, 0, 0, tabW, tabH, 0x000000, 0.001, 4)
        local active = (ts.id == s.filterMode)
        local over = false
        local function renderTab()
          if not tRoot.alive then
            return
          end
          tRoot:clearLines()
          local col = active and th.bgSelected or (over and th.bgHover or th.bgAlt)
          tBg.image = string.format("color:%06x", col)
          tBg.imageFits = true
          widgets.drawBorder(tRoot, 0, 0, tabW, tabH, active and th.borderFocus or (over and th.accentBright or th.border), 1.2)
          tLbl.setColor((active or over) and th.textBright or th.text)
        end
        if tHit then
          tHit:on("enter", function()
            over = true
            widgets.playSound("Gui_ShellButtonHover", "GuiShellButtonHover")
            renderTab()
          end)
          tHit:on("leave", function()
            over = false
            renderTab()
          end)
          tHit:on("click", function()
            widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
            custommap.setFilter(ts.id)
          end)
        end
        renderTab()
        s.filterTabs[idx] = {
          id = ts.id,
          setActive = function(on)
            active = on
            renderTab()
          end,
        }
      end
    end

    -- Right panel: settle preview brackets (`Contents.<d3>` stops at f7 -> Lua frame 8)
    local previewAnim = childAtDepth(contents, 3)
    if previewAnim then
      previewAnim:gotoAndStop(8)
      for _, d in ipairs({ 1, 5, 9, 13 }) do
        local bracket = childAtDepth(previewAnim, d)
        if bracket and (bracket.frames or 1) >= 45 then
          bracket:gotoAndStop(45)
        end
      end
      s.previewClip = findDescendant(previewAnim, "CurrentMap", 4)
    end

    -- Metadata & description labels positioned cleanly above & below `CurrentMap` (stage 678..836, 310..468)
    local infoRoot = widgets.container(contents, "custommap_details", 622 - cx0, 250 - cy0)
    if infoRoot then
      s.infoTitle = widgets.label(infoRoot, "", 0, 0, { size = 15, color = th.gold, maxChars = 36 })
      s.infoMeta = widgets.label(infoRoot, "", 0, 22, { size = 13, color = th.textBright })
      for ln = 1, 5 do
        s.infoDesc[ln] = widgets.label(infoRoot, "", 0, 228 + (ln - 1) * 19, {
          size = 12,
          color = th.text,
        })
      end
    end
  end

  -- Bottom navigation bar (`NavBarAnim` stops at f5 -> Lua frame 6 where d=1 is renamed `Difficulty`)
  local navAnim = rootPanel:child("NavBarAnim")
  if navAnim then
    navAnim:gotoAndStop(6)
    local navBar = navAnim:child("NavBar") or navAnim:child("Difficulty") or childAtDepth(navAnim, 1)
    if navBar then
      local spinner = childAtDepth(navBar, 1)
      if spinner then
        spinner:gotoAndStop(1)
        s.diffTextClip = spinner:child("Text")
        local arrowL = spinner:child("DifficultyArrow_L")
        local arrowR = spinner:child("DifficultyArrow_R")
        if arrowL then
          widgets.button(arrowL, "", function()
            s.diffIndex = ((s.diffIndex - 2) % #DIFFICULTIES) + 1
            updateDifficultyText()
          end, { isKick = true })
        end
        if arrowR then
          widgets.button(arrowR, "", function()
            s.diffIndex = (s.diffIndex % #DIFFICULTIES) + 1
            updateDifficultyText()
          end, { isKick = true })
        end
        updateDifficultyText()
      end

      s.backBtn = widgets.button(navBar:child("Back"), "$Back", function()
        shell.back("main")
      end)
      s.acceptBtn = widgets.button(navBar:child("StartGame"), widgets.str("$Select", "Select"), function()
        custommap.accept()
      end)
    end
  end

  populateList()
end

function custommap.onHide()
  widgets.resetScreenState("loadcustommap")
  s = nil
end

function custommap.onKey(screen, key, down, repeated, shift, caps)
  if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
    return true
  end
  if not down then
    return false
  end
  if key == "ESC" or key == "ESCAPE" then
    shell.back("main")
    return true
  elseif key == "ENTER" or key == "RETURN" or key == "NUMPADENTER" then
    if s and s.selectedMap then
      custommap.accept()
      return true
    end
  end
  return false
end

-- --- Test & external helpers -----------------------------------------------------------------------

function custommap.setFilter(mode)
  if not s then
    return false
  end
  local m = string.lower(tostring(mode or "all"))
  if m ~= "all" and m ~= "official" and m ~= "custom" then
    return false
  end
  s.filterMode = m
  populateList()
  return true
end

function custommap.setMapIndex(index)
  if not s or not s.filteredMaps[index] then
    return false
  end
  if s.mapList then
    s.mapList:select(index)
  end
  updatePreview(s.filteredMaps[index])
  return true
end

function custommap.maps()
  return (s and s.filteredMaps) or (game.maps and game.maps()) or {}
end

function custommap.ui()
  if not s then
    return nil
  end
  return {
    filter = s.filterMode,
    mapList = s.mapList,
    preview = s.previewClip,
    selectedMap = s.selectedMap,
    back = s.backBtn,
    accept = s.acceptBtn,
  }
end

return custommap
