-- cnc3/options.lua -- Unified C&C3: Tiberium Wars ("cc3") & Kane's Wrath ("kw") Options / Settings controller.
--
-- Supports all 5 `Options.MainTabs` tabs:
--   1. Graphics (`_graphics`) -- Resolution, Brightness, Master Quality Preset + 10 Advanced Detail controls
--   2. Audio    (`_audio`)    -- Music, SFX, Voice, Ambient, Movie, High Audio Quality, VoIP controls
--   3. Controls (`_controls`) -- Loads `customhotkeys` into `CustomHotkeyLoader` and delegates to `cnc3.hotkeys`
--   4. Network  (`_network`)  -- Online IP ComboBox, Port Number TextEntry, Send Delay CheckBox, Refresh NAT
--   5. Game     (`_game`)     -- Scroll Rate / Mouse Sensitivity, Tooltip Delay, KW `$MouseSetup` vs CC3 Special Edition, Ticker

local ui = require("ui")
local widgets = require("cnc3.widgets")
local dialogs = require("cnc3.dialogs")
local shell = require("cnc3.shell")
local hotkeys = require("cnc3.hotkeys")

local options = {}

local TABS = {
  { id = "graphics", index = 1, btn = "Graphics", frame = "_graphics", group = "graphics", label = "$GraphicsTab",
    aliases = { "graphics", "_graphics", "gfx" } },
  { id = "audio",    index = 2, btn = "Audio",    frame = "_audio",    group = "audio",    label = "$AudioTab",
    aliases = { "audio", "_audio", "sound" } },
  { id = "controls", index = 3, btn = "Controls", frame = "_controls", group = "hotkeys",  label = "$HotkeysTab",
    aliases = { "controls", "_controls", "hotkeys", "_hotkeys" } },
  { id = "network",  index = 4, btn = "Network",  frame = "_network",  group = "network",  label = "$NetworkTab",
    aliases = { "network", "_network", "net" } },
  { id = "game",     index = 5, btn = "Game",     frame = "_game",     group = "general",  label = "$GeneralTab",
    aliases = { "game", "_game", "general", "_general" } },
}

-- Discrete Graphics Sliders inside `Options.GraphicsOptions` (depths 35..55):
-- Master preset (`ParentSlider1`, depth 53) + 5 left-column & 5 right-column advanced LOD rows.
local DISCRETE_GFX_ROWS = {
  { depth = 53, clip = "ParentSlider1", setting = "GFX_PRESET",          master = true,
    keys = { "APT:MasterOption0" },                         fallback = "Graphic Detail" },
  { depth = 35, clip = nil,             setting = "GFX_MODEL_DETAIL",    master = false,
    keys = { "APT:AdvancedOption_ModelLOD" },               fallback = "Model Detail" },
  { depth = 37, clip = "TerrainSlider", setting = "GFX_TERRAIN_DETAIL",  master = false,
    keys = { "APT:AdvancedOption_TerrainLOD" },             fallback = "Terrain Detail" },
  { depth = 39, clip = nil,             setting = "GFX_WATER_DETAIL",    master = false,
    keys = { "APT:AdvancedOption_WaterLOD" },               fallback = "Water Detail" },
  { depth = 41, clip = nil,             setting = "GFX_VFX_DETAIL",      master = false,
    keys = { "APT:AdvancedOption_EffectsLOD" },             fallback = "FX Detail" },
  { depth = 43, clip = nil,             setting = "GFX_ANIMATION_DETAIL",master = false,
    keys = { "APT:AdvancedOption_AnimationLOD" },           fallback = "Animation Detail" },
  { depth = 45, clip = "ShaderSlider",  setting = "GFX_SHADER_DETAIL",   master = false,
    keys = { "APT:AdvancedOption_ShaderLOD" },              fallback = "Shader Detail" },
  { depth = 47, clip = nil,             setting = "GFX_TEXTURE_QUALITY", master = false,
    keys = { "APT:AdvancedOption_TextureQualityLOD" },      fallback = "Texture Quality" },
  { depth = 49, clip = "ShadowSlider",  setting = "GFX_SHADOW_DETAIL",   master = false,
    keys = { "APT:AdvancedOption_ShadowLOD" },              fallback = "Shadow" },
  { depth = 51, clip = nil,             setting = "GFX_CONTROL_VSYNC",   master = false,
    keys = { "APT:ControlVSync", "APT:AdvancedOption_DecalLOD" }, fallback = "VSync" },
  { depth = 55, clip = nil,             setting = "GFX_ANTIALIASING",    master = false,
    keys = { "APT:AdvancedOption_AntiAliasingLOD" },        fallback = "Anti-Aliasing" },
}

