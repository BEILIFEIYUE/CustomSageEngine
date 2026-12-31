-- tests/shell/options.lua -- CustomSageEngine (R7.7): the settings, played with the mouse in a window:
--
--   customsageengine.exe ... -win -xres 1280 -yres 720 -ra3ui tests/shell/options
--
-- starts the game's interface as main.lua does (the front end), then: OPTIONS > Settings shows the settings (the
-- graphics tab chosen, its panel shown, the others hidden; (R11.3) the hotkeys' and the network's tabs usable; what the
-- engine has nothing for disabled); the presets' menu: Low sets the details (water Low, shadows Low, texture quality
-- Medium); the water detail High makes the preset Custom; the Audio tab: the music's right arrow, the volume 5 up (not
-- saved yet); the General tab: the alternate mouse checked; BACK: the main menu, nothing saved (the music as it was).
-- Then again: the music's right arrow, CONFIRM: saved (Options.ini); again: the music as saved, then put back as it was
-- and CONFIRM (the test leaves the settings as they were). Then EXIT ends the game. The log has "[ra3lua] options: ..."
-- lines, "options: N passed, M failed" at the end.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local options = require("shell.options")

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("options: " .. (ok and "PASS " or "FAIL ") .. text)
  return ok
end

local function click(obj)
  if not obj or not obj.alive then
    return false
  end
  local x0, y0, x1, y1 = obj:bounds()
  if not x0 then
    return false
  end
  local x, y = (x0 + x1) / 2, (y0 + y1) / 2
  ui.input.move(x, y)
  local h = ui.hover()
  while h and h.id ~= obj.id do
    h = h.parent
  end
  if not h then
    return false
  end
  ui.input.click(x, y)
  return true
end

