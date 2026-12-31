-- shell/scenariomap.lua -- CustomSageEngine: Uprising Commander's Challenge 50-Mission World Map (fes_m_scenarioMap),
-- controller of "fes_m_scenariomap".
--
-- Screen structure & behaviour (matching fes_m_scenarioMap + mouse_scenarioComponents):
--   - ScreenTitleBarSymbol ($APT:SCENARIO_MAP_HEADER)
--   - 50 interactive globe markers ("marker_1" .. "marker_50" -> "Scenario_01" .. "Scenario_50"):
--       * "_hide"              : unrevealed branch challenge
--       * "_locked"            : revealed neighbor of an unlocked/completed challenge (padlock)
--       * "_unlocked"          : available challenge (inner "icon": "_mainline" / "_sideline" / "*over")
--       * "_completed"         : completed challenge (inner "icon": "_mainline" / "_sideline" / "*over")
--       * "_completedunderpar" : completed at or under Par Time (gold star + inner "icon")
--   - Targeting reticle ("cursor": "_zoom", "crosshairh", "crosshairv") & floating short-title callout ("texttip")
--   - Bottom detail bar ("lowerpanel": "_scenario"): selected challenge title, best time, par time, unlockable unit
--     name & icon ("uniticon.renderimage")
--   - Top progress bar ("progressinfo"): completion %, total best time, emergency fund ($XX,XXX), progress bar fill
--   - Modal Help & Legend overlay ("helplayer" -> "helpmc.dialog": "listbox", "scrollbar", legend icons, "btnClose")
--   - Bottom buttons: "btnBack" ($MAIN_MENU), "btnHelp" ($HELP), "btnUnlocks" ($UNLOCKS), "btnContinue" ($CONTINUE)
--
-- For scripts (tests): scenariomap.state(), scenariomap.ui(), scenariomap.selectMarker(n),
-- scenariomap.openHelp(), scenariomap.closeHelp(), scenariomap.unlocks(), scenariomap.continueToSetup(),
-- scenariomap.back().

local ui = require("ui")
local button = require("cafe.button")
local listbox = require("cafe.listbox")
local scrollbar = require("cafe.scrollbar")

local scenariomap = {}

local HELP_WIDTH, HELP_LEFT, HELP_RIGHT = 594, 4, 52
local HELP_RENDER_WIDTH, HELP_RENDER_HEIGHT = 662, 332
local HELP_ENTRIES, HELP_ENTRY_HEIGHT, HELP_FONT = 15, 22, 16

local s = nil

local function fetchText(key)
  local clean = tostring(key or ""):gsub("^%$", "")
  return ui.string(clean) or ui.string("APT:" .. clean) or clean
end

local function trimLeadingSpace(str)
  local out = tostring(str or ""):gsub("^%s+", "")
  while out:sub(1, 3) == "\227\128\128" do
    out = out:sub(4):gsub("^%s+", "")
  end
  return out
end

