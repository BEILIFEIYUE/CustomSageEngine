-- cnc3/widgets.lua -- Shared C&C3: Tiberium Wars & Kane's Wrath APT UI widget toolkit.
--
-- Handles ButtonClass (including stopping 2-frame looping Bttn1Label text wrappers), localized CSF lookup across
-- APT/GUI/CONTROLBAR/NAME/IDB/Map categories, and interactive GameWindowGadgets controls (ComboBox, ImageComboBox,
-- ListBox, HorzSlider, CheckBox, TextEntry) rendered in unscaled 1024x768 parent coordinates with top-layer dropdowns.

local ui = require("ui")

local widgets = {}

local THEMES = {
  kw = {
    accent = 0xED030E,
    accentBright = 0xFF3B30,
    gold = 0xFFCC00,
    text = 0xEADCDC,
    textBright = 0xFFFFFF,
    textDim = 0x8A7676,
    bg = 0x130607,
    bgAlt = 0x1D0A0C,
    bgHover = 0x4A0E13,
    bgSelected = 0x7A1219,
    border = 0x9E1C24,
    borderDim = 0x4F1216,
    borderFocus = 0xFF453A,
    popupBg = 0x100405,
    track = 0x260C0E,
  },
  cc3 = {
    accent = 0x01E3E7,
    accentBright = 0x66FFFF,
    gold = 0xFFCC00,
    text = 0xD4EFEF,
    textBright = 0xFFFFFF,
    textDim = 0x6F8E8E,
    bg = 0x071316,
    bgAlt = 0x0C1D22,
    bgHover = 0x123842,
    bgSelected = 0x185260,
    border = 0x1E7A8C,
    borderDim = 0x103E47,
    borderFocus = 0x01E3E7,
    popupBg = 0x050F12,
    track = 0x0B2026,
  },
}

local FACTION_INFO = {
  GDI          = { tag = "GDI",  color = 0xE5B53A, kwIcon = "GDI",          cc3Icon = "GDI",   logo = "MG_HUDLogo_LG_GDI.tga" },
  SteelTalons  = { tag = "ST",   color = 0xD49B2A, kwIcon = "SteelTalons",  cc3Icon = "GDI",   logo = "MG_HUDLogo_LG_SteelTalon.tga" },
  ZOCOM        = { tag = "ZOC",  color = 0xF0C850, kwIcon = "ZTroopers",    cc3Icon = "GDI",   logo = "MG_HUDLogo_LG_ZOCOM.tga" },
  NOD          = { tag = "NOD",  color = 0xE01B22, kwIcon = "Nod",          cc3Icon = "NOD",   logo = "MG_HUDLogo_LG_NOD.tga" },
  Nod          = { tag = "NOD",  color = 0xE01B22, kwIcon = "Nod",          cc3Icon = "NOD",   logo = "MG_HUDLogo_LG_NOD.tga" },
  BlackHand    = { tag = "BH",   color = 0xB8141A, kwIcon = "Blackhand",    cc3Icon = "NOD",   logo = "MG_HUDLogo_LG_BlackHand.tga" },
  MarkedOfKane = { tag = "MoK",  color = 0xFF3344, kwIcon = "Markofkane",   cc3Icon = "NOD",   logo = "MG_HUDLogo_LG_MarkedOfKane.tga" },
  Alien        = { tag = "SCR",  color = 0x8C3AE8, kwIcon = "Alien",        cc3Icon = "Alien", logo = "MG_HUDLogo_LG_Scrin.tga" },
  Reaper17     = { tag = "R17",  color = 0xA64DFF, kwIcon = "Reaper-17",    cc3Icon = "Alien", logo = "MG_HUDLogo_LG_Reaper.tga" },
  Traveler59   = { tag = "T59",  color = 0x6742E8, kwIcon = "Traveler-59",  cc3Icon = "Alien", logo = "MG_HUDLogo_LG_Traveler.tga" },
  Random       = { tag = "?",    color = 0x90A4AE, kwIcon = nil,            cc3Icon = nil,     logo = nil },
  Observer     = { tag = "OBS",  color = 0x78909C, kwIcon = nil,            cc3Icon = nil,     logo = nil },
}

local depthCounters = {}     -- [parent.id] = nextDepth
local screenTextInputs = {}  -- [screenName] = { input1, input2, ... }
local activeDropdown = nil   -- currently opened combobox instance

function widgets.isKW()
  local sg = (game.sageGame and game.sageGame()) or (game.launch and game.launch().sageGame)
  return sg == "kw"
end

function widgets.isCC3()
  return not widgets.isKW()
end

function widgets.kwCampaignUiActive()
  if not widgets.isKW() then
    return false
  end
  local st = game.campaignState and game.campaignState() or nil
  return type(st) == "table" and st.uiActive == true
end

function widgets.theme()
  return widgets.isKW() and THEMES.kw or THEMES.cc3
end

function widgets.playSound(primary, fallback)
  if primary and ui.sound(primary) then
    return true
  end
  if fallback and ui.sound(fallback) then
    return true
  end
  if widgets.isCC3() or widgets.kwCampaignUiActive() then
    -- Retail CC3 0x0041ABC8 / KW 1.2 0x0041C2E0 + MiscAudio:TheMiscAudio maps $OverButton/$OutButton/$ClickButton
    -- to Gui_ShellMapMouseOver / Gui_ShellMapMouseOut / Gui_ShellMapSelect.
    local tag = string.lower(tostring(primary or fallback or ""))
    if tag:find("hover", 1, true) or tag:find("over", 1, true) then
      return ui.sound("Gui_ShellMapMouseOver") == true
    elseif tag:find("out", 1, true) then
      return ui.sound("Gui_ShellMapMouseOut") == true
    elseif tag:find("click", 1, true) or tag:find("select", 1, true) then
      return ui.sound("Gui_ShellMapSelect") == true
    end
  end
  return false
end

local STRING_CATEGORIES = {
  "APT", "GUI", "CONTROLBAR", "NAME", "INI", "DIALOGEVENT", "SCRIPT",
  "OBJECTIVES", "IDB", "MissionName", "MissionBriefing", "ToWName", "Map",
}

local FALLBACK_STRINGS = {
  Continue = "Continue",
  NewCampaign = "New Campaign",
  LoadCampaign = "Load Campaign",
  SelectMission = "Select Mission",
  Skirmish = "Skirmish",
  NewSkirmish = "New Skirmish",
  LoadSkirmish = "Load Skirmish",
  CustomMap = "Custom Map",
  Online = "Online",
  Network = "Network",
  Profiles = "Profiles",
  ProfileStats = "Career Stats",
  Replays = "Replays",
  IntelDatabase = "Intel Database",
  TransmissionLog = "Transmission Log",
  Credits = "Credits",
  Settings = "Settings",
  Options = "Options",
  Accept = "Accept",
  Cancel = "Cancel",
  Back = "Back",
  Reset = "Reset",
  Defaults = "Defaults",
  Delete = "Delete",
  Load = "Load",
  Save = "Save",
  Play = "Play",
  Start = "Start",
  Close = "Close",
  OK = "OK",
  Yes = "Yes",
  No = "No",
}

function widgets.str(key, fallback)
  if not key or key == "" then
    return fallback or ""
  end
  local clean = tostring(key):gsub("^%s+", ""):gsub("[%s\r\n]+$", "")
  if clean == "" then
    return fallback or ""
  end
  if clean:find(":", 1, true) then
    local k = clean:gsub("^%$", "")
    local got = ui.string(k)
    if got and got ~= "" then
      return (got:gsub("[\r\n]+$", ""))
    end
    local after = k:match(":(.+)$")
    if after then
      for _, cat in ipairs(STRING_CATEGORIES) do
        local v = ui.string(cat .. ":" .. after)
        if v and v ~= "" then
          return (v:gsub("[\r\n]+$", ""))
        end
      end
    end
    return fallback or after or clean
  end
  local bare = clean:gsub("^%$", "")
  for _, cat in ipairs(STRING_CATEGORIES) do
    local v = ui.string(cat .. ":" .. bare)
    if v and v ~= "" then
      return (v:gsub("[\r\n]+$", ""))
    end
  end
  if fallback ~= nil then
    return fallback
  end
  if FALLBACK_STRINGS[bare] then
    return FALLBACK_STRINGS[bare]
  end
  return (bare:gsub("(%l)(%u)", "%1 %2"))
end

function widgets.allocDepth(parent, base)
  local id = parent and parent.id or 0
  local cur = depthCounters[id]
  local start = base or 18000
  if not cur or cur < start then
    cur = start
  end
  depthCounters[id] = cur + 1
  return cur
end

function widgets.resetScreenState(screenName)
  if activeDropdown then
    activeDropdown:close(true)
  end
  if screenName then
    screenTextInputs[string.lower(screenName)] = nil
  end
end