local s = nil

local function tr(candidates, fallback)
  if type(candidates) == "string" then
    return widgets.str(candidates, fallback)
  end
  for _, k in ipairs(candidates or {}) do
    local clean = k:gsub("^%$", "")
    local got = ui.string(clean)
    if got and got ~= "" then
      return (got:gsub("[\r\n]+$", ""))
    end
  end
  if candidates and candidates[1] then
    return widgets.str(candidates[1], fallback)
  end
  return fallback or ""
end

local function translateOptionLabel(lbl)
  if not lbl or lbl == "" then
    return ""
  end
  if lbl:find(":", 1, true) or lbl:sub(1, 1) == "$" then
    return widgets.str(lbl, lbl)
  end
  return lbl
end

local function localizeStaticTexts(clip, overrides, maxDepth)
  if not clip or not clip.alive then
    return
  end
  local limit = maxDepth or 5
  if clip.kind == "text" then
    local raw = (clip.text or ""):gsub("[\r\n]+$", "")
    if overrides and overrides[raw] ~= nil then
      clip.text = overrides[raw]
    elseif raw:sub(1, 1) == "$" then
      clip.text = widgets.str(raw)
    end
    return
  end
  if limit <= 0 or clip.kind ~= "movieclip" then
    return
  end
  if (clip.frames or 1) == 2 and clip.playing then
    clip:gotoAndStop(1)
  end
  for _, ch in ipairs(clip:children()) do
    localizeStaticTexts(ch, overrides, limit - 1)
  end
end

-- Set both foreground and drop-shadow `m_label` text fields inside an options `*Frame` clip (`char 78`)
local function setNamedFrameLabel(panel, frameName, candidates, fallback)
  if not panel or not panel.alive then
    return
  end
  local fc = panel:child(frameName)
  if not fc or not fc.alive then
    return
  end
  local resolved = tr(candidates, fallback)
  for _, ch in ipairs(fc:children()) do
    if ch.kind == "text" then
      ch.text = resolved
    end
  end
end

local function trackClip(clip)
  if s and clip and clip.alive then
    table.insert(s.tabDynamicClips, clip)
  end
  return clip
end

local function trackTextInput(field)
  if s and field then
    table.insert(s.tabTextInputs, field)
  end
  return field
end

local function cleanupActiveTabWidgets()
  if not s then
    return
  end
  widgets.resetScreenState("options")
  for _, field in ipairs(s.tabTextInputs or {}) do
    if field and field.destroy then
      field:destroy()
    end
  end
  for _, clip in ipairs(s.tabDynamicClips or {}) do
    if clip and clip.alive then
      clip:remove()
    end
  end
  s.tabTextInputs = {}
  s.tabDynamicClips = {}
  s.tabControls = {}
  s.discreteRefreshers = {}
end

local function findActiveTabPanel(optsClip, preferredName)
  if not optsClip or not optsClip.alive then
    return nil
  end
  if preferredName then
    local named = optsClip:child(preferredName)
    if named and named.alive then
      return named
    end
  end
  for _, ch in ipairs(optsClip:children()) do
    if ch.kind == "movieclip" and ch.depth == 1 then
      return ch
    end
  end
  return nil
end

local function findChildByDepth(parent, wantDepth, fallbackName)
  if not parent or not parent.alive then
    return nil
  end
  if fallbackName then
    local named = parent:child(fallbackName)
    if named and named.alive then
      return named
    end
  end
  for _, ch in ipairs(parent:children()) do
    if ch.depth == wantDepth then
      return ch
    end
  end
  return nil
end