local function utf8Chars(str)
  local out = {}
  local i, len = 1, #(str or "")
  while i <= len do
    local b = str:byte(i)
    local step = (b >= 0xF0 and 4) or (b >= 0xE0 and 3) or (b >= 0xC0 and 2) or 1
    out[#out + 1] = { ch = str:sub(i, i + step - 1), cjk = (step >= 3) }
    i = i + step
  end
  return out
end

local function estimateWidth(str, fontSize)
  local w = 0
  for _, c in ipairs(utf8Chars(str)) do
    if c.cjk then
      w = w + fontSize * 1.02
    elseif c.ch == ":" or c.ch == "," or c.ch == "." or c.ch == " " then
      w = w + fontSize * 0.34
    else
      w = w + fontSize * 0.58
    end
  end
  return w
end

local function wrapLines(rawText, availPx, fontSize)
  local lines = {}
  local text = tostring(rawText or ""):gsub("\r\n", "\n"):gsub("\r", "\n"):gsub("\226\136\153", "\194\183 ")
  local latinW = fontSize * 0.62
  local cjkW = fontSize * 1.015
  for rawPara in (text .. "\n"):gmatch("([^\n]*)\n") do
    local para = trimLeadingSpace(rawPara)
    if para:match("^%s*$") then
      if #lines > 0 then
        lines[#lines + 1] = " "
      end
    else
      local chars = utf8Chars(para)
      local cur, curW = "", 0
      local k = 1
      while k <= #chars do
        if chars[k].cjk then
          if cur ~= "" and curW + cjkW > availPx then
            lines[#lines + 1] = (cur:gsub("%s+$", ""))
            cur, curW = chars[k].ch, cjkW
          else
            cur = cur .. chars[k].ch
            curW = curW + cjkW
          end
          k = k + 1
        elseif chars[k].ch:match("%s") then
          while k <= #chars and not chars[k].cjk and chars[k].ch:match("%s") do
            k = k + 1
          end
          if cur ~= "" and curW + fontSize * 0.32 <= availPx then
            cur = cur .. " "
            curW = curW + fontSize * 0.32
          end
        else
          local word = {}
          while k <= #chars and not chars[k].cjk and not chars[k].ch:match("%s") do
            word[#word + 1] = chars[k].ch
            k = k + 1
          end
          local wStr = table.concat(word)
          local wPx = #word * latinW
          if cur ~= "" and curW + wPx > availPx then
            lines[#lines + 1] = (cur:gsub("%s+$", ""))
            cur, curW = wStr, wPx
          else
            cur = cur .. wStr
            curW = curW + wPx
          end
        end
      end
      if cur ~= "" then
        lines[#lines + 1] = (cur:gsub("%s+$", ""))
      end
    end
  end
  if #lines == 0 then
    lines[1] = " "
  end
  return lines
end

local function formatMoney(amount)
  local n = math.max(0, math.floor(tonumber(amount) or 0))
  local str = tostring(n)
  while true do
    local k
    str, k = str:gsub("^(-?%d+)(%d%d%d)", "%1,%2")
    if k == 0 then
      break
    end
  end
  return "$" .. str
end

local function setDualText(holder, str, rightEdgeX, fontSize)
  if not holder or not holder.alive then
    return
  end
  local plain = tostring(str or "")
  local drop = holder:child("droptext")
  local top = holder:child("toptext")
  if drop and drop.kind == "text" then
    drop.text = plain
  end
  if top and top.kind == "text" then
    top.text = plain .. "&Outline"
  end
  if rightEdgeX then
    local w = estimateWidth(plain, fontSize or 22)
    holder.x = rightEdgeX - w
  end
end

local function parseNumber(nOrUiName)
  if type(nOrUiName) == "number" then
    return math.floor(nOrUiName)
  end
  local m = tostring(nOrUiName or ""):match("(%d+)$")
  return m and tonumber(m) or nil
end

local function applyMarkerVisual(num)
  if not s then
    return
  end
  local m = s.markers[num]
  local sc = s.byNumber[num]
  local rec = s.recByNumber[num]
  if not m or not m.alive or not sc or not rec then
    return
  end
  local active = (s.selectedNumber == num) or (s.hoverNumber == num)
  local innerLabel = sc.isCriticalPath and (active and "_mainlineover" or "_mainline")
                     or (active and "_sidelineover" or "_sideline")

  if rec.completed then
    m.visible = true
    m:gotoAndStop(rec.underPar and "_completedunderpar" or "_completed")
    local icon = m:child("icon")
    if icon and icon.gotoAndStop then
      icon:gotoAndStop(innerLabel)
    end
  elseif rec.unlocked then
    m.visible = true
    m:gotoAndStop("_unlocked")
    local icon = m:child("icon")
    if icon and icon.gotoAndStop then
      icon:gotoAndStop(innerLabel)
    end
  elseif rec.revealed then
    m.visible = true
    m:gotoAndStop("_locked")
  else
    m:gotoAndStop("_hide")
    m.visible = false
  end
end

local function refreshAllMarkers()
  if not s then
    return
  end
  for num = 1, 50 do
    applyMarkerVisual(num)
  end
end

local function initStaticLabels()
  if not s then
    return
  end
  if s.progressinfo and s.progressinfo.alive then
    for _, child in ipairs(s.progressinfo:children()) do
      if child.kind == "movieclip" and (not child.name or child.name == "") then
        if child.depth == 2 then
          setDualText(child, fetchText("APT:SCENARIO_MAP_TOTAL_TIME"))
        elseif child.depth == 5 then
          setDualText(child, fetchText("APT:SCENARIO_MAP_TOTAL_MONEY"))
        end
      end
    end
  end
  local scenClip = s.lowerpanel and s.lowerpanel:child("scenario")
  if scenClip and scenClip.alive then
    for _, child in ipairs(scenClip:children()) do
      if child.kind == "movieclip" and (not child.name or child.name == "") then
        if child.depth == 4 then
          setDualText(child, fetchText("APT:SCENARIO_MAP_RECORD_TIME"))
        elseif child.depth == 1 then
          setDualText(child, fetchText("APT:SCENARIO_MAP_PAR_TIME"))
        elseif child.depth == 16 then
          setDualText(child, fetchText("APT:SCENARIO_MAP_UNIT_UNLOCK"), 588, 22)
        end
      end
    end
  end
end

local function updateProgressBar()
  if not s or not s.progressinfo or not s.progressinfo.alive then
    return
  end
  local st = s.progress
  for _, eff in ipairs({ "pct_effect", "money_effect", "time_effect" }) do
    local e = s.progressinfo:child(eff)
    if e then
      e.visible = false
    end
  end
  setDualText(s.progressinfo:child("pct"), string.format("%d%%", tonumber(st.completionPercent) or 0), 438, 25)
  setDualText(s.progressinfo:child("time"), tostring(st.totalBestTimeFormatted or "00:00:00"), 658, 25)
  setDualText(s.progressinfo:child("money"), formatMoney(st.emergencyFund or 0), 982, 25)

  local bar = s.progressinfo:child("progressbar")
  if bar then
    local bg = bar:child("bg")
    local fg = bar:child("fg")
    if fg then
      local ratio = 0
      local total = math.max(1, tonumber(st.totalScenarios) or 50)
      ratio = math.max(0, math.min(1, (tonumber(st.completedCount) or 0) / total))
      fg.visible = ratio > 0
      fg.scaleX = ((bg and bg.scaleX) or 1) * ratio
    end
  end
end

local function updateSelectionPanel(animateCursor)
  if not s then
    return
  end
  local num = s.selectedNumber
  local marker = s.markers[num]
  local sc = s.byNumber[num]
  local rec = s.recByNumber[num]
  if not marker or not sc or not rec then
    return
  end

  if s.cursor and s.cursor.alive then
    s.cursor.visible = true
    s.cursor.x, s.cursor.y = marker.x, marker.y
    if animateCursor then
      s.cursor:gotoAndPlay("_zoom")
    end
  end
  if s.crosshairh and s.crosshairh.alive then
    s.crosshairh.y = marker.y
  end
  if s.crosshairv and s.crosshairv.alive then
    s.crosshairv.x = marker.x
  end

  if s.texttip and s.texttip.alive then
    s.texttip.visible = true
    s.texttip.x, s.texttip.y = marker.x, marker.y
    local left = s.texttip:child("left")
    local right = s.texttip:child("right")
    local label = (rec.unlocked or rec.completed) and (sc.shortTitle or sc.title) or fetchText("APT:LOCKED")
    local showRight = (marker.x < 940)
    if right then
      right.visible = showRight
      if showRight then
        setDualText(right, label)
      end
    end
    if left then
      left.visible = not showRight
      if not showRight then
        setDualText(left, label, -28, 22)
      end
    end
  end

  if s.lowerpanel and s.lowerpanel.alive then
    s.lowerpanel:gotoAndStop("_scenario")
    initStaticLabels()
    local ti = s.lowerpanel:child("textinfo")
    if ti then
      ti.visible = false
    end
    local scenClip = s.lowerpanel:child("scenario")
    if scenClip then
      scenClip.visible = true
      local unlocked = (rec.unlocked or rec.completed)
      local titleStr = unlocked and (sc.title or sc.shortTitle) or fetchText("APT:LOCKED")
      local bestStr = rec.completed and (rec.bestTimeFormatted or sc.parTimeFormatted) or fetchText("APT:SCENARIO_NONE")
      local parStr = unlocked and (sc.parTimeFormatted or "00:00") or "--:--"
      local unitStr = unlocked and (sc.unitUnlockTitle or "") or fetchText("APT:LOCKED")

      setDualText(scenClip:child("name"), titleStr)
      setDualText(scenClip:child("bestTime"), bestStr)
      setDualText(scenClip:child("parTime"), parStr)
      setDualText(scenClip:child("unitName"), unitStr, 590, 22)

      local ri = scenClip:find("uniticon.renderimage")
      if ri then
        ri.imageFits = true
        if unlocked and sc.unitUnlockImage and sc.unitUnlockImage ~= "" then
          ri.visible = true
          ri.image = sc.unitUnlockImage
          ri.color = rec.completed and 0xFFFFFF or 0x666666
          ri.alpha = rec.completed and 1.0 or 0.72
        else
          ri.image = nil
          ri.visible = false
        end
      end
    end
  end

  if s.buttons.continueBtn then
    s.buttons.continueBtn:enable((rec.unlocked or rec.completed) == true)
  end
end

function scenariomap.selectMarker(numOrUiName)
  if not s then
    return false
  end
  local num = parseNumber(numOrUiName)
  if not num or not s.byNumber[num] or not s.recByNumber[num] then
    return false
  end
  local rec = s.recByNumber[num]
  if not (rec.unlocked or rec.completed or rec.revealed) then
    return false
  end
  local prev = s.selectedNumber
  s.selectedNumber = num
  s.selectedUiName = s.byNumber[num].uiName
  if prev and prev ~= num then
    applyMarkerVisual(prev)
  end
  applyMarkerVisual(num)
  updateSelectionPanel(prev ~= num)
  if (rec.unlocked or rec.completed) and game.selectScenario then
    game.selectScenario(s.selectedUiName)
  end
  return true
end

function scenariomap.openHelp()
  if not s or not s.helplayer or not s.helplayer.alive then
    return false
  end
  s.helpOpen = true
  s.helplayer.visible = true
  s.helplayer:gotoAndStop("_show")
  return true
end

function scenariomap.closeHelp()
  if not s or not s.helpOpen then
    return false
  end
  s.helpOpen = false
  if s.helplayer and s.helplayer.alive then
    s.helplayer:gotoAndStop("_hide")
    s.helplayer.visible = false
  end
  return true
end

function scenariomap.back()
  if s and s.helpOpen then
    return scenariomap.closeHelp()
  end
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  return shell.go("main")
end

function scenariomap.unlocks()
  if not s or s.helpOpen then
    return false
  end
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  return shell.go("scenariounlocks", {
    mode = "default",
    faction = (s.progress and s.progress.preferredFaction) or "Soviet",
    from = "scenariomap",
  })
end

function scenariomap.continueToSetup()
  if not s or s.helpOpen then
    return false
  end
  local rec = s.recByNumber[s.selectedNumber]
  local sc = s.byNumber[s.selectedNumber]
  if not sc or not rec or not (rec.unlocked or rec.completed) then
    return false
  end
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  if game.selectScenario then
    game.selectScenario(sc.uiName)
  end
  return shell.go("scenariosetup", {
    scenario = sc.uiName,
    from = "scenariomap",
  })
end

local function setupHelpDialog(screen)
  local helplayer = screen:child("helplayer")
  if not helplayer then
    return nil
  end
  local dialog = helplayer:find("helpmc.dialog")
  if dialog then
    local listClip = dialog:child("listbox")
    local barClip = dialog:child("scrollbar")
    local bar = scrollbar.new(barClip)
    s.helpList = listClip and listbox.new(listClip, {
      columns = { { width = HELP_WIDTH, left = HELP_LEFT, right = HELP_RIGHT, fontSize = HELP_FONT } },
      width = HELP_RENDER_WIDTH,
      height = HELP_RENDER_HEIGHT,
      entryHeight = HELP_ENTRY_HEIGHT,
      entries = HELP_ENTRIES,
      padding = 0,
      margin = 3,
      background = true,
      alwaysShowScrollbar = true,
      highlights = false,
      selectable = false,
      scrollbar = bar,
    })
    if s.helpList then
      if bar then
        bar.clip.x = listClip.x + s.helpList.width - bar:width()
        bar.clip.y = listClip.y
        bar:setSize(s.helpList.height)
      end
      local lines = {}
      for _, key in ipairs({ "APT:WORLDMAP_HELP_TEXT_01", "APT:WORLDMAP_HELP_TEXT_02" }) do
        local raw = ui.string(key)
        if raw and raw ~= "" then
          if #lines > 0 then
            lines[#lines + 1] = " "
          end
          for _, ln in ipairs(wrapLines(raw, HELP_WIDTH, HELP_FONT)) do
            lines[#lines + 1] = ln
          end
        end
      end
      if #lines == 0 then
        lines = wrapLines(fetchText("WORLDMAP_HELP_TEXT_01"), HELP_WIDTH, HELP_FONT)
      end
      s.helpList:setColumn(1, lines)
      s.helpList:refresh()
    end

    -- Populate legend item labels & icon states from construct params (m_type: NEW_MAIN, NEW_SIDE, STAR_PLAIN, STAR_PAR)
    local legendDefaults = { "NEW_MAIN", "NEW_SIDE", "STAR_PLAIN", "STAR_PAR" }
    local legIdx = 0
    for _, child in ipairs(dialog:children()) do
      if child.kind == "movieclip" and child:child("tf") and child:child("symbol") then
        legIdx = legIdx + 1
        local p = child:params() or {}
        local mType = p.m_type or legendDefaults[legIdx] or "NEW_MAIN"
        local lblKey = "APT:WORLDMAP_LEGEND_" .. tostring(mType)
        local tf = child:child("tf")
        if tf and tf.kind == "text" then
          local txt = ui.string(lblKey) or fetchText(lblKey)
          tf.text = txt .. "&Outline"
        end
        local sym = child:child("symbol")
        if sym and sym.gotoAndStop then
          sym:gotoAndStop("_frame_" .. tostring(mType))
        end
      end
    end

    s.buttons.helpClose = button.make(dialog:child("btnClose"), "$APT:CLOSE", scenariomap.closeHelp)
  end
  local bgBlocker = helplayer:find("helpmc.blocker")
  if bgBlocker then
    bgBlocker:on("press", function() end)
  end
  helplayer:gotoAndStop("_hide")
  helplayer.visible = false
  return helplayer
end

function scenariomap.onShow(screen, args)
  args = args or {}
  local shell = require("shell.shell")
  shell.title(screen)

  local blocker = screen:child("blocker")
  if blocker then
    blocker.visible = false
    blocker.enabled = false
  end

  local catalog = (game.scenarioCatalog and game.scenarioCatalog()) or { scenarios = {}, units = {} }
  local progress = (game.scenarioState and game.scenarioState()) or { records = {} }

  s = {
    screen = screen,
    catalog = catalog,
    progress = progress,
    byNumber = {},
    recByNumber = {},
    markers = {},
    selectedNumber = 1,
    selectedUiName = "Scenario_01",
    hoverNumber = nil,
    lastClickNumber = nil,
    lastClickMs = 0,
    elapsedMs = 0,
    helpOpen = false,
    cursor = screen:child("cursor"),
    crosshairh = screen:child("crosshairh"),
    crosshairv = screen:child("crosshairv"),
    texttip = screen:child("texttip"),
    lowerpanel = screen:child("lowerpanel"),
    progressinfo = screen:child("progressinfo"),
    buttons = {},
  }

  for _, sc in ipairs(catalog.scenarios or {}) do
    s.byNumber[sc.number] = sc
  end
  for _, rec in ipairs(progress.records or {}) do
    local num = parseNumber(rec.uiName)
    if num then
      s.recByNumber[num] = rec
    end
  end

  for num = 1, 50 do
    local m = screen:child("marker_" .. tostring(num))
    if m then
      s.markers[num] = m
      local hit = m:child("hitregion") or m
      hit:on("enter", function()
        if not s or s.helpOpen then
          return
        end
        s.hoverNumber = num
        applyMarkerVisual(num)
      end)
      hit:on("leave", function()
        if not s then
          return
        end
        if s.hoverNumber == num then
          s.hoverNumber = nil
          applyMarkerVisual(num)
        end
      end)
      hit:on("press", function()
        if not s or s.helpOpen then
          return
        end
        local rec = s.recByNumber[num]
        if not rec or not (rec.unlocked or rec.completed or rec.revealed) then
          return
        end
        ui.sound("GuiShellMinorSelection")
        local isDouble = (s.selectedNumber == num and s.lastClickNumber == num and (s.elapsedMs - s.lastClickMs) <= 400)
        s.lastClickNumber = num
        s.lastClickMs = s.elapsedMs
        scenariomap.selectMarker(num)
        if isDouble and (rec.unlocked or rec.completed) then
          scenariomap.continueToSetup()
        end
      end)
    end
  end

  s.buttons.back = button.make(screen:child("btnBack"), "$MAIN_MENU", scenariomap.back)
  s.buttons.help = button.make(screen:child("btnHelp"), "$HELP", scenariomap.openHelp)
  s.buttons.unlocks = button.make(screen:child("btnUnlocks"), "$UNLOCKS", scenariomap.unlocks)
  s.buttons.continueBtn = button.make(screen:child("btnContinue"), "$CONTINUE", scenariomap.continueToSetup)
  s.helplayer = setupHelpDialog(screen)

  initStaticLabels()
  refreshAllMarkers()
  updateProgressBar()

  local wantNum = parseNumber(args.scenario or progress.selectedUiName or "Scenario_01") or 1
  if not s.recByNumber[wantNum] or not (s.recByNumber[wantNum].unlocked or s.recByNumber[wantNum].completed) then
    wantNum = 1
  end
  scenariomap.selectMarker(wantNum)
  if s.cursor and s.cursor.alive then
    s.cursor:gotoAndPlay("_zoom")
  end

  if game.markScenarioMilestone and not progress.introSeen then
    game.markScenarioMilestone("intro")
  end
  game.music("ChallengeMapTrack")
end

function scenariomap.onUpdate(screen, ms)
  if s then
    s.elapsedMs = s.elapsedMs + (tonumber(ms) or 0)
  end
end

function scenariomap.onKey(screen, key, down, repeated)
  if key == "ESC" then
    if down and not repeated then
      ui.sound("Gui_GlobalShell_BackButton")
      if s and s.helpOpen then
        scenariomap.closeHelp()
      else
        scenariomap.back()
      end
    end
    return true
  elseif key == "ENTER" or key == "NUMPADENTER" then
    if down and not repeated then
      if s and s.helpOpen then
        scenariomap.closeHelp()
      else
        scenariomap.continueToSetup()
      end
    end
    return true
  end
  return false
end

function scenariomap.onHide(screen)
  s = nil
end

function scenariomap.state()
  if not s then
    return nil
  end
  local sc = s.byNumber[s.selectedNumber]
  local rec = s.recByNumber[s.selectedNumber]
  local unlockedCount, completedCount, revealedCount = 0, 0, 0
  for num = 1, 50 do
    local r = s.recByNumber[num]
    if r then
      if r.unlocked then
        unlockedCount = unlockedCount + 1
      end
      if r.completed then
        completedCount = completedCount + 1
      end
      if r.revealed then
        revealedCount = revealedCount + 1
      end
    end
  end
  return {
    selectedNumber = s.selectedNumber,
    selectedUiName = s.selectedUiName,
    selectedTitle = sc and sc.title or nil,
    selectedShortTitle = sc and sc.shortTitle or nil,
    selectedParTime = sc and sc.parTimeFormatted or nil,
    selectedBestTime = rec and rec.bestTimeFormatted or nil,
    selectedUnitTitle = sc and sc.unitUnlockTitle or nil,
    selectedUnlocked = rec and (rec.unlocked or rec.completed) or false,
    selectedCompleted = rec and rec.completed or false,
    selectedUnderPar = rec and rec.underPar or false,
    unlockedCount = unlockedCount,
    completedCount = completedCount,
    revealedCount = revealedCount,
    completionPercent = s.progress and s.progress.completionPercent or 0,
    totalBestTime = s.progress and s.progress.totalBestTimeFormatted or "00:00:00",
    emergencyFund = s.progress and s.progress.emergencyFund or 0,
    helpOpen = s.helpOpen,
  }
end

function scenariomap.ui()
  return s and {
    screen = s.screen,
    markers = s.markers,
    cursor = s.cursor,
    texttip = s.texttip,
    lowerpanel = s.lowerpanel,
    progressinfo = s.progressinfo,
    helplayer = s.helplayer,
    helpList = s.helpList,
    back = s.buttons.back,
    help = s.buttons.help,
    unlocks = s.buttons.unlocks,
    continueBtn = s.buttons.continueBtn,
    helpClose = s.buttons.helpClose,
  }
end

return scenariomap
