-- shell/options.lua -- OpenCNC (R7.7): the settings (feg_m_optionsSettings, Red Alert 3's options screen: SETTINGS), the
-- controller of the screen "options" (the main menu's OPTIONS > Settings).
--
-- The screen, and what its class (feg_m_optionsSettings) did, done here with the game's settings (game.options(): the
-- engine's Options.ini and what it changes, GameClient/RA3Options.h; the original asked the game for GFX_SETTING,
-- AUDIO_SETTING and GAME_SETTING and told it %SetGraphicsSetting, %SetAudioSetting, %SetGameSetting, then
-- %Save...Settings or %Cancel...Settings): everything is in "screenMC":
-- - five tabs, std_MouseButtons with this screen's tabButtonContentClip ("gfxButton", "audioButton", "hotkeysButton",
--   "networkButton", "generalButton"; the one chosen selected), each showing its panel ("gfxPanel", "audioPanel",
--   "hotkeysPanel", "networkPanel", "generalPanel"; the others hidden). The hotkeys and the network are not in the game
--   yet: their tabs are disabled (as the original's public beta did for its hotkeys).
-- - Graphics: drop-down menus "resolution", "presets", "antialiasing", "terrainDetail", "waterDetail", "modelDetail",
--   "textureQuality", "shaderDetail", "vfxDetail", "shadowDetail", "controlVSync", the slider "brightness". A preset
--   chosen sets the details; a detail changed makes the preset Custom (the original refreshed them when the game said
--   FE_OPTIONS_REFRESH_GRAPHICS_CONTROLS).
-- - Audio: sliders "music", "soundFX", "voice", "ambient", "movie" (heard at once, as the original's drag updates),
--   the check box "highQuality"; voice over IP ("voipEnable" off, so "voipReceive", "voipTransmit", "voipBoost",
--   "voipVoiceActivated", "voipPushToTalk", "voiceCalibrationButton" disabled, as the original did).
-- - General (the control options): sliders "mouseSensitivity", "tooltipDelay", check boxes "classicMouse" (Red Alert
--   3's alternate mouse: the left button gives orders), "subtitles"; "gameVersion" the game's version; the SecuROM
--   deauthorization hidden (SHOULD_SHOW_DEAUTHORIZE = 0).
-- - BACK ("cancelButton": the changes given up; the original asked first, %ConfirmCancelAllSettings: not yet),
--   DEFAULT ("defaultButton": the tab's settings to the defaults), CONFIRM ("doneButton": saved, in effect); both then
--   go back to the main menu.
-- What the engine has nothing for (terrain and model detail, the ambient and movie volumes, high quality audio) is
-- shown disabled.
--
-- For scripts (tests): options.controls() -> { [id] = control (a menu, slider or check box) }, options.panel() -> the
-- tab shown ("graphics", "audio", "general"), options.tab(name) shows a tab, options.buttons() -> { tabs = { name =
-- button }, back, default, confirm }, options.SETTINGS (the controls' holders by setting).

local ui = require("ui")
local button = require("cafe.button")
local checkbox = require("cafe.checkbox")
local dropdown = require("cafe.dropdown")
local slider = require("cafe.slider")
local radio = require("cafe.radio")

local options = {}

local SCREEN = "feg_m_optionssettings"
local TAB_CONTENT = SCREEN .. ":tabButtonContentClip"
-- the tabs: their buttons, panels, the settings' group
local TABS = {
  { name = "graphics", button = "gfxButton", panel = "gfxPanel", label = "$GraphicsTab" },
  { name = "audio", button = "audioButton", panel = "audioPanel", label = "$AudioTab" },
  { name = "hotkeys", button = "hotkeysButton", panel = "hotkeysPanel", label = "$HotkeysTab", disabled = true },
  { name = "network", button = "networkButton", panel = "networkPanel", label = "$NetworkTab", disabled = true },
  { name = "general", button = "generalButton", panel = "generalPanel", label = "$GeneralTab" },
}
-- the controls: their holders in the panels, the settings
local SETTINGS = {
  { panel = "gfxPanel", holder = "resolution", id = "GFX_RESOLUTION" },
  { panel = "gfxPanel", holder = "presets", id = "GFX_PRESET" },
  { panel = "gfxPanel", holder = "antialiasing", id = "GFX_ANTIALIASING" },
  { panel = "gfxPanel", holder = "terrainDetail", id = "GFX_TERRAIN_DETAIL" },
  { panel = "gfxPanel", holder = "waterDetail", id = "GFX_WATER_DETAIL" },
  { panel = "gfxPanel", holder = "modelDetail", id = "GFX_MODEL_DETAIL" },
  { panel = "gfxPanel", holder = "textureQuality", id = "GFX_TEXTURE_QUALITY" },
  { panel = "gfxPanel", holder = "brightness", id = "GFX_BRIGHTNESS_LEVEL" },
  { panel = "gfxPanel", holder = "shaderDetail", id = "GFX_SHADER_DETAIL" },
  { panel = "gfxPanel", holder = "vfxDetail", id = "GFX_VFX_DETAIL" },
  { panel = "gfxPanel", holder = "shadowDetail", id = "GFX_SHADOW_DETAIL" },
  { panel = "gfxPanel", holder = "controlVSync", id = "GFX_CONTROL_VSYNC" },
  { panel = "audioPanel", holder = "music", id = "AUDIO_MUSIC_LEVEL" },
  { panel = "audioPanel", holder = "soundFX", id = "AUDIO_SOUNDFX_LEVEL" },
  { panel = "audioPanel", holder = "voice", id = "AUDIO_VOICE_LEVEL" },
  { panel = "audioPanel", holder = "ambient", id = "AUDIO_AMBIENT_LEVEL" },
  { panel = "audioPanel", holder = "movie", id = "AUDIO_MOVIE_LEVEL" },
  { panel = "audioPanel", holder = "highQuality", id = "AUDIO_HIGH_AQ" },
  { panel = "audioPanel", holder = "voipEnable", id = "AUDIO_VOIP_ENABLE" },
  { panel = "audioPanel", holder = "voipReceive", id = "AUDIO_VOIP_RECEIVE_LEVEL" },
  { panel = "audioPanel", holder = "voipTransmit", id = "AUDIO_VOIP_TRANSMIT_LEVEL" },
  { panel = "audioPanel", holder = "voipBoost", id = "AUDIO_VOIP_BOOST_MIC_GAIN" },
  { panel = "generalPanel", holder = "mouseSensitivity", id = "GAME_MOUSE_SENSITIVITY" },
  { panel = "generalPanel", holder = "tooltipDelay", id = "GAME_TOOLTIP_DELAY" },
  { panel = "generalPanel", holder = "classicMouse", id = "GAME_CLASSIC_MOUSE" },
  { panel = "generalPanel", holder = "subtitles", id = "GAME_SHOW_SUBTITLES" },
}
options.SETTINGS = SETTINGS
local SLIDER_STEP = 5	-- (the class's setIndexInfo(false, 5, false))

local s = nil

local function labelOf(text)
  if not text then
    return ""
  end
  if text:find(":") then
    return ui.string(text) or text
  end
  return text
end

-- every control to its setting's value (and enabled as the setting says)
local function refresh()
  local all = game.options()
  s.settings = all
  for _, def in ipairs(SETTINGS) do
    local c = s.controls[def.id]
    local st = all[def.id]
    if c and st then
      s.refreshing = true
      if st.kind == "list" then
        c:select(st.value)
        c:enable(st.enabled)
      elseif st.kind == "slider" then
        c:setRange(st.min, st.max, st.value)
        c:enable(st.enabled)
      else
        c:set(st.value == 1)
        c:enable(st.enabled)
      end
      s.refreshing = false
    end
  end
end

local function changed(id, value)
  if s.refreshing then
    return
  end
  game.setOption(id, value)
  if id:find("^GFX_") then
    refresh()	-- (a preset sets the details; a detail makes the preset Custom)
  end
end

local function makeControl(def, st)
  local panel = s.screenMC:child(def.panel)
  local holder = panel and panel:child(def.holder)
  if not holder then
    return nil
  end
  if st.kind == "list" then
    local menu = dropdown.new(holder, {
      onChange = function(_, index)
        changed(def.id, index)
      end,
    })
    if menu then
      local shown = {}
      for i, l in ipairs(st.labels or {}) do
        shown[i] = labelOf(l)
      end
      menu:setData(shown)
    end
    return menu
  elseif st.kind == "slider" then
    return slider.new(holder, {
      min = st.min, max = st.max, value = st.value, step = SLIDER_STEP,
      onChange = function(_, v)
        changed(def.id, v)
      end,
      onDrag = function(_, v)
        if def.id:find("^AUDIO_") then
          changed(def.id, v)	-- (heard as it is dragged: %SetAudioSettingDragUpdate)
        end
      end,
    })
  else
    return checkbox.new(holder, function(_, on)
      changed(def.id, on and 1 or 0)
    end)
  end
end

local function showTab(name)
  s.tab = name
  for _, t in ipairs(TABS) do
    local panel = s.screenMC:child(t.panel)
    if panel then
      panel.visible = t.name == name
    end
    local b = s.tabs[t.name]
    if b then
      b:setSelected(t.name == name)
    end
  end
  for _, c in pairs(s.controls) do
    if c.close then
      c:close(true)
    end
  end
end

local function back(save)
  local shell = require("shell.shell")
  if save then
    game.saveOptions()
  else
    game.cancelOptions()
  end
  shell.go("main")
end

function options.onShow(screen)
  s = { screen = screen, controls = {}, tabs = {} }
  s.screenMC = screen:child("screenMC") or screen
  local shell = require("shell.shell")
  shell.title(screen)
  if s.screenMC ~= screen then
    shell.title(s.screenMC)
  end
  local all = game.options(true)
  s.settings = all
  for _, def in ipairs(SETTINGS) do
    local st = all[def.id]
    if st then
      s.controls[def.id] = makeControl(def, st)
    end
  end
  -- the tabs
  for _, t in ipairs(TABS) do
    local b = button.make(s.screenMC:child(t.button), t.label, function()
      showTab(t.name)
    end, { content = TAB_CONTENT, selectable = true, click = "GuiShellMinorSelection", rollover = "" })
    if b then
      s.tabs[t.name] = b
      if t.disabled then
        b:enable(false)
      end
    end
  end
  -- the bottom
  s.back = button.make(s.screenMC:child("cancelButton"), "$Cancel", function()
    back(false)
  end)
  s.default = button.make(s.screenMC:child("defaultButton"), "$DefaultBttn", function()
    game.defaultOptions(s.tab)
    refresh()
  end)
  s.confirm = button.make(s.screenMC:child("doneButton"), "$DONE", function()
    back(true)
  end)
  -- voice over IP: off (the check box disabled), so its controls are too; the calibration's bar empty
  local audio = s.screenMC:child("audioPanel")
  if audio then
    local group = radio.group()
    for _, name in ipairs({ "voipVoiceActivated", "voipPushToTalk" }) do
      local b = group:add(audio:child(name))
      if b then
        b:enable(false)
      end
    end
    local calibrate = button.make(audio:child("voiceCalibrationButton"), "$GUI:VOICE_CALIBRATION_START")
    if calibrate then
      calibrate:enable(false)
    end
    local bar = audio:child("voiceCalibrationBar")
    if bar then
      bar.visible = false
    end
  end
  -- the general panel: the version; no deauthorization
  local general = s.screenMC:child("generalPanel")
  if general then
    local version = general:child("gameVersion")
    if version and version.kind == "text" then
      version.text = (game.version() or "") .. "&Outline"
    end
    for _, name in ipairs({ "securomDeauthorizeButton", "securomDeauthorizeLabel" }) do
      local o = general:child(name)
      if o then
        o.visible = false
      end
    end
  end
  refresh()
  showTab("graphics")
end

function options.onHide(screen)
  if s then
    for _, c in pairs(s.controls) do
      if c.close then
        c:close(true)
      end
    end
  end
  s = nil
end

function options.controls()
  return s and s.controls or {}
end

function options.panel()
  return s and s.tab
end

function options.tab(name)
  if s then
    showTab(name)
    return true
  end
  return false
end

function options.buttons()
  return s and { tabs = s.tabs, back = s.back, default = s.default, confirm = s.confirm } or {}
end

options.SCREEN = SCREEN

return options