local function refreshCurrentTabValues()
  if not s then
    return
  end
  s.allOptions = game.options()
  s.refreshing = true
  for id, entry in pairs(s.tabControls or {}) do
    local st = s.allOptions[id]
    local ctrl = entry.widget
    if st and ctrl then
      if entry.kind == "combo" then
        ctrl:select(st.value)
        ctrl:setEnabled(st.enabled and not entry.locked)
      elseif entry.kind == "slider" then
        ctrl.setRange(st.min or 0, st.max or 100, st.value or 0)
        ctrl.setEnabled(st.enabled and not entry.locked)
      elseif entry.kind == "check" then
        ctrl.setChecked(st.value == 1)
        ctrl.setEnabled(st.enabled and not entry.locked)
      elseif entry.kind == "text" then
        if not ctrl:hasFocus() then
          ctrl:setText(st.text or "")
        end
        ctrl:setEnabled(st.enabled and not entry.locked)
      end
    end
  end
  for _, fn in ipairs(s.discreteRefreshers or {}) do
    fn(s.allOptions)
  end
  s.refreshing = false
end

local function applySettingChange(id, val)
  if not s or s.refreshing then
    return
  end
  game.setOption(id, val)
  if id:find("^GFX_") then
    refreshCurrentTabValues()
  end
end

local function bindCombo(holder, settingId, locked)
  local st = s.allOptions[settingId]
  if not holder or not holder.alive or not st then
    if holder and holder.alive then
      holder.visible = false
    end
    return nil
  end
  local items = {}
  for i, rawLbl in ipairs(st.labels or {}) do
    items[i] = translateOptionLabel(rawLbl)
  end
  local cb = widgets.combobox(holder, items, st.value or 1, function(idx)
    applySettingChange(settingId, idx)
  end, { enabled = st.enabled and not locked })
  if cb then
    trackClip(cb.clip)
    s.tabControls[settingId] = { kind = "combo", widget = cb, locked = locked }
  end
  return cb
end

local function bindSlider(holder, settingId, liveAudio, locked)
  local st = s.allOptions[settingId]
  if not holder or not holder.alive or not st then
    if holder and holder.alive then
      holder.visible = false
    end
    return nil
  end
  local sl = widgets.slider(holder, st.min or 0, st.max or 100, st.value or 0, function(v)
    applySettingChange(settingId, v)
  end, {
    step = st.step or 5,
    enabled = st.enabled and not locked,
    liveChange = true,
    onDrag = liveAudio and function(v)
      applySettingChange(settingId, v)
    end or nil,
  })
  if sl then
    trackClip(sl.clip)
    s.tabControls[settingId] = { kind = "slider", widget = sl, locked = locked }
  end
  return sl
end

local function bindCheckbox(holder, settingId, locked)
  local st = s.allOptions[settingId]
  if not holder or not holder.alive then
    return nil
  end
  if not st then
    local dummy = widgets.checkbox(holder, false, nil, { enabled = false })
    if dummy then
      trackClip(dummy.clip)
    end
    return dummy
  end
  local chk = widgets.checkbox(holder, st.value == 1, function(on)
    applySettingChange(settingId, on and 1 or 0)
  end, { enabled = st.enabled and not locked })
  if chk then
    trackClip(chk.clip)
    s.tabControls[settingId] = { kind = "check", widget = chk, locked = locked }
  end
  return chk
end