-- Convert local (x, y) inside `clip` into root 1024x768 screen stage coordinates
function widgets.toStage(clip, lx, ly)
  local x, y = lx or 0, ly or 0
  local cur = clip
  while cur and cur.alive and cur.parent do
    local rot = (cur.rotation or 0) * math.pi / 180.0
    local sx, sy = cur.scaleX or 1, cur.scaleY or 1
    if math.abs(rot) > 1e-4 then
      local c, s = math.cos(rot), math.sin(rot)
      local nx = (x * sx) * c - (y * sy) * s
      local ny = (x * sx) * s + (y * sy) * c
      x, y = cur.x + nx, cur.y + ny
    else
      x = cur.x + x * sx
      y = cur.y + y * sy
    end
    cur = cur.parent
  end
  return x, y, cur
end

-- Convert window mouse pixel (mx, my) into a `scale=(1,1)` clip's local coordinates
function widgets.mouseInClip(clip, refRectClip)
  local target = refRectClip or clip
  if not target or not target.alive then
    return 0, 0
  end
  local mx, my = ui.mouse()
  local wx0, wy0, wx1, wy1 = target:bounds()
  local lx0, ly0, lx1, ly1 = target:localBounds()
  if not wx0 or not lx0 or wx1 <= wx0 or wy1 <= wy0 then
    return 0, 0
  end
  local rx = (mx - wx0) * (lx1 - lx0) / (wx1 - wx0)
  local ry = (my - wy0) * (ly1 - ly0) / (wy1 - wy0)
  return rx, ry
end

-- Create an unscaled (scale=1,1) empty container movieclip on `parent`
function widgets.container(parent, name, x, y, depth)
  if not parent or not parent.alive then
    return nil
  end
  local d = depth or widgets.allocDepth(parent)
  local nm = name or ("cnt_" .. tostring(d))
  local mc = parent:attach("shellbuttons:Bttn1Label", nm, d)
  if not mc then
    mc = parent:attach("libhud:BlackRectangle", nm, d)
    if not mc then
      return nil
    end
    mc.alpha = 0
  else
    mc:gotoAndStop(1)
    for _, k in ipairs(mc:children()) do
      k.visible = false
    end
  end
  mc.x = x or 0
  mc.y = y or 0
  mc.scaleX = 1
  mc.scaleY = 1
  return mc
end

-- Create a solid/translucent rectangle movieclip (100x100 scaled to w x h)
function widgets.rect(parent, x, y, w, h, colorHex, alpha, depth, name)
  if not parent or not parent.alive then
    return nil
  end
  local d = depth or widgets.allocDepth(parent)
  local nm = name or ("rect_" .. tostring(d))
  local r = parent:attach("libhud:BlackRectangle", nm, d)
  if not r then
    return nil
  end
  r.x = x or 0
  r.y = y or 0
  r.scaleX = math.max(0.001, (w or 100) / 100.0)
  r.scaleY = math.max(0.001, (h or 100) / 100.0)
  if colorHex ~= nil then
    r.image = string.format("color:%06x", colorHex & 0xFFFFFF)
    r.imageFits = true
  end
  if alpha ~= nil then
    r.alpha = alpha
  end
  return r
end

-- Draw an outline rectangle using drawLine on an unscaled container clip
function widgets.drawBorder(canvas, x, y, w, h, colorHex, lineWidth)
  if not canvas or not canvas.alive then
    return
  end
  canvas:drawLine({
    x, y,
    x + w, y,
    x + w, y + h,
    x, y + h,
    x, y,
  }, colorHex or widgets.theme().border, lineWidth or 1)
end

function widgets.displayCols(str)
  local s = tostring(str or "")
  local i, n, cols = 1, #s, 0
  while i <= n do
    local b = s:byte(i)
    if b < 0x80 then
      cols = cols + 1.0
      i = i + 1
    elseif b >= 0xF0 then
      cols = cols + 1.85
      i = i + 4
    elseif b >= 0xE0 then
      cols = cols + 1.85
      i = i + 3
    elseif b >= 0xC0 then
      cols = cols + 1.1
      i = i + 2
    else
      i = i + 1
    end
  end
  return cols
end

function widgets.utf8Truncate(str, maxCols, ellipsis)
  local s = tostring(str or "")
  if not maxCols or widgets.displayCols(s) <= maxCols then
    return s
  end
  local ell = (ellipsis ~= nil) and tostring(ellipsis) or ".."
  local budget = math.max(1.0, maxCols - widgets.displayCols(ell))
  local i, n, cols, lastEnd = 1, #s, 0.0, 0
  while i <= n do
    local b = s:byte(i)
    local step, w
    if b < 0x80 then
      step, w = 1, 1.0
    elseif b >= 0xF0 then
      step, w = 4, 1.85
    elseif b >= 0xE0 then
      step, w = 3, 1.85
    elseif b >= 0xC0 then
      step, w = 2, 1.1
    else
      step, w = 1, 0.0
    end
    if cols + w > budget then
      break
    end
    cols = cols + w
    lastEnd = math.min(n, i + step - 1)
    i = i + step
  end
  if lastEnd <= 0 then
    return ell
  end
  return s:sub(1, lastEnd) .. ell
end

function widgets.utf8Backspace(str)
  local s = tostring(str or "")
  local n = #s
  if n == 0 then
    return ""
  end
  local i = n
  while i > 1 do
    local b = s:byte(i)
    if not b or b < 0x80 or b >= 0xC0 then
      break
    end
    i = i - 1
  end
  return s:sub(1, i - 1)
end

