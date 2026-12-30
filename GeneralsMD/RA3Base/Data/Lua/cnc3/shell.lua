-- cnc3/shell.lua -- Screen manager for C&C3: Tiberium Wars ("cc3") and Kane's Wrath ("kw").

local ui = require("ui")
local widgets = require("cnc3.widgets")
local dialogs = require("cnc3.dialogs")

local shell = {}

local FADE_STEP, FADE_EVERY = 0.34, 24

local function screenDefs()
  local kw = widgets.isKW()
  return {
    main               = { screen = "mainmenu",           module = "cnc3.mainmenu" },
    skirmish           = { screen = "skirmish",           module = "cnc3.skirmish" },
    custommap          = { screen = "loadcustommap",      module = "cnc3.custommap" },
    lanlobby           = { screen = "lanlobby",           module = "cnc3.lanlobby" },
    options            = { screen = "options",            module = "cnc3.options" },
    profilestats       = { screen = "profilestats",       module = "cnc3.profilestats" },
    saveload           = { screen = "saveload",           module = "cnc3.saveload" },
    campaign           = { screen = kw and "selectmission" or "missionselect", module = "cnc3.campaign", mode = "select" },
    missionsummary     = { screen = "missionsummary",     module = "cnc3.campaign", mode = "summary" },
    inteldatabase      = { screen = "inteldatabase",      module = "cnc3.archives", mode = "intel" },
    transmissionlog    = { screen = "transmissionlog",    module = "cnc3.archives", mode = "movies" },
    timeline           = { screen = "timeline",           module = "cnc3.timeline" },
    loadscreen         = { screen = "loadscreen",         module = "cnc3.loadscreen", mode = "mp" },
    loadscreenimage    = { screen = "loadscreenimage",    module = "cnc3.loadscreen", mode = "image" },
    loadscreencampaign = { screen = "loadscreencampaign", module = "cnc3.loadscreen", mode = "campaign" },
    kw_metagame        = kw and { screen = "metagamelobby", module = "cnc3.kw_metagame_lobby" } or nil,
    kw_strikeforce     = kw and { screen = "strikeforce",   module = "cnc3.kw_strikeforce" } or nil,
  }
end

local state = {
  current = nil,
  currentScreen = nil,
  args = nil,
  history = {},
  transition = nil,
  musicStarted = false,
  shellTrack = nil,
}

function shell.ensureMusic(forceShell)
  if game.musicState then
    local ms = game.musicState()
    local curEvent = ms and tostring(ms.event or "") or ""
    local active = ms and (ms.playing == true or (ms.output == true and curEvent ~= ""))
    if active then
      if not forceShell or (state.shellTrack and curEvent == state.shellTrack) then
        state.musicStarted = true
        return
      end
    end
  elseif state.musicStarted and not forceShell then
    return
  end
  if game.music then
    -- Retail CC3 & KW MiscAudio:TheMiscAudio LowLODShellMusic / HighLODShellMusic is MusicTrack:ShellLowLOD
    local candidates
    if widgets.isKW() then
      if widgets.kwCampaignUiActive and widgets.kwCampaignUiActive() then
        candidates = { "ShellLowLOD", "Music_BaseBuilding_Unknown", "JC_CNC3EP1_ShellRemix", "Music_Shell", "TM_MainTheme", "ShellMap" }
      else
        candidates = { "JC_CNC3EP1_ShellRemix", "Music_Shell", "TM_MainTheme", "ShellMap" }
      end
    else
      candidates = { "ShellLowLOD", "Music_Shell", "TM_MainTheme", "Music_Frontend", "ShellMap" }
    end
    for _, track in ipairs(candidates) do
      if game.music(track) then
        state.musicStarted = true
        state.shellTrack = track
        return
      end
    end
  end
end

function shell.has(name)
  local defs = screenDefs()
  local def = defs[name]
  return def ~= nil and apt.hasScript((def.module:gsub("%.", "/")))
end

local function findTitleHolder(clip, depth)
  if not clip or not clip.alive or (depth or 0) > 3 then
    return nil, nil
  end
  for _, o in ipairs(clip:children()) do
    if o.kind == "movieclip" then
      local ts = o:child("TextStr")
      if ts and ts.kind == "text" then
        return o, ts
      end
      local subHolder, subTs = findTitleHolder(o, (depth or 0) + 1)
      if subTs then
        return subHolder, subTs
      end
    end
  end
  return nil, nil
end

-- Set the screen's ShellContent_ShellBackground header title (placed at root or nested inside a wrapper sprite)
function shell.title(screen, overrideKey)
  if not screen or not screen.alive then
    return
  end
  local holder, ts = findTitleHolder(screen, 0)
  if holder and ts then
    local key = overrideKey
    if key == nil then
      local p = holder:params() or {}
      key = p.vTitle
    end
    if key == "" then
      ts.text = ""
    elseif key then
      ts.text = widgets.str(key)
    end
  end