-- Build a native-style C&C3 / KW discrete graphics slider row inside `char 118`
local function buildDiscreteGraphicsRow(gfxPanel, spec, locked)
  local rowClip = findChildByDepth(gfxPanel, spec.depth, spec.clip)
  if not rowClip or not rowClip.alive then
    return
  end
  rowClip:gotoAndStop(10) -- `_active`
  for _, ch in ipairs(rowClip:children()) do
    ch.visible = false
    ch.enabled = false
  end

  if locked then
    return
  end

  local exportSym = spec.master and "options:GraphicsSliderContent2" or "options:GraphicsSliderContent1"
  local content = rowClip:attach(exportSym, "cnc3_gfx_content", 20)
  if content then
    trackClip(content)
    content:gotoAndStop(1) -- stop 2-frame CurrentOption flicker!
  end

  local titleText = tr(spec.keys, spec.fallback)
  local optNameClip = content and content:child("OptionName")
  if optNameClip then
    widgets.setText(optNameClip, titleText)
  end

  local curOptClip = content and content:child("CurrentOption")
  local btnZone = content and content:child("ButtonZone")
  local zoneX, zoneY, zoneW, zoneH = spec.master and 280 or 202, 2, spec.master and 144 or 104, spec.master and 20 or 16
  if btnZone and btnZone.alive then
    local x0, y0, x1, y1 = btnZone:localBounds()
    if x0 and x1 and (x1 - x0) > 10 then
      zoneX, zoneY, zoneW, zoneH = x0, y0, x1 - x0, math.max(14, y1 - y0)
    end
    btnZone.visible = false
    btnZone.enabled = false
  end

  local parentForPips = content or rowClip
  local pipRoot = widgets.container(parentForPips, "pips_" .. spec.setting, zoneX, zoneY, 40)
  if not pipRoot then
    return
  end
  trackClip(pipRoot)

  local th = widgets.theme()
  local stInit = s.allOptions[spec.setting]
  local labels = (stInit and stInit.labels) or {}
  -- For `GFX_PRESET`, the final entry ("Custom") is an automatic indicator rather than a preset pip button
  local pipCount = #labels
  if spec.setting == "GFX_PRESET" and pipCount > 1 then
    pipCount = pipCount - 1
  end
  pipCount = math.max(1, pipCount)

  local gap = 3
  local pipW = math.max(8, math.floor((zoneW - gap * (pipCount - 1)) / pipCount))
  local pipH = math.max(12, math.min(18, zoneH))
  local pipY = math.max(0, math.floor((zoneH - pipH) * 0.5))
  local pips = {}

  for i = 1, pipCount do
    local px = (i - 1) * (pipW + gap)
    local fill = widgets.rect(pipRoot, px, pipY, pipW, pipH, th.track, 0.92, i * 3)
    local hit = widgets.rect(pipRoot, px, pipY, pipW, pipH, 0x000000, 0.001, i * 3 + 1)
    local pip = { idx = i, x = px, fill = fill, hit = hit, over = false }
    pips[i] = pip

    if hit then
      hit:on("enter", function()
        local curSt = s and s.allOptions and s.allOptions[spec.setting]
        if curSt and curSt.enabled then
          pip.over = true
          widgets.playSound("Gui_ShellButtonHover", "GuiShellButtonHover")
          if s and s.refreshDiscreteRow then
            s.refreshDiscreteRow(spec.setting)
          end
        end
      end)
      hit:on("leave", function()
        pip.over = false
        if s and s.refreshDiscreteRow then
          s.refreshDiscreteRow(spec.setting)
        end
      end)
      hit:on("click", function()
        local curSt = s and s.allOptions and s.allOptions[spec.setting]
        if not curSt or not curSt.enabled then
          return
        end
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        applySettingChange(spec.setting, i)
      end)
    end
  end

  local function renderRow(allOpts)
    if not pipRoot.alive then
      return
    end
    local st = allOpts and allOpts[spec.setting]
    local val = (st and st.value) or 1
    local en = st and st.enabled or false
    local curLabels = (st and st.labels) or labels
    local valText = translateOptionLabel(curLabels[val] or "")

    if curOptClip and curOptClip.alive then
      widgets.setText(curOptClip, valText, { color = en and th.textBright or th.textDim })
    end

    pipRoot:clearLines()
    local isCustomPreset = (spec.setting == "GFX_PRESET" and val > pipCount)
    for i, p in ipairs(pips) do
      local lit = (not isCustomPreset) and (i <= val)
      local isCur = (not isCustomPreset) and (i == val)
      local col = th.track
      if p.over and en then
        col = th.gold
      elseif isCur then
        col = th.accentBright
      elseif lit then
        col = th.accent
      elseif isCustomPreset then
        col = th.bgHover
      end
      if p.fill and p.fill.alive then
        p.fill.image = string.format("color:%06x", col & 0xFFFFFF)
        p.fill.imageFits = true
        p.fill.alpha = en and 0.95 or 0.4
      end
      local bcol = not en and th.borderDim or (p.over and th.textBright or (isCur and th.gold or th.border))
      widgets.drawBorder(pipRoot, p.x, pipY, pipW, pipH, bcol, 1)
    end
  end

  s.discreteById = s.discreteById or {}
  s.discreteById[spec.setting] = renderRow
  s.refreshDiscreteRow = function(id)
    local fn = s and s.discreteById and s.discreteById[id]
    if fn then
      fn(s.allOptions)
    end
  end
  table.insert(s.discreteRefreshers, renderRow)
  renderRow(s.allOptions)