-- UTF-8 & CJK display-column line wrapper so Chinese sentences wrap cleanly without spaces
function widgets.wrapLines(rawText, maxCols, maxLines)
  local out = {}
  local sText = tostring(rawText or ""):gsub("\r\n", "\n"):gsub("\r", "\n")
  if sText == "" then
    return out
  end
  local limit = math.max(8, maxCols or 38)
  for para in (sText .. "\n"):gmatch("([^\n]*)\n") do
    local trimmed = para:gsub("%s+$", "")
    if trimmed == "" then
      out[#out + 1] = ""
      if maxLines and #out >= maxLines then
        return out
      end
    else
      local tokens = {}
      local i, n = 1, #trimmed
      local asciiBuf = {}
      local function flushAscii()
        if #asciiBuf > 0 then
          tokens[#tokens + 1] = { text = table.concat(asciiBuf), cols = #asciiBuf, cjk = false }
          asciiBuf = {}
        end
      end
      while i <= n do
        local b = trimmed:byte(i)
        if b == 32 or b == 9 then
          flushAscii()
          tokens[#tokens + 1] = { text = " ", cols = 1.0, space = true }
          i = i + 1
        elseif b < 0x80 then
          asciiBuf[#asciiBuf + 1] = trimmed:sub(i, i)
          i = i + 1
        else
          flushAscii()
          local step = (b >= 0xF0 and 4) or (b >= 0xE0 and 3) or (b >= 0xC0 and 2) or 1
          local ch = trimmed:sub(i, math.min(n, i + step - 1))
          tokens[#tokens + 1] = { text = ch, cols = (step >= 3 and 1.85 or 1.1), cjk = (step >= 3) }
          i = i + step
        end
      end
      flushAscii()

      local cur, curCols = "", 0.0
      for _, tk in ipairs(tokens) do
        if tk.space then
          if cur ~= "" and curCols + 1.0 <= limit then
            cur = cur .. " "
            curCols = curCols + 1.0
          end
        elseif curCols + tk.cols <= limit then
          cur = cur .. tk.text
          curCols = curCols + tk.cols
        else
          if cur ~= "" then
            out[#out + 1] = (cur:gsub("%s+$", ""))
            if maxLines and #out >= maxLines then
              return out
            end
          end
          if tk.cols > limit and not tk.cjk then
            local rem = tk.text
            local intLim = math.max(1, math.floor(limit))
            while #rem > intLim do
              out[#out + 1] = rem:sub(1, intLim)
              if maxLines and #out >= maxLines then
                return out
              end
              rem = rem:sub(intLim + 1)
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
        if maxLines and #out >= maxLines then
          return out
        end
      end
    end
  end
  return out
end

function widgets.formatCommander(profileName, keys, fallbackPrefix)
  local pName = (profileName and tostring(profileName) ~= "") and tostring(profileName) or "Commander"
  local candidates = keys or { "APT:WelcomeCommanderName", "APT:CommanderProfileName" }
  local tmpl = nil
  for _, k in ipairs(candidates) do
    local clean = tostring(k):gsub("^%$", "")
    local got = ui.string(clean)
    if got and got ~= "" then
      tmpl = (got:gsub("[\r\n]+$", ""))
      break
    end
  end
  if tmpl and tmpl ~= "" then
    if tmpl:find("%%", 1, false) then
      local replaced, count = tmpl:gsub("%%[lsh0-9]*s", function()
        return pName
      end)
      if count > 0 then
        return replaced
      end
    end
    return tmpl .. " " .. pName
  end
  return (fallbackPrefix or "Commander") .. " " .. pName
end

-- Create a dynamic crisp text label at (x, y) inside `parent`
function widgets.label(parent, text, x, y, opts)
  if not parent or not parent.alive then
    return nil
  end
  opts = opts or {}
  local d = opts.depth or widgets.allocDepth(parent)
  local nm = opts.name or ("lbl_" .. tostring(d))
  local wantCenter = (opts.align == "center")
  local wrap = nil
  local tf = nil

  if not wantCenter then
    wrap = parent:attach("options:GraphicsSliderContent1", nm, d)
    if wrap then
      wrap:gotoAndStop(1)
      local optName = wrap:child("OptionName")
      for _, ch in ipairs(wrap:children()) do
        if ch ~= optName then
          ch.visible = false
          ch.enabled = false
        end
      end
      if optName then
        if (optName.frames or 1) == 2 and optName.playing then
          optName:gotoAndStop(1)
        end
        optName.x = 0
        optName.y = 0
        optName.scaleX = 1
        optName.scaleY = 1
        tf = widgets.findText(optName, 3)
      end
    end
  end

  if not wrap or not tf then
    if wrap and wrap.alive then
      wrap:remove()
    end
    wrap = parent:attach("shellbuttons:Bttn1Label", nm, d)
    if not wrap then
      return nil
    end
    wrap:gotoAndStop(1)
    tf = widgets.findText(wrap, 2)
  end

  wrap.x = x or 0
  wrap.y = y or 0
  wrap.scaleX = 1
  wrap.scaleY = 1

  local th = widgets.theme()
  local curColor = opts.color or th.text
  local curSize = opts.size or opts.fontHeight or 14
  local styleSuffix = opts.outline and "&Outline" or (opts.shadow ~= false and "&DropShadow" or "")
  local fontScale = 1.0
  local useVCenter = (opts.vcenter == true) or (opts.boxHeight ~= nil)

  if tf and tf.kind == "text" then
    tf.x = 0
    tf.y = 0
    tf.scaleX = 1
    tf.scaleY = 1
    local bx0, by0, bx1, by1 = tf:localBounds()
    local baseW = (bx1 and bx0 and (bx1 - bx0) > 4) and (bx1 - bx0) or 160
    local baseH = (by1 and by0 and (by1 - by0) > 4) and (by1 - by0) or 22
    local wantW = opts.width or (wantCenter and 260 or 920)
    local wantH = opts.boxHeight or opts.height or math.max(36, curSize * 2.6)
    local sx = math.max(0.1, wantW / baseW)
    local sy = math.max(0.1, wantH / baseH)
    fontScale = math.sqrt(math.max(1e-6, sx * sy))
    tf.scaleX = sx
    tf.scaleY = sy
    tf.x = -(bx0 or 0) * sx
    tf.y = -(by0 or 0) * sy
    tf.noGutter = true
    tf.vcenter = useVCenter
    tf.fontHeight = curSize / fontScale
    tf.textColor = curColor
    if opts.font then
      tf.font = opts.font
    end
  end

  local handle = { clip = wrap, tf = tf }

  function handle.setText(str)
    if not tf or not tf.alive then
      return
    end
    local s = tostring(str or "")
    if opts.maxChars and widgets.displayCols(s) > opts.maxChars then
      s = widgets.utf8Truncate(s, opts.maxChars)
    end
    tf.noGutter = true
    tf.vcenter = useVCenter
    tf.fontHeight = curSize / fontScale
    tf.textColor = curColor
    tf.text = (s ~= "" and (s .. styleSuffix)) or ""
  end

  function handle.setColor(c)
    curColor = c or th.text
    if tf and tf.alive then
      tf.textColor = curColor
    end
  end

  function handle.setVisible(on)
    if wrap and wrap.alive then
      wrap.visible = on and true or false
    end
  end

  function handle.remove()
    if wrap and wrap.alive then
      wrap:remove()
    end
  end

  handle.setText(text or "")
  return handle
end

-- Recursively find and set text on an existing APT clip or edittext (stopping 2-frame wrapper loops)
function widgets.findText(clip, maxDepth)
  if not clip or not clip.alive then
    return nil
  end
  if clip.kind == "text" then
    return clip
  end
  local limit = maxDepth or 4
  if limit <= 0 or clip.kind ~= "movieclip" then
    return nil
  end
  if clip.frames and clip.frames == 2 and clip.playing then
    clip:gotoAndStop(1)
  end
  for _, child in ipairs(clip:children()) do
    if child.kind == "text" then
      return child
    end
  end
  for _, child in ipairs(clip:children()) do
    local found = widgets.findText(child, limit - 1)
    if found then
      return found
    end
  end
  return nil
end

function widgets.setText(clip, str, opts)
  local tf = widgets.findText(clip, opts and opts.maxDepth or 4)
  if not tf then
    return false
  end
  opts = opts or {}
  if opts.size then
    tf.fontHeight = opts.size
  end
  if opts.color then
    tf.textColor = opts.color
  end
  local suffix = opts.outline and "&Outline" or (opts.shadow and "&DropShadow" or "")
  local s = tostring(str or "")
  tf.text = (s ~= "" and (s .. suffix)) or ""
  return true
end

-- Measure a GameWindowGadgets placeholder in its parent's coordinate system and hide the placeholder
function widgets.measureGadget(holder, defaultW, defaultH)
  if not holder or not holder.alive then
    return nil
  end
  local parent = holder.parent
  if not parent or not parent.alive then
    return nil
  end
  local x0, y0, x1, y1 = holder:localBounds()
  local x, y, w, h
  if x0 and x1 and (x1 - x0) > 2 and (y1 - y0) > 2 then
    x, y = x0, y0
    w, h = x1 - x0, y1 - y0
  else
    w = (defaultW or 154) * math.abs(holder.scaleX or 1)
    h = (defaultH or 26) * math.abs(holder.scaleY or 1)
    x = holder.x or 0
    y = holder.y or 0
  end
  holder.visible = false
  holder.enabled = false
  return {
    parent = parent,
    x = x,
    y = y,
    w = w,
    h = h,
    screenName = holder.screen,
  }
end

-- --- ButtonClass (ShellButtons Small, ShellButtons Kick, Tab buttons, etc.) ------------------------

local BTN_STATE_CLIPS = {
  "UpState", "OverState", "DownState", "DisabledUpState",
  "TabSelectedUpState", "SelectedUpState", "OutState",
  "ReleaseTrans", "RollOutTrans",
}
local BTN_TEXT_CLIPS = {
  "Text", "DownStateText", "DisabledText", "TabSelectedText", "SelectedText", "OverStateText",
}

function widgets.button(clip, label, onClick, opts)
  if not clip or not clip.alive then
    return nil
  end
  opts = opts or {}
  local params = clip:params() or {}
  local startMode = params.vStartMode or ""

  -- Stop any multi-frame looping text wrapper clips BEFORE reading/setting their child edittext!
  for _, tname in ipairs(BTN_TEXT_CLIPS) do
    local tc = clip:child(tname)
    if tc and tc.kind == "movieclip" and (tc.frames or 1) > 1 then
      tc:gotoAndStop(1)
    end
  end

  local resolvedLabel = label
  if resolvedLabel == nil and not opts.isKick then
    local rawKey = params.vLabel or (clip.name ~= "" and ("$" .. clip.name) or nil)
    if rawKey then
      resolvedLabel = widgets.str(rawKey)
    end
  elseif type(resolvedLabel) == "string" and resolvedLabel:sub(1, 1) == "$" then
    resolvedLabel = widgets.str(resolvedLabel)
  end

  local initEnabled = (startMode ~= "Disabled")
  if opts.enabled ~= nil then
    initEnabled = opts.enabled and true or false
  end
  local initVisible = (startMode ~= "Hidden")
  if opts.visible ~= nil then
    initVisible = opts.visible and true or false
  end

  local state = {
    enabled = initEnabled,
    visible = initVisible,
    selected = opts.selected and true or false,
    over = false,
    down = false,
    text = resolvedLabel or "",
  }

  local function applyText()
    if opts.isKick then
      return
    end
    for _, tname in ipairs(BTN_TEXT_CLIPS) do
      local tc = clip:child(tname)
      if tc then
        if tc.kind == "movieclip" and (tc.frames or 1) > 1 and tc.frame ~= 1 then
          tc:gotoAndStop(1)
        end
        local tf = widgets.findText(tc, 2)
        if tf then
          if opts.fontSize then
            tf.fontHeight = opts.fontSize
          end
          tf.text = state.text
        end
      end
    end
    -- Fallback for simpler custom button clips that hold a direct text child
    if not clip:child("Text") and state.text ~= "" then
      local directTf = widgets.findText(clip, 2)
      if directTf then
        directTf.text = state.text
      end
    end
  end

  local function render()
    if not clip.alive then
      return
    end
    clip.visible = state.visible
    if not state.visible then
      return
    end

    local hasStandardStates = (clip:child("UpState") ~= nil) or (clip:child("OverState") ~= nil)
    if not hasStandardStates then
      -- Timeline-labeled button fallback (_up / _over / _down / _disabled)
      if not state.enabled then
        if not clip:gotoAndStop("_disabled") then
          clip.alpha = 0.45
        end
      elseif state.down then
        clip.alpha = 1
        clip:gotoAndStop("_down")
      elseif state.over or state.selected then
        clip.alpha = 1
        if not clip:gotoAndPlay("_over") then
          clip:gotoAndStop("_up")
        end
      else
        clip.alpha = 1
        clip:gotoAndStop("_up")
      end
      applyText()
      return
    end

    for _, sname in ipairs(BTN_STATE_CLIPS) do
      local sc = clip:child(sname)
      if sc then
        sc.visible = false
      end
    end
    for _, tname in ipairs(BTN_TEXT_CLIPS) do
      local tc = clip:child(tname)
      if tc then
        tc.visible = false
      end
    end

    local visName, txtName = "UpState", "Text"
    if not state.enabled then
      visName = (clip:child("DisabledUpState") and "DisabledUpState") or "UpState"
      txtName = (clip:child("DisabledText") and "DisabledText") or "Text"
    elseif state.selected and not state.down then
      visName = (clip:child("TabSelectedUpState") and "TabSelectedUpState")
        or (clip:child("SelectedUpState") and "SelectedUpState")
        or (clip:child("OverState") and "OverState")
        or "UpState"
      txtName = (clip:child("TabSelectedText") and "TabSelectedText")
        or (clip:child("SelectedText") and "SelectedText")
        or "Text"
    elseif state.down then
      visName = (clip:child("DownState") and "DownState") or "UpState"
      txtName = (clip:child("DownStateText") and "DownStateText") or "Text"
    elseif state.over then
      visName = (clip:child("OverState") and "OverState") or "UpState"
      txtName = (clip:child("OverStateText") and "OverStateText") or "Text"
    end

    local vc = clip:child(visName) or clip:child("UpState")
    if vc then
      vc.visible = true
      if visName == "OverState" and vc.kind == "movieclip" and (vc.frames or 1) > 1 then
        vc:gotoAndPlay(1)
      end
    end
    local tc = clip:child(txtName) or clip:child("Text")
    if tc then
      tc.visible = true
    end
    clip.alpha = (not state.enabled and not clip:child("DisabledUpState")) and 0.45 or 1.0
    applyText()
  end

  local hit = clip:child("Bttn") or clip:child("hit") or clip
  hit:on("enter", function()
    if not state.enabled or not state.visible then
      return
    end
    state.over = true
    widgets.playSound("Gui_ShellButtonHover", "GuiShellButtonHover")
    render()
    if opts.onHover then
      opts.onHover(true)
    end
  end)
  hit:on("leave", function()
    state.over = false
    state.down = false
    render()
    if opts.onHover then
      opts.onHover(false)
    end
  end)
  hit:on("press", function()
    if not state.enabled or not state.visible then
      return
    end
    state.down = true
    render()
  end)
  hit:on("releaseOutside", function()
    state.down = false
    state.over = false
    render()
  end)
  hit:on("click", function()
    if not state.enabled or not state.visible then
      return
    end
    state.down = false
    widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
    render()
    if onClick then
      onClick()
    end
  end)

  render()

  local handle = { clip = clip }
  function handle.setText(s)
    state.text = (type(s) == "string" and s:sub(1, 1) == "$") and widgets.str(s) or tostring(s or "")
    render()
  end
  function handle.getText()
    return state.text
  end
  function handle.setEnabled(on)
    state.enabled = on and true or false
    if not state.enabled then
      state.over = false
      state.down = false
    end
    render()
  end
  function handle.isEnabled()
    return state.enabled
  end
  function handle.setSelected(on)
    state.selected = on and true or false
    render()
  end
  function handle.isSelected()
    return state.selected
  end
  function handle.setVisible(on)
    state.visible = on and true or false
    render()
  end
  function handle.isVisible()
    return state.visible
  end
  function handle.click()
    if state.enabled and state.visible and onClick then
      onClick()
    end
  end
  return handle
end

-- --- CheckBox --------------------------------------------------------------------------------------

function widgets.checkbox(holder, checked, onChange, opts)
  opts = opts or {}
  local m = opts.rect or widgets.measureGadget(holder, 22, 22)
  if not m then
    return nil
  end
  local th = widgets.theme()
  local root = widgets.container(m.parent, opts.name, m.x, m.y, opts.depth)
  if not root then
    return nil
  end

  local boxSize = math.min(math.max(16, math.min(m.h, 22)), 22)
  local boxY = math.floor((m.h - boxSize) * 0.5)
  local bg = widgets.rect(root, 0, boxY, boxSize, boxSize, th.bg, 0.95, 1)
  local mark = widgets.rect(root, 4, boxY + 4, boxSize - 8, boxSize - 8, th.accentBright, 1.0, 2)
  local lbl = nil
  if opts.label then
    lbl = widgets.label(root, widgets.str(opts.label), boxSize + 8, boxY, {
      size = opts.fontSize or 14,
      boxHeight = boxSize,
      color = th.text,
      depth = 3,
    })
  end
  local hitW = opts.label and math.max(m.w, boxSize + 180) or math.max(m.w, boxSize)
  local hit = widgets.rect(root, 0, 0, hitW, math.max(m.h, boxSize), 0x000000, 0.001, 10)

  local state = {
    checked = checked and true or false,
    enabled = opts.enabled ~= false,
    over = false,
  }

  local function render()
    if not root.alive then
      return
    end
    root:clearLines()
    local bcol = not state.enabled and th.borderDim or (state.over and th.accentBright or th.border)
    widgets.drawBorder(root, 0, boxY, boxSize, boxSize, bcol, 1.2)
    if state.checked then
      mark.visible = true
      mark.alpha = state.enabled and 1.0 or 0.45
      root:drawLine({
        3, boxY + boxSize * 0.52,
        boxSize * 0.42, boxY + boxSize - 4,
        boxSize - 3, boxY + 3,
      }, th.textBright, 1.8)
    else
      mark.visible = false
    end
    bg.alpha = state.enabled and 0.95 or 0.5
    if lbl then
      lbl.setColor(state.enabled and (state.over and th.textBright or th.text) or th.textDim)
    end
  end

  if hit then
    hit:on("enter", function()
      if state.enabled then
        state.over = true
        render()
      end
    end)
    hit:on("leave", function()
      state.over = false
      render()
    end)
    hit:on("click", function()
      if not state.enabled then
        return
      end
      state.checked = not state.checked
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      render()
      if onChange then
        onChange(state.checked)
      end
    end)
  end

  render()

  local handle = { clip = root }
  function handle.setChecked(on)
    state.checked = on and true or false
    render()
  end
  function handle.isChecked()
    return state.checked
  end
  function handle.setEnabled(on)
    state.enabled = on and true or false
    if not state.enabled then
      state.over = false
    end
    render()
  end
  function handle.setText(s)
    if lbl then
      lbl.setText(widgets.str(s))
    end
  end
  function handle.setVisible(on)
    if root.alive then
      root.visible = on and true or false
    end
  end
  return handle
end

-- --- HorzSlider ------------------------------------------------------------------------------------

function widgets.slider(holder, minVal, maxVal, curVal, onChange, opts)
  opts = opts or {}
  local m = opts.rect or widgets.measureGadget(holder, 160, 22)
  if not m then
    return nil
  end
  local th = widgets.theme()
  local root = widgets.container(m.parent, opts.name, m.x, m.y, opts.depth)
  if not root then
    return nil
  end

  local w, h = math.max(40, m.w), math.max(14, m.h)
  local trackH = math.min(8, math.max(6, math.floor(h * 0.36)))
  local trackY = math.floor((h - trackH) * 0.5)
  local thumbW = 10
  local thumbH = math.min(20, math.max(14, h - 2))
  local thumbY = math.floor((h - thumbH) * 0.5)

  local trackBg = widgets.rect(root, 0, trackY, w, trackH, th.track, 0.95, 1)
  local fillBar = widgets.rect(root, 1, trackY + 1, 1, math.max(2, trackH - 2), th.accent, 0.95, 2)
  local thumb = widgets.rect(root, 0, thumbY, thumbW, thumbH, th.gold, 1.0, 3)
  local hit = widgets.rect(root, 0, 0, w, h, 0x000000, 0.001, 10)

  local state = {
    min = minVal or 0,
    max = maxVal or 100,
    step = opts.step or 1,
    val = curVal or minVal or 0,
    enabled = opts.enabled ~= false,
    over = false,
    dragTimer = nil,
  }

  local function clampSnap(v)
    local lo, hi = math.min(state.min, state.max), math.max(state.min, state.max)
    v = math.max(lo, math.min(hi, v))
    if state.step and state.step > 0 then
      local steps = math.floor((v - state.min) / state.step + 0.5)
      v = state.min + steps * state.step
      v = math.max(lo, math.min(hi, v))
    end
    return v
  end
  state.val = clampSnap(state.val)

  local function render()
    if not root.alive then
      return
    end
    root:clearLines()
    local range = state.max - state.min
    local frac = (range ~= 0) and ((state.val - state.min) / range) or 0
    frac = math.max(0, math.min(1, frac))
    local usable = math.max(1, w - thumbW)
    local tx = frac * usable

    if fillBar and fillBar.alive then
      fillBar.visible = frac > 0.005
      fillBar.scaleX = math.max(0.01, (tx + thumbW * 0.5) / 100.0)
      fillBar.alpha = state.enabled and 0.95 or 0.4
    end
    if thumb and thumb.alive then
      thumb.x = tx
      thumb.alpha = state.enabled and 1.0 or 0.45
    end
    if trackBg and trackBg.alive then
      trackBg.alpha = state.enabled and 0.95 or 0.45
    end
    local bcol = not state.enabled and th.borderDim or (state.over and th.accentBright or th.border)
    widgets.drawBorder(root, 0, trackY, w, trackH, bcol, 1)
    widgets.drawBorder(root, tx, thumbY, thumbW, thumbH, state.over and th.textBright or th.border, 1)
  end

  local function updateFromMouse(fireChange)
    if not hit or not hit.alive then
      return
    end
    local mx = ui.mouse()
    local wx0, _, wx1 = hit:bounds()
    if not wx0 or wx1 <= wx0 then
      return
    end
    local frac = math.max(0, math.min(1, (mx - wx0) / (wx1 - wx0)))
    local nv = clampSnap(state.min + frac * (state.max - state.min))
    if nv ~= state.val then
      state.val = nv
      render()
      if opts.onDrag then
        opts.onDrag(state.val)
      end
      if fireChange and onChange then
        onChange(state.val)
      end
    elseif fireChange and onChange then
      onChange(state.val)
    end
  end

  local function stopDrag()
    if state.dragTimer then
      ui.cancel(state.dragTimer)
      state.dragTimer = nil
      updateFromMouse(true)
    end
  end

  if hit then
    hit:on("enter", function()
      if state.enabled then
        state.over = true
        render()
      end
    end)
    hit:on("leave", function()
      state.over = false
      render()
    end)
    hit:on("press", function()
      if not state.enabled then
        return
      end
      updateFromMouse(true)
      if not state.dragTimer then
        state.dragTimer = ui.every(25, function()
          if not root.alive then
            stopDrag()
            return
          end
          updateFromMouse(opts.liveChange ~= false)
        end)
      end
    end)
    hit:on("click", stopDrag)
    hit:on("releaseOutside", stopDrag)
    hit:on("wheel", function(_, notches)
      if not state.enabled then
        return
      end
      local delta = (notches > 0 and 1 or -1) * (state.step or 1)
      local nv = clampSnap(state.val + delta)
      if nv ~= state.val then
        state.val = nv
        render()
        if onChange then
          onChange(state.val)
        end
      end
    end)
  end

  render()

  local handle = { clip = root }
  function handle.setValue(v)
    state.val = clampSnap(v)
    render()
  end
  function handle.value()
    return state.val
  end
  function handle.setRange(lo, hi, v)
    state.min = lo
    state.max = hi
    state.val = clampSnap(v ~= nil and v or state.val)
    render()
  end
  function handle.setEnabled(on)
    state.enabled = on and true or false
    if not state.enabled then
      stopDrag()
      state.over = false
    end
    render()
  end
  function handle.setVisible(on)
    if root.alive then
      root.visible = on and true or false
    end
  end
  return handle
end

-- --- Faction Icon / Badge Helper -------------------------------------------------------------------

function widgets.factionInfo(side)
  if not side then
    return FACTION_INFO.Random
  end
  if FACTION_INFO[side] then
    return FACTION_INFO[side]
  end
  local s = tostring(side)
  local clean = s:gsub("^Faction", "")
  if FACTION_INFO[clean] then
    return FACTION_INFO[clean]
  end
  for k, v in pairs(FACTION_INFO) do
    if string.lower(k) == string.lower(clean) then
      return v
    end
  end
  return { tag = clean:sub(1, 3):upper(), color = 0x90A4AE }
end

function widgets.applyFactionIcon(clip, side)
  if not clip or not clip.alive then
    return false
  end
  local info = widgets.factionInfo(side)
  if widgets.isKW() and info.kwIcon then
    if clip:gotoAndStop(info.kwIcon) then
      clip.visible = true
      return true
    end
    if clip:gotoAndStop(tostring(side)) then
      clip.visible = true
      return true
    end
  elseif info.cc3Icon then
    if clip:gotoAndStop(info.cc3Icon) then
      clip.visible = true
      return true
    end
  end
  clip.visible = false
  return false
end

-- --- ComboBox & ImageComboBox ----------------------------------------------------------------------

local function normalizeComboItem(raw)
  if type(raw) == "table" then
    local lbl = raw.label or raw.text or raw.title or raw.name or ""
    if type(lbl) == "string" and lbl:sub(1, 1) == "$" then
      lbl = widgets.str(lbl)
    end
    return {
      label = tostring(lbl),
      value = raw.value ~= nil and raw.value or raw,
      color = raw.color,
      side = raw.side,
      badge = raw.badge,
      disabled = raw.disabled and true or false,
      raw = raw,
    }
  end
  local s = tostring(raw or "")
  if s:sub(1, 1) == "$" then
    s = widgets.str(s)
  end
  return { label = s, value = raw, raw = raw }
end

function widgets.combobox(holder, items, selectedIdx, onChange, opts)
  opts = opts or {}
  local m = opts.rect or widgets.measureGadget(holder, 154, 24)
  if not m then
    return nil
  end
  local th = widgets.theme()
  local root = widgets.container(m.parent, opts.name, m.x, m.y, opts.depth)
  if not root then
    return nil
  end

  local w, h = math.max(36, m.w), math.max(18, m.h)
  local arrowW = math.min(20, math.max(15, math.floor(h * 0.8)))
  local bg = widgets.rect(root, 0, 0, w, h, th.bg, 0.94, 1)
  local arrowBg = widgets.rect(root, w - arrowW, 1, arrowW - 1, h - 2, th.bgAlt, 0.95, 2)
  local swatchSize = math.max(10, h - 8)
  local swatch = widgets.rect(root, 5, math.floor((h - swatchSize) * 0.5), swatchSize + 4, swatchSize, th.accent, 1.0, 3)
  swatch.visible = false

  local fontSize = opts.fontSize or math.min(14, math.max(11, math.floor(h * 0.56)))
  local lbl = widgets.label(root, "", 6, 0, {
    size = fontSize,
    boxHeight = h,
    color = th.textBright,
    depth = 4,
  })
  local hit = widgets.rect(root, 0, 0, w, h, 0x000000, 0.001, 10)

  local self = {
    clip = root,
    items = {},
    selectedIndex = 1,
    enabled = opts.enabled ~= false,
    over = false,
    opened = false,
    popup = nil,
    watchId = nil,
    scrollOffset = 0,
    maxVisible = opts.maxVisible or 8,
  }

  local function maxCharsForWidth(availW)
    return math.max(2, math.floor(availW / math.max(6, fontSize * 0.56)))
  end

  local function renderClosed()
    if not root.alive then
      return
    end
    root:clearLines()
    local cur = self.items[self.selectedIndex]
    local textX = 6
    if cur and (cur.color ~= nil or cur.side ~= nil) then
      local col = cur.color
      if col == nil and cur.side then
        col = widgets.factionInfo(cur.side).color
      end
      swatch.visible = true
      swatch.image = string.format("color:%06x", (col or th.accent) & 0xFFFFFF)
      swatch.imageFits = true
      swatch.alpha = self.enabled and 1.0 or 0.45
      if opts.colorOnly then
        swatch.scaleX = math.max(0.05, (w - arrowW - 10) / 100.0)
      else
        swatch.scaleX = math.max(0.05, (swatchSize + 4) / 100.0)
      end
      textX = 5 + swatchSize + 9
    else
      swatch.visible = false
    end

    if lbl and lbl.clip and lbl.clip.alive then
      lbl.clip.x = textX
      if opts.colorOnly and cur and cur.color ~= nil then
        lbl.setText("")
      else
        local txt = cur and cur.label or (opts.placeholder or "")
        local mc = maxCharsForWidth(w - arrowW - textX - 4)
        if widgets.displayCols(txt) > mc then
          txt = widgets.utf8Truncate(txt, mc)
        end
        lbl.setColor(self.enabled and (self.over and th.gold or th.textBright) or th.textDim)
        lbl.setText(txt)
      end
    end

    bg.alpha = self.enabled and 0.94 or 0.5
    arrowBg.alpha = self.enabled and 0.95 or 0.5
    local bcol = not self.enabled and th.borderDim
      or (self.opened and th.borderFocus or (self.over and th.accentBright or th.border))
    widgets.drawBorder(root, 0, 0, w, h, bcol, 1)
    root:drawLine({ w - arrowW, 1, w - arrowW, h - 1 }, bcol, 1)
    -- Chevron triangle
    local cx = w - arrowW * 0.5
    local cy = h * 0.5
    if self.opened then
      root:drawLine({ cx - 4, cy + 2, cx, cy - 2, cx + 4, cy + 2 }, self.enabled and th.gold or th.textDim, 1.5)
    else
      root:drawLine({ cx - 4, cy - 2, cx, cy + 2, cx + 4, cy - 2 }, self.enabled and th.gold or th.textDim, 1.5)
    end
  end

  local function isInside(obj)
    local cur = obj
    while cur and cur.alive do
      if cur == root or (self.popup and cur == self.popup) then
        return true
      end
      cur = cur.parent
    end
    return false
  end

  function self:close(silent)
    if not self.opened then
      return
    end
    self.opened = false
    if activeDropdown == self then
      activeDropdown = nil
    end
    if self.watchId then
      ui.cancel(self.watchId)
      self.watchId = nil
    end
    if self.popup and self.popup.alive then
      self.popup:remove()
    end
    self.popup = nil
    if not silent then
      widgets.playSound("Gui_ShellDropdownClose", "GuiShellDropdownCloseClick")
    end
    renderClosed()
  end

  function self:open()
    if self.opened or not self.enabled or #self.items == 0 or not root.alive then
      return
    end
    if activeDropdown and activeDropdown ~= self then
      activeDropdown:close(true)
    end
    local sx, sy, screenRoot = widgets.toStage(root, 0, 0)
    if not screenRoot or not screenRoot.alive then
      return
    end

    activeDropdown = self
    self.opened = true
    widgets.playSound("Gui_ShellDropdownOpen", "GuiShellDropdownOpenClick")

    local visCount = math.min(#self.items, self.maxVisible)
    local rowH = math.max(22, math.min(25, h))
    local popW = math.max(w, opts.popupWidth or w)
    local popH = visCount * rowH + 4
    local openUp = opts.up or ((sy + h + popH > 756) and (sy - popH >= 8))
    local popX = math.max(4, math.min(1020 - popW, sx))
    local popY = openUp and (sy - popH - 1) or (sy + h + 1)

    self.scrollOffset = math.max(0, math.min(#self.items - visCount, (self.selectedIndex or 1) - math.ceil(visCount * 0.5)))

    local pop = widgets.container(screenRoot, "cnc3_combo_popup", popX, popY, 62000)
    self.popup = pop
    local hasScroll = #self.items > visCount
    local sbW = hasScroll and 10 or 0
    widgets.rect(pop, 0, 0, popW, popH, th.popupBg, 0.98, 1)

    local rows = {}
    local sbThumb = hasScroll and widgets.rect(pop, popW - sbW - 1, 2, sbW - 1, 20, th.accent, 0.9, 5) or nil

    local function refreshPopup()
      if not pop or not pop.alive then
        return
      end
      pop:clearLines()
      widgets.drawBorder(pop, 0, 0, popW, popH, th.borderFocus, 1.2)
      if hasScroll then
        pop:drawLine({ popW - sbW - 2, 1, popW - sbW - 2, popH - 1 }, th.borderDim, 1)
        local trackAvail = popH - 4
        local thH = math.max(14, math.floor(trackAvail * visCount / #self.items))
        local maxOff = math.max(1, #self.items - visCount)
        local thY = 2 + math.floor((trackAvail - thH) * (self.scrollOffset / maxOff))
        if sbThumb and sbThumb.alive then
          sbThumb.y = thY
          sbThumb.scaleY = thH / 100.0
        end
      end

      for r = 1, visCount do
        local idx = self.scrollOffset + r
        local item = self.items[idx]
        local slot = rows[r]
        if slot and item then
          slot.idx = idx
          local isSel = (idx == self.selectedIndex)
          local bgCol = slot.over and th.bgHover or (isSel and th.bgSelected or ((r % 2 == 0) and th.bgAlt or th.popupBg))
          slot.bg.image = string.format("color:%06x", bgCol)
          slot.bg.imageFits = true
          local tx = 6
          if item.color ~= nil or item.side ~= nil then
            local col = item.color or widgets.factionInfo(item.side).color
            slot.sw.visible = true
            slot.sw.image = string.format("color:%06x", (col or th.accent) & 0xFFFFFF)
            slot.sw.imageFits = true
            if opts.colorOnly then
              slot.sw.scaleX = math.max(0.05, (popW - sbW - 14) / 100.0)
            else
              slot.sw.scaleX = math.max(0.05, (rowH - 4) / 100.0)
            end
            tx = rowH + 6
          else
            slot.sw.visible = false
          end
          slot.lbl.clip.x = tx
          if opts.colorOnly and item.color ~= nil then
            slot.lbl.setText("")
          else
            local txt = item.label
            local mc = maxCharsForWidth(popW - sbW - tx - 6)
            if widgets.displayCols(txt) > mc then
              txt = widgets.utf8Truncate(txt, mc)
            end
            slot.lbl.setColor(item.disabled and th.textDim or ((isSel or slot.over) and th.textBright or th.text))
            slot.lbl.setText(txt)
          end
        end
      end
    end

    for r = 1, visCount do
      local ry = 2 + (r - 1) * rowH
      local rBg = widgets.rect(pop, 2, ry, popW - sbW - 4, rowH, th.popupBg, 1.0, 10 + r)
      local rSw = widgets.rect(pop, 6, ry + 4, rowH - 4, rowH - 8, th.accent, 1.0, 100 + r * 4)
      rSw.visible = false
      local rLbl = widgets.label(pop, "", 6, ry, {
        size = fontSize,
        boxHeight = rowH,
        color = th.text,
        depth = 101 + r * 4,
      })
      local rHit = widgets.rect(pop, 2, ry, popW - sbW - 4, rowH, 0x000000, 0.001, 102 + r * 4)
      local slot = { bg = rBg, sw = rSw, lbl = rLbl, hit = rHit, over = false, idx = r }
      rows[r] = slot

      rHit:on("enter", function()
        slot.over = true
        refreshPopup()
      end)
      rHit:on("leave", function()
        slot.over = false
        refreshPopup()
      end)
      rHit:on("click", function()
        local chosenItem = self.items[slot.idx]
        if not chosenItem or chosenItem.disabled then
          return
        end
        local prev = self.selectedIndex
        self.selectedIndex = slot.idx
        self:close(false)
        if onChange and slot.idx ~= prev then
          onChange(slot.idx, chosenItem.value, chosenItem.raw)
        elseif onChange and opts.alwaysFire then
          onChange(slot.idx, chosenItem.value, chosenItem.raw)
        end
      end)
      rHit:on("wheel", function(_, notches)
        if not hasScroll then
          return
        end
        self.scrollOffset = math.max(0, math.min(#self.items - visCount, self.scrollOffset - (notches > 0 and 1 or -1)))
        refreshPopup()
      end)
    end

    if hasScroll then
      local sbHit = widgets.rect(pop, popW - sbW - 2, 0, sbW + 2, popH, 0x000000, 0.001, 400)
      sbHit:on("press", function()
        local _, wy0, _, wy1 = sbHit:bounds()
        local _, my = ui.mouse()
        if wy0 and wy1 > wy0 then
          local frac = math.max(0, math.min(1, (my - wy0) / (wy1 - wy0)))
          self.scrollOffset = math.floor(frac * (#self.items - visCount) + 0.5)
          refreshPopup()
        end
      end)
      sbHit:on("wheel", function(_, notches)
        self.scrollOffset = math.max(0, math.min(#self.items - visCount, self.scrollOffset - (notches > 0 and 1 or -1)))
        refreshPopup()
      end)
    end

    refreshPopup()
    renderClosed()

    self.watchId = ui.watchPress(function(overObj)
      if self.opened and not isInside(overObj) then
        self:close(true)
      end
    end)
  end

  if hit then
    hit:on("enter", function()
      if self.enabled then
        self.over = true
        renderClosed()
      end
    end)
    hit:on("leave", function()
      self.over = false
      renderClosed()
    end)
    hit:on("press", function()
      if not self.enabled then
        return
      end
      if self.opened then
        self:close(false)
      else
        self:open()
      end
    end)
    hit:on("wheel", function(_, notches)
      if not self.enabled or self.opened or #self.items <= 1 then
        return
      end
      local dir = notches > 0 and -1 or 1
      local ni = math.max(1, math.min(#self.items, self.selectedIndex + dir))
      if ni ~= self.selectedIndex and not self.items[ni].disabled then
        self.selectedIndex = ni
        renderClosed()
        if onChange then
          local it = self.items[ni]
          onChange(ni, it.value, it.raw)
        end
      end
    end)
  end

  function self:setItems(list, selIdx)
    if self.opened then
      self:close(true)
    end
    self.items = {}
    for i, raw in ipairs(list or {}) do
      self.items[i] = normalizeComboItem(raw)
    end
    if selIdx ~= nil then
      self.selectedIndex = math.max(1, math.min(math.max(1, #self.items), selIdx))
    else
      self.selectedIndex = math.max(1, math.min(math.max(1, #self.items), self.selectedIndex))
    end
    renderClosed()
  end

  function self:select(idx)
    if idx and idx >= 1 and idx <= #self.items then
      self.selectedIndex = idx
    end
    renderClosed()
  end

  function self:selected()
    return self.selectedIndex
  end

  function self:value()
    local it = self.items[self.selectedIndex]
    return it and it.value or nil
  end

  function self:setEnabled(on)
    self.enabled = on and true or false
    if not self.enabled then
      self:close(true)
      self.over = false
    end
    renderClosed()
  end

  function self:setVisible(on)
    if not on then
      self:close(true)
    end
    if root.alive then
      root.visible = on and true or false
    end
  end

  function self:isOpen()
    return self.opened
  end

  self:setItems(items or {}, selectedIdx or 1)
  return self
end

-- --- ListBox (single & multi-column with scrollbar & double-click) ---------------------------------

function widgets.listbox(holder, opts)
  opts = opts or {}
  local m = opts.rect or widgets.measureGadget(holder, 220, 200)
  if not m then
    return nil
  end
  local th = widgets.theme()
  local root = widgets.container(m.parent, opts.name, m.x, m.y, opts.depth)
  if not root then
    return nil
  end

  local w, h = math.max(60, m.w), math.max(40, m.h)
  local rowH = opts.rowHeight or 22
  local fontSize = opts.fontSize or 13
  local sbW = 14
  local visCount = math.max(1, math.floor((h - 4) / rowH))

  if opts.showBg ~= false then
    widgets.rect(root, 0, 0, w, h, th.bg, opts.bgAlpha or 0.88, 1)
  end

  -- Scrollbar controls
  local sbTrack = widgets.rect(root, w - sbW - 1, 16, sbW, math.max(8, h - 32), th.track, 0.9, 5)
  local sbThumb = widgets.rect(root, w - sbW, 17, sbW - 2, 20, th.accent, 0.95, 6)
  local sbUp = widgets.rect(root, w - sbW - 1, 1, sbW, 14, th.bgAlt, 0.95, 7)
  local sbDn = widgets.rect(root, w - sbW - 1, h - 15, sbW, 14, th.bgAlt, 0.95, 8)

  local columns = opts.columns -- optional: { { width = 160 }, { width = 80 }, ... }
  local slots = {}

  local self = {
    clip = root,
    rows = {},
    selectedIndex = nil,
    scrollOffset = 0,
    enabled = opts.enabled ~= false,
    lastClickIdx = nil,
    lastClickTime = -1000,
  }

  local function contentW()
    return (#self.rows > visCount) and (w - sbW - 4) or (w - 4)
  end

  local function refresh()
    if not root.alive then
      return
    end
    root:clearLines()
    if opts.showBorder ~= false then
      widgets.drawBorder(root, 0, 0, w, h, th.border, 1)
    end

    local hasScroll = #self.rows > visCount
    sbTrack.visible = hasScroll
    sbThumb.visible = hasScroll
    sbUp.visible = hasScroll
    sbDn.visible = hasScroll

    if hasScroll then
      local cx = w - sbW * 0.5 - 1
      root:drawLine({ w - sbW - 2, 1, w - sbW - 2, h - 1 }, th.borderDim, 1)
      root:drawLine({ cx - 3, 10, cx, 5, cx + 3, 10 }, th.gold, 1.4)
      root:drawLine({ cx - 3, h - 10, cx, h - 5, cx + 3, h - 10 }, th.gold, 1.4)
      local trackH = math.max(8, h - 32)
      local thH = math.max(14, math.floor(trackH * visCount / #self.rows))
      local maxOff = math.max(1, #self.rows - visCount)
      local thY = 16 + math.floor((trackH - thH) * (self.scrollOffset / maxOff))
      sbThumb.y = thY
      sbThumb.scaleY = thH / 100.0
    end

    local cw = contentW()
    for r = 1, visCount do
      local idx = self.scrollOffset + r
      local row = self.rows[idx]
      local slot = slots[r]
      if slot then
        slot.idx = idx
        slot.bg.scaleX = cw / 100.0
        slot.hit.scaleX = cw / 100.0
        if row then
          slot.bg.visible = true
          slot.hit.enabled = self.enabled
          local isHeader = type(row) == "table" and row.isHeader
          local isSel = (idx == self.selectedIndex) and not isHeader
          local bgCol
          if isHeader then
            bgCol = th.bgAlt
          elseif isSel then
            bgCol = th.bgSelected
          elseif slot.over and self.enabled then
            bgCol = th.bgHover
          else
            bgCol = (idx % 2 == 0) and th.bgAlt or th.bg
          end
          slot.bg.image = string.format("color:%06x", bgCol)
          slot.bg.imageFits = true
          slot.bg.alpha = isSel and 0.98 or (slot.over and 0.92 or 0.72)

          if isSel then
            widgets.drawBorder(root, 2, slot.y, cw, rowH - 1, th.accentBright, 1)
          end

          local rowColor = (type(row) == "table" and row.color)
            or (isHeader and th.gold)
            or (isSel and th.textBright)
            or (slot.over and th.textBright or th.text)

          if columns and #columns > 0 then
            local colsData = (type(row) == "table" and (row.cols or row.columns or row)) or { tostring(row) }
            for c, colSpec in ipairs(columns) do
              local clbl = slot.colLabels[c]
              if clbl then
                local val = tostring(colsData[c] or "")
                local mc = colSpec.maxChars or math.max(4, math.floor(((colSpec.width or 100) - 6) / math.max(5.5, fontSize * 0.52)))
                if widgets.displayCols(val) > mc then
                  val = widgets.utf8Truncate(val, mc)
                end
                clbl.setColor((type(row) == "table" and row.colColors and row.colColors[c]) or rowColor)
                clbl.setText(val)
              end
            end
          else
            local text = type(row) == "table" and (row.label or row.text or row.title or row[1] or "") or tostring(row)
            local tx = 6
            if type(row) == "table" and row.swatch ~= nil then
              slot.sw.visible = true
              slot.sw.image = string.format("color:%06x", row.swatch & 0xFFFFFF)
              slot.sw.imageFits = true
              tx = 22
            else
              slot.sw.visible = false
            end
            slot.colLabels[1].clip.x = tx
            local mc = opts.maxChars or math.max(4, math.floor((cw - tx - 4) / math.max(5.5, fontSize * 0.52)))
            if widgets.displayCols(text) > mc then
              text = widgets.utf8Truncate(text, mc)
            end
            slot.colLabels[1].setColor(rowColor)
            slot.colLabels[1].setText(text)
          end
        else
          slot.bg.visible = false
          slot.sw.visible = false
          for _, clbl in ipairs(slot.colLabels) do
            clbl.setText("")
          end
        end
      end
    end
  end

  local function scrollBy(delta)
    local maxOff = math.max(0, #self.rows - visCount)
    local nextOff = math.max(0, math.min(maxOff, self.scrollOffset + delta))
    if nextOff ~= self.scrollOffset then
      self.scrollOffset = nextOff
      refresh()
    end
  end

  for r = 1, visCount do
    local ry = 2 + (r - 1) * rowH
    local rBg = widgets.rect(root, 2, ry, w - 4, rowH - 1, th.bg, 0.75, 20 + r)
    local rSw = widgets.rect(root, 6, ry + 4, 12, rowH - 9, th.accent, 1.0, 120 + r * 16)
    rSw.visible = false
    local colLabels = {}
    if columns and #columns > 0 then
      local cx = 6
      for c, colSpec in ipairs(columns) do
        colLabels[c] = widgets.label(root, "", cx + (colSpec.left or 0), ry, {
          size = colSpec.fontSize or fontSize,
          boxHeight = rowH,
          color = th.text,
          depth = 121 + r * 16 + c,
        })
        cx = cx + (colSpec.width or 100)
      end
    else
      colLabels[1] = widgets.label(root, "", 6, ry, {
        size = fontSize,
        boxHeight = rowH,
        color = th.text,
        depth = 121 + r * 16,
      })
    end
    local rHit = widgets.rect(root, 2, ry, w - 4, rowH, 0x000000, 0.001, 134 + r * 16)
    local slot = { y = ry, bg = rBg, sw = rSw, colLabels = colLabels, hit = rHit, over = false, idx = r }
    slots[r] = slot

    rHit:on("enter", function()
      if self.enabled and slot.idx <= #self.rows then
        slot.over = true
        refresh()
      end
    end)
    rHit:on("leave", function()
      slot.over = false
      refresh()
    end)
    rHit:on("press", function()
      if not self.enabled or slot.idx > #self.rows then
        return
      end
      local row = self.rows[slot.idx]
      if type(row) == "table" and (row.isHeader or row.disabled) then
        return
      end
      local nowMs = ui.time()
      local isDouble = (self.lastClickIdx == slot.idx) and ((nowMs - self.lastClickTime) <= 420)
      self.lastClickIdx = slot.idx
      self.lastClickTime = nowMs

      local prev = self.selectedIndex
      self.selectedIndex = slot.idx
      widgets.playSound("Gui_ShellListboxClick", "GuiShellListboxClick")
      refresh()
      if opts.onSelect and (slot.idx ~= prev or opts.alwaysFireSelect) then
        opts.onSelect(slot.idx, row)
      end
      if isDouble and opts.onDoubleClick then
        opts.onDoubleClick(slot.idx, row)
      end
    end)
    rHit:on("wheel", function(_, notches)
      scrollBy(notches > 0 and -1 or 1)
    end)
  end

  sbUp:on("press", function()
    if self.enabled then
      scrollBy(-1)
    end
  end)
  sbDn:on("press", function()
    if self.enabled then
      scrollBy(1)
    end
  end)
  sbTrack:on("press", function()
    if not self.enabled or #self.rows <= visCount then
      return
    end
    local _, wy0, _, wy1 = sbTrack:bounds()
    local _, my = ui.mouse()
    if wy0 and wy1 > wy0 then
      local frac = math.max(0, math.min(1, (my - wy0) / (wy1 - wy0)))
      self.scrollOffset = math.floor(frac * (#self.rows - visCount) + 0.5)
      refresh()
    end
  end)
  sbTrack:on("wheel", function(_, notches)
    scrollBy(notches > 0 and -1 or 1)
  end)

  function self:setItems(rows, selIdx)
    self.rows = {}
    for i, r in ipairs(rows or {}) do
      self.rows[i] = r
    end
    local maxOff = math.max(0, #self.rows - visCount)
    self.scrollOffset = math.min(self.scrollOffset, maxOff)
    if selIdx ~= nil then
      if selIdx >= 1 and selIdx <= #self.rows then
        self.selectedIndex = selIdx
      else
        self.selectedIndex = nil
      end
    elseif self.selectedIndex and self.selectedIndex > #self.rows then
      self.selectedIndex = #self.rows > 0 and #self.rows or nil
    end
    if self.selectedIndex then
      self:scrollTo(self.selectedIndex)
    else
      refresh()
    end
  end

  function self:select(idx)
    if idx == nil or (idx >= 1 and idx <= #self.rows) then
      self.selectedIndex = idx
      if idx then
        self:scrollTo(idx)
      else
        refresh()
      end
    end
  end

  function self:scrollTo(idx)
    if not idx or idx < 1 or idx > #self.rows then
      refresh()
      return
    end
    if idx - 1 < self.scrollOffset then
      self.scrollOffset = idx - 1
    elseif idx > self.scrollOffset + visCount then
      self.scrollOffset = idx - visCount
    end
    refresh()
  end

  function self:selected()
    return self.selectedIndex
  end

  function self:selectedItem()
    return self.selectedIndex and self.rows[self.selectedIndex] or nil
  end

  function self:count()
    return #self.rows
  end

  function self:setEnabled(on)
    self.enabled = on and true or false
    refresh()
  end

  function self:setVisible(on)
    if root.alive then
      root.visible = on and true or false
    end
  end

  self.refresh = refresh
  refresh()
  return self
end

-- --- TextEntry (keyboard input field) --------------------------------------------------------------

local function keyToChar(name, shift, caps)
  if #name == 1 and name:match("%a") then
    local upper = (shift and not caps) or (caps and not shift)
    return upper and name:upper() or name:lower()
  end
  if #name == 1 and name:match("%d") then
    if shift then
      local shifted = { ["1"] = "!", ["2"] = "@", ["3"] = "#", ["4"] = "$", ["5"] = "%",
                        ["8"] = "*", ["9"] = "(", ["0"] = ")" }
      return shifted[name]
    end
    return name
  end
  local np = name:match("^NUMPAD(%d)$")
  if np then
    return np
  end
  if name == "SPACE" then
    return " "
  elseif name == "MINUS" or name == "NUMPADMINUS" then
    return shift and "_" or "-"
  elseif name == "PERIOD" or name == "NUMPADPERIOD" then
    return shift and ":" or "."
  elseif name == "SEMICOLON" then
    return shift and ":" or ";"
  elseif name == "SLASH" or name == "NUMPADSLASH" then
    return "/"
  end
  return nil
end

function widgets.textinput(holder, initialText, onChange, opts)
  opts = opts or {}
  local m = opts.rect or widgets.measureGadget(holder, 180, 24)
  if not m then
    return nil
  end
  local th = widgets.theme()
  local root = widgets.container(m.parent, opts.name, m.x, m.y, opts.depth)
  if not root then
    return nil
  end

  local w, h = math.max(40, m.w), math.max(18, m.h)
  local fontSize = opts.fontSize or math.min(14, math.max(12, math.floor(h * 0.56)))
  local bg = widgets.rect(root, 0, 0, w, h, th.bg, 0.96, 1)
  local lbl = widgets.label(root, "", 6, 0, {
    size = fontSize,
    boxHeight = h,
    color = th.textBright,
    depth = 2,
  })
  local hit = widgets.rect(root, 0, 0, w, h, 0x000000, 0.001, 10)

  local self = {
    clip = root,
    val = tostring(initialText or ""),
    maxLength = opts.maxLength or 48,
    focused = false,
    enabled = opts.enabled ~= false,
    over = false,
    watchId = nil,
  }

  local function render()
    if not root.alive then
      return
    end
    root:clearLines()
    local bcol = not self.enabled and th.borderDim
      or (self.focused and th.borderFocus or (self.over and th.accentBright or th.border))
    widgets.drawBorder(root, 0, 0, w, h, bcol, self.focused and 1.5 or 1)
    bg.alpha = self.enabled and 0.96 or 0.5

    local shown = self.val
    local maxVis = math.max(4, math.floor((w - 14) / math.max(6, fontSize * 0.56)))
    if #shown > maxVis then
      shown = shown:sub(#shown - maxVis + 1)
    end
    if self.focused then
      lbl.setColor(th.textBright)
      lbl.setText(shown .. "|")
    elseif shown == "" and opts.placeholder then
      lbl.setColor(th.textDim)
      lbl.setText(widgets.str(opts.placeholder))
    else
      lbl.setColor(self.enabled and th.text or th.textDim)
      lbl.setText(shown)
    end
  end

  function self:focus(on)
    local want = (on and self.enabled) and true or false
    if want and m.screenName then
      local list = screenTextInputs[string.lower(m.screenName)] or {}
      for _, other in ipairs(list) do
        if other ~= self and other.focused then
          other.focused = false
          other:refresh()
        end
      end
    end
    self.focused = want
    render()
  end

  self.refresh = render

  if hit then
    hit:on("enter", function()
      if self.enabled then
        self.over = true
        render()
      end
    end)
    hit:on("leave", function()
      self.over = false
      render()
    end)
    hit:on("press", function()
      if self.enabled then
        self:focus(true)
      end
    end)
  end

  self.watchId = ui.watchPress(function(overObj)
    if not self.focused then
      return
    end
    local cur = overObj
    while cur and cur.alive do
      if cur == root then
        return
      end
      cur = cur.parent
    end
    self:focus(false)
  end)

  function self:onKey(key, down, repeated, shift, caps)
    if not self.focused or not self.enabled then
      return false
    end
    if not down then
      return true
    end
    if key == "ESC" or key == "ESCAPE" then
      self:focus(false)
      return true
    elseif key == "ENTER" or key == "RETURN" or key == "NUMPADENTER" then
      if opts.onEnter then
        opts.onEnter(self.val)
      end
      return true
    elseif key == "BACKSPACE" then
      if #self.val > 0 then
        self.val = widgets.utf8Backspace(self.val)
        render()
        if onChange then
          onChange(self.val)
        end
      end
      return true
    end
    local ch = keyToChar(key, shift, caps)
    if ch and #self.val < self.maxLength then
      self.val = self.val .. ch
      render()
      if onChange then
        onChange(self.val)
      end
    end
    return true
  end

  function self:text()
    return self.val
  end

  function self:setText(s)
    self.val = widgets.utf8Truncate(tostring(s or ""), self.maxLength, "")
    render()
  end

  function self:hasFocus()
    return self.focused
  end

  function self:setEnabled(on)
    self.enabled = on and true or false
    if not self.enabled then
      self.focused = false
    end
    render()
  end

  function self:setVisible(on)
    if not on then
      self.focused = false
    end
    if root.alive then
      root.visible = on and true or false
    end
  end

  function self:destroy()
    if self.watchId then
      ui.cancel(self.watchId)
      self.watchId = nil
    end
    if root.alive then
      root:remove()
    end
  end

  if m.screenName then
    local sk = string.lower(m.screenName)
    if not screenTextInputs[sk] then
      screenTextInputs[sk] = {}
    end
    table.insert(screenTextInputs[sk], self)
  end

  render()
  return self
end

function widgets.dispatchKey(screen, key, down, repeated, shift, caps)
  if activeDropdown and down and (key == "ESC" or key == "ESCAPE") then
    activeDropdown:close(false)
    return true
  end
  local sk = screen and screen.screen and string.lower(screen.screen) or nil
  if sk and screenTextInputs[sk] then
    for _, field in ipairs(screenTextInputs[sk]) do
      if field.clip and field.clip.alive and field:onKey(key, down, repeated, shift, caps) then
        return true
      end
    end
  end
  return false
end

return widgets