local OPTIONS_MENU = 5	-- (the main menu's OPTIONS, its first item Settings)

-- a drop-down menu's entry chosen with the mouse (opened by its button, the entry clicked); true once it is
local function choose(menu, index)
  if not menu then
    return false
  end
  if menu:index() == index then
    menu:close(true)
    return true
  end
  if not menu:isOpen() then
    click(menu.button and menu.button:child("hitRegion"))
    return false
  end
  menu.list:show(index)
  local entry = menu:entry(index)
  click(entry and entry:child("hitRegion"))
  return menu:index() == index
end

local function setting(id)
  return game.options()[id]
end

local original = nil	-- the music's volume at the start
local clicked = {}

local function openSettings()
  local menu = mainmenu.menu()
  if shell.current() == "options" then
    return not shell.busy()
  end
  if shell.current() == "main" and not shell.busy() and menu then
    if not menu:isOpen(OPTIONS_MENU) then
      click(menu:hitRegion(OPTIONS_MENU))
    else
      click(menu:hitRegion(OPTIONS_MENU, 1))
    end
  end
  return false
end

local function musicArrow()
  local music = options.controls().AUDIO_MUSIC_LEVEL
  return click(music and music.content:child("incrementArrowHR"))
end

local steps = {
  { "the main menu", 30000, function()
      return shell.current() == "main" and not shell.busy() and mainmenu.menu() ~= nil
    end },
  { "OPTIONS > Settings: the settings, the graphics tab, its panel only; (R11.3) Hotkeys and Network usable", 10000, function()
      if not openSettings() then
        return false
      end
      local screen = ui.screen(options.SCREEN)
      local mc = screen and screen:child("screenMC")
      local b = options.buttons()
      original = setting("AUDIO_MUSIC_LEVEL").saved
      return options.panel() == "graphics" and mc:child("gfxPanel").visible and not mc:child("audioPanel").visible
             and not mc:child("generalPanel").visible and b.tabs.graphics.selected and b.tabs.hotkeys.enabled
             and b.tabs.network.enabled and b.tabs.audio.enabled
    end },
  { "the controls: every setting's, those without an effect disabled", 3000, function()
      local c = options.controls()
      local n = 0
      for _ in pairs(c) do
        n = n + 1
      end
      return n == #options.SETTINGS and not c.GFX_TERRAIN_DETAIL.enabled and not c.GFX_MODEL_DETAIL.enabled
             and c.GFX_PRESET.enabled and c.AUDIO_MUSIC_LEVEL.enabled and not c.AUDIO_AMBIENT_LEVEL.enabled
    end, function()
      local n = 0
      for _ in pairs(options.controls()) do
        n = n + 1
      end
      return n .. " controls"
    end },
  { "the presets: Low; the details as Low has them (water Low, shadows Low, texture quality Medium)", 8000, function()
      if not choose(options.controls().GFX_PRESET, 1) then
        return false
      end
      local c = options.controls()
      return setting("GFX_PRESET").value == 1 and c.GFX_WATER_DETAIL:index() == 1 and c.GFX_SHADOW_DETAIL:index() == 2
             and c.GFX_TEXTURE_QUALITY:index() == 2
    end, function()
      local c = options.controls()
      return string.format("preset %s, water %s, shadows %s, textures %s", tostring(setting("GFX_PRESET").value),
                           tostring(c.GFX_WATER_DETAIL:index()), tostring(c.GFX_SHADOW_DETAIL:index()),
                           tostring(c.GFX_TEXTURE_QUALITY:index()))
    end },
  { "the water detail High: the preset Custom", 8000, function()
      if not choose(options.controls().GFX_WATER_DETAIL, 2) then
        return false
      end
      return setting("GFX_PRESET").value == 5 and options.controls().GFX_PRESET:index() == 5
    end },
  { "the Audio tab: its panel", 5000, function()
      if options.panel() ~= "audio" then
        click(options.buttons().tabs.audio.content)
        return false
      end
      local mc = ui.screen(options.SCREEN):child("screenMC")
      return mc:child("audioPanel").visible and not mc:child("gfxPanel").visible and options.buttons().tabs.audio.selected
    end },
  { "the music's right arrow: 5 up, not saved yet", 5000, function()
      if not clicked.music then
        clicked.music = musicArrow()
        return false
      end
      local st = setting("AUDIO_MUSIC_LEVEL")
      return st.value == math.min(100, original + 5) and st.saved == original
             and options.controls().AUDIO_MUSIC_LEVEL:value() == st.value
    end, function()
      local st = setting("AUDIO_MUSIC_LEVEL")
      return string.format("value %s, saved %s, at first %s", tostring(st.value), tostring(st.saved), tostring(original))
    end },
  { "the General tab: the alternate mouse checked", 5000, function()
      if options.panel() ~= "general" then
        click(options.buttons().tabs.general.content)
        return false
      end
      local box = options.controls().GAME_CLASSIC_MOUSE
      if not box:checked() then
        click(box.content:child("hitRegion"))
        return false
      end
      return setting("GAME_CLASSIC_MOUSE").value == 1
    end },
  { "BACK: the main menu; nothing saved (the music, the preset as they were)", 10000, function()
      if shell.current() == "options" and not shell.busy() and not clicked.back then
        clicked.back = click(options.buttons().back.content)
        return false
      end
      if not (shell.current() == "main" and not shell.busy()) then
        return false
      end
      local st = setting("AUDIO_MUSIC_LEVEL")
      return st.value == original and st.saved == original and setting("GAME_CLASSIC_MOUSE").value == 0
    end },
  { "again: the music's right arrow, CONFIRM: saved", 15000, function()
      if not openSettings() then
        return false
      end
      if options.panel() ~= "audio" then
        click(options.buttons().tabs.audio.content)
        return false
      end
      if not clicked.music2 then
        clicked.music2 = musicArrow()
        return false
      end
      if not clicked.confirm then
        clicked.confirm = click(options.buttons().confirm.content)
        return false
      end
      return false
    end, nil, function()
      -- (done when the main menu is back)
      return shell.current() == "main" and not shell.busy() and clicked.confirm
    end },
  { "the music as saved (from Options.ini again), put back as it was and saved", 15000, function()
      local st = game.options(true).AUDIO_MUSIC_LEVEL
      if st.saved ~= math.min(100, original + 5) then
        return false
      end
      game.setOption("AUDIO_MUSIC_LEVEL", original)
      game.saveOptions()
      return game.options(true).AUDIO_MUSIC_LEVEL.saved == original
    end, function()
      return "saved " .. tostring(game.options(true).AUDIO_MUSIC_LEVEL.saved)
    end },
}

local current, waited = 1, 0
local id
id = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(id)
    print(string.format("options: %d passed, %d failed", passed, failed))
    local menu = mainmenu.menu()
    if not (menu and click(menu:hitRegion(6))) then
      ui.quit()
    end
    return
  end
  waited = waited + 100
  local ok, done = pcall(st[3])
  if ok and not done and st[5] then
    ok, done = pcall(st[5])
  end
  if not ok or done or waited > st[2] then
    local why = ""
    if ok and not done and st[4] then
      local fine, text = pcall(st[4])
      why = " (" .. tostring(text) .. ")"
    end
    expect(ok and done, st[1] .. (ok and why or (": " .. tostring(done))))
    current, waited = current + 1, 0
  end
end)