end

local function mountGraphicsTab()
  local panel = findActiveTabPanel(s.optsClip, "GraphicsOptions")
  if not panel then
    return
  end
  local inGameLocked = (game.inGame and game.inGame()) and true or false
  if inGameLocked then
    panel:gotoAndStop("_disableSliders")
  else
    panel:gotoAndStop(9) -- settled frame before `_disableSliders`
  end

  localizeStaticTexts(panel)
  setNamedFrameLabel(panel, "ResolutionFrame", { "APT:Resolution", "APT:ResolutionR" }, "Resolution")
  setNamedFrameLabel(panel, "BrightnessFrame", { "APT:Brightness" }, "Brightness")

  bindCombo(panel:child("Options::Resolution"), "GFX_RESOLUTION", inGameLocked)
  bindSlider(panel:child("Options::Brightness"), "GFX_BRIGHTNESS_LEVEL", false, false)

  s.discreteById = {}
  for _, rowSpec in ipairs(DISCRETE_GFX_ROWS) do
    buildDiscreteGraphicsRow(panel, rowSpec, inGameLocked)
  end
end

local function mountAudioTab()
  local panel = findActiveTabPanel(s.optsClip, "AudioOptions")
  if not panel then
    return
  end
  panel:gotoAndStop(1)
  localizeStaticTexts(panel)

  setNamedFrameLabel(panel, "MusicFrame",    { "APT:Music" },          "Music")
  setNamedFrameLabel(panel, "SfxFrame",      { "APT:SoundFx" },        "Sound FX")
  setNamedFrameLabel(panel, "VoiceFrame",    { "APT:Voice" },          "Voice")
  setNamedFrameLabel(panel, "AmbientFrame",  { "APT:Ambient" },        "Ambient")
  setNamedFrameLabel(panel, "MovieFrame",    { "APT:Movie" },          "Movie")
  setNamedFrameLabel(panel, "ReceiveFrame",  { "APT:ReceiveVolume" },  "Receive Volume")
  setNamedFrameLabel(panel, "TransmitFrame", { "APT:TransmitVolume" }, "Transmit Volume")

  bindSlider(panel:child("Options::MusicVolume"),    "AUDIO_MUSIC_LEVEL",         true,  false)
  bindSlider(panel:child("Options::SoundFxVolume"),  "AUDIO_SOUNDFX_LEVEL",       true,  false)
  bindSlider(panel:child("Options::VoiceVolume"),    "AUDIO_VOICE_LEVEL",         true,  false)
  bindSlider(panel:child("Options::AmbientVolume"),  "AUDIO_AMBIENT_LEVEL",       false, false)
  bindSlider(panel:child("Options::MovieVolume"),    "AUDIO_MOVIE_LEVEL",         false, false)
  bindSlider(panel:child("Options::ReceiveVolume"),  "AUDIO_VOIP_RECEIVE_LEVEL",  false, false)
  bindSlider(panel:child("Options::TransmitVolume"), "AUDIO_VOIP_TRANSMIT_LEVEL", false, false)

  bindCheckbox(panel:child("Options::HighAudioQuality"), "AUDIO_HIGH_AQ",             false)
  bindCheckbox(panel:child("Online::EnabledVoIP"),       "AUDIO_VOIP_ENABLE",         false)
  bindCheckbox(panel:child("Options::BoostMicrophone"),  "AUDIO_VOIP_BOOST_MIC_GAIN", false)

  local radioGrp = panel:child("TalkModeRadioGroup")
  if radioGrp and radioGrp.alive then
    for _, nm in ipairs({ "Choice0", "Choice1", "Choice0Text", "Choice1Text" }) do
      local c = radioGrp:child(nm)
      if c and c.alive then
        c:gotoAndStop("_disabled")
        localizeStaticTexts(c)
      end
    end
  end

  local calBtn = panel:child("Calibrate")
  if calBtn and calBtn.alive then
    widgets.button(calBtn, tr({ "APT:StartTest", "GUI:Voice_Calibration_Start" }, "Start Test"), nil, { enabled = false })
  end

  local stopper = panel:child("VoiceCalibrationStopper")
  if stopper and stopper.alive then
    stopper.visible = false
  end

  local thresh = panel:child("ThresholdAdjuster")
  if thresh and thresh.alive then
    setNamedFrameLabel(thresh, "VoiceLevelFrame", { "APT:VoiceLevel", "APT:VoiceCalibration" }, "Voice Level")
  end