end

local function mergeArgs(def, args)
  if not def.mode then
    return args
  end
  local out = {}
  if type(args) == "table" then
    for k, v in pairs(args) do
      out[k] = v
    end
  end
  if out.screenMode == nil then
    out.screenMode = def.mode
  end
  return out
end

local function hideCurrent()
  dialogs.closeAll()
  if ui.screen("profilemanager") then
    ui.hide("profilemanager")
  end
  if state.currentScreen then
    widgets.resetScreenState(state.currentScreen)
    ui.hide(state.currentScreen)
    state.currentScreen = nil
  end
  state.current = nil
end

local function showImmediate(name, args, recordHistory)
  local defs = screenDefs()
  local def = defs[name]
  if not def then
    print("cnc3.shell: unknown screen " .. tostring(name))
    return nil
  end
  if recordHistory and state.current and state.current ~= name
     and state.current ~= "loadscreen" and state.current ~= "loadscreenimage" and state.current ~= "loadscreencampaign" then
    table.insert(state.history, { name = state.current, args = state.args })
    if #state.history > 16 then
      table.remove(state.history, 1)
    end
  end
  hideCurrent()
  local ok, controller = pcall(require, def.module)
  if not ok then
    print("cnc3.shell: module error " .. def.module .. ": " .. tostring(controller))
    return nil
  end
  local merged = mergeArgs(def, args)
  local screen, why = ui.show(def.screen, merged, controller)
  if not screen then
    print("cnc3.shell: cannot show " .. def.screen .. ": " .. tostring(why))
    return nil
  end
  state.current = name
  state.currentScreen = def.screen
  state.args = args
  if name ~= "loadscreen" and name ~= "loadscreenimage" and name ~= "loadscreencampaign" then
    shell.ensureMusic(name == "main")
  end
  return screen
end

function shell.current()
  return state.current
end

function shell.currentAptScreen()
  return state.currentScreen
end

function shell.setArgs(newArgs)
  state.args = newArgs
end

function shell.busy()
  return state.transition ~= nil
end

function shell.start(name, args)
  shell.stop()
  state.history = {}
  return showImmediate(name or "main", args, false) ~= nil
end

function shell.stop()
  if state.transition then
    ui.cancel(state.transition)
    state.transition = nil
  end
  hideCurrent()
end

function shell.go(name, args)
  if not shell.has(name) then
    return false
  end
  if state.transition then
    ui.cancel(state.transition)
    state.transition = nil
  end
  if type(args) == "table" and args.instant then
    return showImmediate(name, args, true) ~= nil
  end
  local from = state.currentScreen and ui.screen(state.currentScreen) or nil
  if not from or not from.alive then
    return showImmediate(name, args, true) ~= nil
  end
  local alpha = 1
  local stage = "out"
  state.transition = ui.every(FADE_EVERY, function()
    if stage == "out" then
      alpha = alpha - FADE_STEP
      if from and from.alive then
        from.alpha = math.max(0, alpha)
      end
      if alpha <= 0 then
        stage = "change"
      end
    elseif stage == "change" then
      local to = showImmediate(name, args, true)
      if not to then
        ui.cancel(state.transition)
        state.transition = nil
        return
      end
      from = to
      alpha = 0
      to.alpha = 0
      stage = "in"
    else
      alpha = alpha + FADE_STEP
      if from and from.alive then
        from.alpha = math.min(1, alpha)
      end
      if alpha >= 1 then
        ui.cancel(state.transition)
        state.transition = nil
      end
    end
  end)
  return true
end

function shell.back(fallbackName, fallbackArgs)
  local prev = table.remove(state.history)
  if prev and shell.has(prev.name) then
    return shell.go(prev.name, prev.args)
  end
  return shell.go(fallbackName or "main", fallbackArgs)
end

-- Open Profile Manager as a modal overlay on top of the active screen (e.g. mainmenu)
function shell.openProfiles(onClosed)
  if not apt.hasScript("cnc3/profiles") then
    return false
  end
  local ok, controller = pcall(require, "cnc3.profiles")
  if not ok then
    print("cnc3.shell: profiles error: " .. tostring(controller))
    return false
  end
  return ui.show("profilemanager", { onClosed = onClosed }, controller) ~= nil
end

function shell.closeProfiles()
  if ui.screen("profilemanager") then
    widgets.resetScreenState("profilemanager")
    ui.hide("profilemanager")
    return true
  end
  return false
end

return shell
