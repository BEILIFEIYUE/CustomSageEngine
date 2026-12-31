-- tests/shell/hotkeys.lua -- CustomSageEngine (R11.3): the options' hotkeys and network tabs, played with the mouse in a window:
--
--   CSE_RA3_HOTKEYS=<file> customsageengine.exe ... -win -xres 1280 -yres 720 -ra3ui tests/shell/hotkeys
--
-- the file (the player's keys) given before: "AttackMove = KEY_K" (tools/ra3/README.md). Starts the front end as
-- main.lua does, then:
--   - the key read from the file: K is the attack move;
--   - OPTIONS > Settings, the Hotkeys tab: its panel; the SideBar group first (sell mode Z ...); Unit Commands: the attack
--     move shows K;
--   - a click on the attack move: it waits for its key ("???", the second instruction); ESC gives it up (K still);
--   - again, then A: the attack move is A (and nothing else had A);
--   - the reverse move clicked, then K: its key; the attack move keeps A (K was nobody's then);
--   - Camera: J is the first bookmark's; the stop clicked (Unit Commands), then J: the stop is J, the bookmark none ("--");
--   - force attack clicked, ALT pressed and let go alone: force attack is ALT held, the waypoint mode none;
--   - CLEAR ALL (yes): every slot none; DEFAULT (yes): DefaultHotKeys' again (the attack move A, the stop S);
--   - the Network tab: every setting's control there (the options' own test counts them too), the address menu has this
--     computer's addresses, the port's field the port, send delay and telemetry disabled; the field clicked, 8, 0, 8, 8: the port 8088 (not saved);
--   - the attack move clicked, then L (the Hotkeys tab); saved as the hotkeys tab saves them (game.hotKeyEdit), then
--     BACK: the other settings given up (Options.ini as it was), the keys kept as saved (L the attack move);
--   - put back as the file had them (K) and saved. Then EXIT ends the game.
-- The log has "[ra3lua] hotkeys: ..." lines, "hotkeys: N passed, M failed" at the end.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local options = require("shell.options")
local hotkeys = require("shell.hotkeys")
local messagebox = require("shell.messagebox")

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("hotkeys: " .. (ok and "PASS " or "FAIL ") .. text)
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

local function key(name, mods)
  mods = mods or {}
  ui.input.key(name, true, false, mods.shift or false, false, mods.ctrl or false, mods.alt or false)
  ui.input.key(name, false, false, mods.shift or false, false, mods.ctrl or false, mods.alt or false)
end

local OPTIONS_MENU = 5	-- (the main menu's OPTIONS, its first item Settings)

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

-- the row of a slot on the tab shown, its index
local function row(slot)
  for i, r in ipairs(hotkeys.rows()) do
    if r.slot == slot then
      return r, i
    end
  end
  return nil
end

local function keyOf(slot)
  local r = row(slot)
  return r and r.key
end

-- a slot's row clicked (shown first: the list scrolled to it)
local function clickRow(slot)
  local _, i = row(slot)
  local list = hotkeys.list()
  if not i or not list then
    return false
  end
  list:show(i)
  local e = list:entry(i)
  return click(e and (e:child("hitRegion") or e))
end

local function group(n)
  if hotkeys.group() == n then
    return true
  end
  click(hotkeys.buttons().groups[n].content)
  return false
end

-- the message box's first answer (yes)
local function yes()
  local b = messagebox.isOpen() and messagebox.buttons()[1]
  return b and click(b.content) or false
end

local memo = {}
local UNASSIGNED = ui.string("HOTKEY:UNASSIGNEDKEY") or "--"

local steps = {
  { "the main menu; K the attack move (the player's file)", 30000, function()
      return shell.current() == "main" and not shell.busy() and mainmenu.menu() ~= nil and game.hotKey("K") == "AttackMove"
    end, function() return "K: " .. tostring(game.hotKey("K")) end },
  { "OPTIONS > Settings, the Hotkeys tab: its panel, the side bar's group first (sell mode Z)", 15000, function()
      if not openSettings() then
        return false
      end
      if options.panel() ~= "hotkeys" then
        click(options.buttons().tabs.hotkeys.content)
        return false
      end
      local mc = ui.screen(options.SCREEN):child("screenMC")
      return mc:child("hotkeysPanel").visible and hotkeys.group() == 1 and keyOf("SellMode") == "Z" and
             hotkeys.text() == "APT:HOTKEY_INSTRUCTION_1"
    end, function() return "group " .. tostring(hotkeys.group()) .. ", sell mode " .. tostring(keyOf("SellMode")) end },
  { "Unit Commands: the attack move K", 5000, function()
      if not (group(2) and keyOf("AttackMove") == "K" and #hotkeys.rows() >= 10) then
        return false
      end
      if not memo.shot then
        memo.shot = true
        game.snapshot("options_hotkeys")
        return false
      end
      return true
    end, function() return "attack move " .. tostring(keyOf("AttackMove")) .. ", " .. #hotkeys.rows() .. " rows" end },
  { "the attack move clicked: it waits for its key; ESC gives it up", 5000, function()
      if not memo.esc then
        if hotkeys.mapping() ~= "AttackMove" then
          clickRow("AttackMove")
          return false
        end
        memo.waiting = keyOf("AttackMove") == (ui.string("APT:HOTKEYS_MAPPING") or "???") and
                       hotkeys.text() == "APT:HOTKEY_INSTRUCTION_2"
        key("ESC")
        memo.esc = true
        return false
      end
      return memo.waiting and hotkeys.mapping() == nil and keyOf("AttackMove") == "K"
    end, function() return "waiting " .. tostring(memo.waiting) .. ", key " .. tostring(keyOf("AttackMove")) end },
  { "again, then A: the attack move A", 5000, function()
      if not memo.a then
        if hotkeys.mapping() ~= "AttackMove" then
          clickRow("AttackMove")
          return false
        end
        key("A")
        memo.a = true
        return false
      end
      return hotkeys.mapping() == nil and keyOf("AttackMove") == "A" and game.hotKey("A") == "AttackMove"
    end, function() return "attack move " .. tostring(keyOf("AttackMove")) end },
  { "the reverse move clicked, then K: its key", 5000, function()
      if not memo.k then
        if hotkeys.mapping() ~= "ReverseMove" then
          clickRow("ReverseMove")
          return false
        end
        key("K")
        memo.k = true
        return false
      end
      return keyOf("ReverseMove") == "K" and keyOf("AttackMove") == "A" and game.hotKey("D") == nil
    end, function() return "reverse move " .. tostring(keyOf("ReverseMove")) end },
  { "Camera: J the first bookmark's; the stop clicked, J: the stop J, the bookmark none", 10000, function()
      if not memo.camera then
        if not group(0) then
          return false
        end
        memo.camera = keyOf("GoToViewBookmark1")
        return false
      end
      if not memo.j then
        if not group(2) then
          return false
        end
        if hotkeys.mapping() ~= "Stop" then
          clickRow("Stop")
          return false
        end
        key("J")
        memo.j = true
        return false
      end
      if not group(0) then
        return false
      end
      return memo.camera == "J" and keyOf("GoToViewBookmark1") == UNASSIGNED and game.hotKey("J") == "Stop"
    end, function() return "bookmark " .. tostring(memo.camera) .. " -> " .. tostring(keyOf("GoToViewBookmark1")) end },
  { "force attack clicked, ALT alone: force attack ALT held, the waypoint mode none", 10000, function()
      if not memo.alt then
        if not group(2) then
          return false
        end
        if hotkeys.mapping() ~= "ForceAttack" then
          clickRow("ForceAttack")
          return false
        end
        ui.input.key("LALT", true, false, false, false, false, true)
        ui.input.key("LALT", false)
        memo.alt = true
        return false
      end
      return keyOf("ForceAttack") == (ui.string("HOTKEY:ALT") or "Alt") and keyOf("WaypointMode") == UNASSIGNED and
             game.hotKey("LALT") == "ForceAttack" and game.hotKey("LCTRL") == nil
    end, function() return "force attack " .. tostring(keyOf("ForceAttack")) .. ", waypoints " ..
                           tostring(keyOf("WaypointMode")) end },
  { "CLEAR ALL, yes: every slot none", 10000, function()
      if not memo.clear then
        memo.clear = click(hotkeys.buttons().clearAll.content)
        return false
      end
      if messagebox.isOpen() then
        yes()
        return false
      end
      for _, r in ipairs(hotkeys.rows()) do
        if r.key ~= UNASSIGNED then
          return false
        end
      end
      return game.hotKey("A") == nil and game.hotKey("Q") == nil
    end },
  { "DEFAULT, yes: DefaultHotKeys' keys again", 10000, function()
      if not memo.default then
        memo.default = click(options.buttons().default.content)
        return false
      end
      if messagebox.isOpen() then
        yes()
        return false
      end
      return keyOf("AttackMove") == "A" and keyOf("Stop") == "S" and game.hotKey("LCTRL") == "ForceAttack" and
             game.hotKey("Q") == "SelectAll"
    end, function() return "attack move " .. tostring(keyOf("AttackMove")) end },
  { "the Network tab: the addresses, the port, send delay and telemetry disabled", 5000, function()
      if options.panel() ~= "network" then
        click(options.buttons().tabs.network.content)
        return false
      end
      local c = options.controls()
      local st = game.options()
      memo.port = st.NETWORK_SETTING_PORT.text
      if not memo.netShot then
        memo.netShot = true
        game.snapshot("options_network")
        return false
      end
      local n = 0
      for _ in pairs(c) do
        n = n + 1
      end
      memo.controls = n
      return n == #options.SETTINGS and c.NETWORK_SETTING_SENDDELAY ~= nil and c.NETWORK_SETTING_TELEMETRY ~= nil and
             c.NETWORK_SETTING_IPS ~= nil and #st.NETWORK_SETTING_IPS.labels >= 1 and c.NETWORK_SETTING_PORT ~= nil and
             c.NETWORK_SETTING_PORT:text() == memo.port and not st.NETWORK_SETTING_SENDDELAY.enabled and
             not st.NETWORK_SETTING_TELEMETRY.enabled
    end, function()
      local st = game.options()
      return "addresses " .. #st.NETWORK_SETTING_IPS.labels .. ", port " .. tostring(st.NETWORK_SETTING_PORT.text) ..
             ", controls " .. tostring(memo.controls) .. " of " .. #options.SETTINGS
    end },
  { "the port's field: 8088 (not saved)", 5000, function()
      local field = options.controls().NETWORK_SETTING_PORT
      if not memo.typed then
        if not field:hasFocus() then
          click(field.content:child("hitRegion"))
          return false
        end
        for _ = 1, 5 do
          key("BACKSPACE")
        end
        for _, c in ipairs({ "8", "0", "8", "8", "X" }) do
          key(c)
        end
        key("ENTER")
        memo.typed = true
        return false
      end
      local st = game.options().NETWORK_SETTING_PORT
      return field:text() == "8088" and st.text == "8088" and st.savedText == memo.port
    end, function() return "field " .. tostring(options.controls().NETWORK_SETTING_PORT:text()) end },
  { "Hotkeys: the attack move L, saved (the hotkeys' own file)", 10000, function()
      if options.panel() ~= "hotkeys" then
        click(options.buttons().tabs.hotkeys.content)
        return false
      end
      if not memo.l then
        if not group(2) then
          return false
        end
        if hotkeys.mapping() ~= "AttackMove" then
          clickRow("AttackMove")
          return false
        end
        key("L")
        memo.l = true
        return false
      end
      return keyOf("AttackMove") == "L" and game.hotKeyEdit("save") and game.hotKeyEdit("begin")
    end },
  { "BACK: the main menu; the other settings given up (the port), the keys as saved (L)", 10000, function()
      if shell.current() == "options" and not shell.busy() and not memo.back then
        memo.back = click(options.buttons().back.content)
        return false
      end
      if not (shell.current() == "main" and not shell.busy()) then
        return false
      end
      local st = game.options(true).NETWORK_SETTING_PORT
      return st.text == memo.port and game.hotKey("L") == "AttackMove" and game.hotKey("A") == nil
    end, function() return "port " .. tostring(game.options().NETWORK_SETTING_PORT.text) .. ", L " ..
                           tostring(game.hotKey("L")) end },
  { "put back as the file had them (K the attack move) and saved", 5000, function()
      game.hotKeyEdit("begin")
      game.hotKeyEdit("defaults")
      game.setHotKey("AttackMove", "K")
      return game.hotKeyEdit("save") and game.hotKey("K") == "AttackMove"
    end },
}

local current, waited = 1, 0
local id
id = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(id)
    print(string.format("hotkeys: %d passed, %d failed", passed, failed))
    local menu = mainmenu.menu()
    if not (menu and click(menu:hitRegion(6))) then
      ui.quit()
    end
    return
  end
  waited = waited + 100
  local ok, done = pcall(st[3])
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