end

local function mountControlsTab()
  if not s.hotkeyLoader or not s.hotkeyLoader.alive then
    return
  end
  s.hotkeyLoader.visible = true
  if not s.hotkeysLoaded then
    s.hotkeyLoader:loadMovie("customhotkeys")
    hotkeys.mount(s.hotkeyLoader, s.screen)
    s.hotkeysLoaded = true
  else
    hotkeys.refresh()
  end
end

local function mountNetworkTab()
  local panel = findActiveTabPanel(s.optsClip, nil)
  if not panel then
    return
  end
  panel:gotoAndStop(1)
  localizeStaticTexts(panel)

  setNamedFrameLabel(panel, "OnlineIpFrame",   { "APT:OnlineIp" },                  "Online IP")
  setNamedFrameLabel(panel, "PortNumberFrame", { "APT:PortNum", "APT:PortNumber" }, "Port Number")

  bindCombo(panel:child("Options::OnlineIp"), "NETWORK_SETTING_IPS", false)

  local portHolder = panel:child("Options::OnlinePortNum")
  local portSt = s.allOptions["NETWORK_SETTING_PORT"]
  if portHolder and portHolder.alive and portSt then
    local field = widgets.textinput(portHolder, portSt.text or "0", function(val)
      local digits = tostring(val or ""):gsub("%D", "")
      if digits ~= val and s and s.portField then
        s.portField:setText(digits)
      end
      if digits ~= "" then
        local num = tonumber(digits)
        if num and num <= 65535 then
          applySettingChange("NETWORK_SETTING_PORT", digits)
        end
      end
    end, {
      maxLength = 5,
      enabled = portSt.enabled,
    })
    s.portField = trackTextInput(field)
    if field then
      s.tabControls["NETWORK_SETTING_PORT"] = { kind = "text", widget = field }
    end
  elseif portHolder and portHolder.alive then
    portHolder.visible = false
  end

  bindCheckbox(panel:child("Options::SendDelay"), "NETWORK_SETTING_SENDDELAY", false)

  local natBtn = panel:child("RefreshNat")
  if natBtn and natBtn.alive then
    widgets.button(natBtn, tr({ "APT:RefreshNat", "APT:OnlineRefresh" }, "Refresh NAT"), nil, { enabled = false })
  end
end

local function mountGameTab()
  local panel = findActiveTabPanel(s.optsClip, nil)
  if not panel then
    return
  end
  panel:gotoAndStop(1)

  local kwMouseLabel = tr({
    "APT:AlternativeMouseSetUp",
    "APT:UseAlternateMouseSetup",
    "APT:MouseSetup",
  }, "Alternate Mouse Setup")

  localizeStaticTexts(panel, {
    ["$MouseSetup"] = kwMouseLabel,
  })

  setNamedFrameLabel(panel, "MouseSensitivityFrame", { "APT:MouseSensitivity", "APT:ScrollSpeed" }, "Scroll Rate")
  setNamedFrameLabel(panel, "ToolTipDelayFrame",     { "APT:ToolTipDelay" },                        "Tool Tip Delay")

  bindSlider(panel:child("Options::MouseSensitivity"), "GAME_MOUSE_SENSITIVITY", false, false)
  bindSlider(panel:child("Options::ToolTipDelay"),     "GAME_TOOLTIP_DELAY",     false, false)

  -- KW vs CC3 difference on `_game` tab (`char 73` containing `Options::EnableSpecialEditionContent`):
  --   KW  -> `$MouseSetup` (Classic/Right-Click Mouse Setup toggle -> `GAME_CLASSIC_MOUSE`), always visible.
  --   CC3 -> `$EnableSpecialEditionContent` (Kane Edition skin toggle), hidden (`_hide`) on non-Kane Edition.
  local seWrapper = findChildByDepth(panel, 2, nil)
  if not (seWrapper and seWrapper:child("Options::EnableSpecialEditionContent")) then
    for _, ch in ipairs(panel:children()) do
      if ch.kind == "movieclip" and ch:child("Options::EnableSpecialEditionContent") then
        seWrapper = ch
        break
      end
    end
  end
  if seWrapper and seWrapper.alive then
    if widgets.isKW() then
      seWrapper:gotoAndStop("_show")
      localizeStaticTexts(seWrapper, { ["$MouseSetup"] = kwMouseLabel })
      bindCheckbox(seWrapper:child("Options::EnableSpecialEditionContent"), "GAME_CLASSIC_MOUSE", false)
    else
      -- CC3: hide Special Edition checkbox clip per `sub7_cc3_frontend_spec.md`
      seWrapper:gotoAndStop("_hide")
      seWrapper.visible = false
    end
  end

  local ticker = panel:child("TickerOptions")
  if ticker and ticker.alive then
    localizeStaticTexts(ticker)
    bindCheckbox(ticker:child("Options::ShowTickerNews"), nil, true)
    bindCheckbox(ticker:child("Options::ShowTickerAds"),  nil, true)
  end
end

local function findTabSpec(indexOrLabel)
  if type(indexOrLabel) == "number" then
    return TABS[indexOrLabel]
  end
  local q = string.lower(tostring(indexOrLabel or "")):gsub("^%s+", ""):gsub("%s+$", "")
  for _, t in ipairs(TABS) do
    if t.id == q or string.lower(t.btn) == q then
      return t
    end
    for _, al in ipairs(t.aliases) do
      if al == q then
        return t
      end
    end
  end
  return nil
end

function options.selectTab(indexOrLabel)
  if not s or not s.optsClip or not s.optsClip.alive then
    return false
  end
  local tab = findTabSpec(indexOrLabel)
  if not tab then
    return false
  end

  if s.activeTab == "controls" and tab.id ~= "controls" and hotkeys.isCapturing() then
    hotkeys.cancelCapture()
  end

  -- Clean up previous tab's dynamic containers & open dropdowns before switching timeline frames!
  cleanupActiveTabWidgets()

  s.activeTab = tab.id
  s.activeTabSpec = tab
  s.allOptions = game.options()

  for id, btn in pairs(s.tabButtons or {}) do
    btn.setSelected(id == tab.id)
  end

  local isControls = (tab.id == "controls")
  if s.hotkeyLoader and s.hotkeyLoader.alive and not isControls then
    s.hotkeyLoader.visible = false
  end
  if s.btnDefaults then
    s.btnDefaults.setVisible(not isControls)
  end
  if s.defaultsFrame and s.defaultsFrame.alive then
    s.defaultsFrame.visible = not isControls
  end

  s.optsClip:gotoAndStop(tab.frame)

  if tab.id == "graphics" then
    mountGraphicsTab()
  elseif tab.id == "audio" then
    mountAudioTab()
  elseif tab.id == "controls" then
    mountControlsTab()
  elseif tab.id == "network" then
    mountNetworkTab()
  elseif tab.id == "game" then
    mountGameTab()
  end

  return true
end

local function closeOptions(saveChanges)
  local onBack = s and s.onBack
  if saveChanges then
    game.saveOptions()
    hotkeys.finish(true)
  else
    game.cancelOptions()
    hotkeys.finish(false)
  end
  if onBack then
    onBack(saveChanges)
  else
    shell.back("main")
  end
end

local function onDefaultsClicked()
  if not s or not s.activeTabSpec then
    return
  end
  if s.activeTab == "controls" then
    hotkeys.resetDefaults()
    return
  end
  local group = s.activeTabSpec.group
  dialogs.confirm({
    title = tr({ "APT:ResetSettings", "APT:Defaults" }, "Reset Settings"),
    message = tr({ "APT:ResetOptionsWarning", "APT:CustomHotkeysDefaultsWarning" },
      "Reset settings on this tab to their default values?"),
    onYes = function()
      game.defaultOptions(group)
      if s then
        refreshCurrentTabValues()
      end
    end,
  })
end

function options.onShow(screen, args)
  args = args or {}
  screen:gotoAndStop(4) -- settled `_open` frame where `Options` reaches full alpha=1

  local titleKey = ui.string("APT:Settings") and "$Settings" or "$Options"
  shell.title(screen, titleKey)

  local optsClip = screen:child("Options") or screen
  optsClip.alpha = 1

  s = {
    screen = screen,
    optsClip = optsClip,
    onBack = args.onBack,
    allOptions = game.options(true),
    tabButtons = {},
    tabControls = {},
    tabDynamicClips = {},
    tabTextInputs = {},
    discreteRefreshers = {},
    hotkeyLoader = optsClip:child("CustomHotkeyLoader"),
    hotkeysLoaded = false,
    activeTab = nil,
    activeTabSpec = nil,
    refreshing = false,
  }

  if game.hotKeyEdit then
    game.hotKeyEdit("begin")
  end

  if s.hotkeyLoader and s.hotkeyLoader.alive then
    s.hotkeyLoader.visible = false
  end

  -- Populate `$VersionNum` text on `Options`
  local verStr = (game.version and game.version()) or ""
  for _, ch in ipairs(optsClip:children()) do
    if ch.kind == "text" and (ch.text or ""):find("VersionNum", 1, true) then
      ch.text = verStr
    end
  end

  -- Wire `Options.MainTabs`
  local mainTabs = optsClip:child("MainTabs")
  if mainTabs and mainTabs.alive then
    if (mainTabs.frames or 1) > 1 then
      mainTabs:gotoAndStop(1)
    end
    for _, t in ipairs(TABS) do
      local btnClip = mainTabs:child(t.btn)
      if btnClip and btnClip.alive then
        s.tabButtons[t.id] = widgets.button(btnClip, t.label, function()
          options.selectTab(t.id)
        end)
      end
    end
  end

  -- Wire `Options.MainButtons` (`Defaults`, `Cancel`, `Done` / Accept)
  local mainBtns = optsClip:child("MainButtons")
  if mainBtns and mainBtns.alive then
    s.defaultsFrame = mainBtns:child("DefaultsButtonFrame")
    s.btnDefaults = widgets.button(
      mainBtns:child("Defaults"),
      tr({ "APT:Defaults", "APT:ResetToDefaults" }, "Defaults"),
      onDefaultsClicked
    )
    s.btnCancel = widgets.button(
      mainBtns:child("Cancel"),
      "$Cancel",
      function()
        closeOptions(false)
      end
    )
    s.btnAccept = widgets.button(
      mainBtns:child("Done"),
      tr({ "APT:Accept", "APT:Done" }, "Accept"),
      function()
        closeOptions(true)
      end
    )
  end

  options.selectTab(args.tab or "graphics")
end

function options.onHide()
  cleanupActiveTabWidgets()
  hotkeys.unmount()
  s = nil
end

function options.onKey(screen, key, down, repeated, shift, caps, ctrl, alt)
  if not s then
    return false
  end
  if dialogs.isOpen() then
    return false
  end
  if s.activeTab == "controls" and hotkeys.handleKey(key, down, repeated, shift, caps, ctrl, alt) then
    return true
  end
  if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
    return true
  end
  if down and not repeated and (key == "ESC" or key == "ESCAPE") then
    widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
    closeOptions(false)
    return true
  end
  return false
end

function options.tab(indexOrLabel)
  return options.selectTab(indexOrLabel)
end

function options.panel()
  return s and s.activeTab or nil
end

function options.state()
  return s and {
    tab = s.activeTab,
    isKW = widgets.isKW(),
    hotkeysLoaded = s.hotkeysLoaded,
  } or nil
end

return options
