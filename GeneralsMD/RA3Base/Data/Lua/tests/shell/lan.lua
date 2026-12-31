-- tests/shell/lan.lua -- CustomSageEngine (R9.2): a network game set up with the mouse by two instances of the game on one
-- machine (tests/shell/lanhost.lua and tests/shell/lanjoin.lua run it; tools/ra3/lan.sh's LAN_UI=1 starts them):
--
--   customsageengine.exe ... -multiInstance -win -xres 1280 -yres 720 -ra3ui tests/shell/lanhost -testQuitAtFrame 1200
--   customsageengine.exe ... -multiInstance -win -xres 1280 -yres 720 -ra3ui tests/shell/lanjoin -testQuitAtFrame 1200
--
-- Both: the main menu; VERSUS > Network: the lobby (game.lan: in it as Instance0n).
-- The host: CREATE: the game's setup, as its host; the map Rock Ridge (four players) from the list; slot 3 a hard
--   computer; its own faction the Allies; then it waits for the other player (slot 2: the Soviets, ready), says hello in
--   the chat, and START: the countdown, the game.
-- The other: the host's game in the lobby's list, a double click on it: the game's setup, slot 2; its faction the
--   Soviets; the chat has the host's hello; READY ticked (the host sees it).
-- Both: the load screen, then the game: three players (the Allies, the Soviets, the computer), as the setup said; it
--   goes on to frame 600 (the logic's CRCs compared outside: tools/ra3/lan.sh). -testQuitAtFrame ends it.
-- Pictures (game.snapshot, into VK8_DUMP_DIR): lan_join_lobby (the host's game listed), lan_host_setup and
-- lan_join_setup (both ready). The log has "[ra3lua] lan: ..." lines, "lan: N passed, M failed" at the end.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local lanlobby = require("shell.lanlobby")
local lansetup = require("shell.lansetup")

local MAP = "map_mp_4_feasel2"
local HELLO = "hello from the host"

return function(role)
  local host = role == "host"
  local passed, failed = 0, 0
  local function expect(ok, text)
    if ok then
      passed = passed + 1
    else
      failed = failed + 1
    end
    print("lan: " .. (ok and "PASS " or "FAIL ") .. role .. ": " .. text)
    return ok
  end

  -- a click as the player clicks: at its middle, only when the mouse there is over it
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

  -- a drop-down menu's value chosen with the mouse: opened (its button), then its entry clicked; true once chosen
  local function choose(menu, value)
    if not menu then
      return false
    end
    if menu:value() == value then
      menu:close(true)
      return true
    end
    if not menu:isOpen() then
      click(menu.button and menu.button:child("hitRegion"))
      return false
    end
    local index = nil
    for i, v in ipairs(menu.values) do
      if v == value then
        index = i
      end
    end
    if not index then
      return false
    end
    menu.list:show(index)
    local entry = menu:entry(index)
    click(entry and entry:child("hitRegion"))
    return menu:value() == value
  end

  local function template(side)
    for _, f in ipairs(game.factions()) do
      if f.side == side then
        return f.template
      end
    end
  end

  local function setup()
    return game.lan.setup()
  end

  local function row(i)
    local u = lansetup.ui()
    return u and u.slots[i]
  end

  local opened, clicks, said, shotLobby = false, 0, false, false
  local mine = host and "Allies" or "Soviet"

  local steps = {
    { "the main menu", 30000, function()
        return shell.current() == "main" and not shell.busy() and mainmenu.menu() ~= nil
      end },
    { "VERSUS > Network: the lobby", 10000, function()
        local menu = mainmenu.menu()
        if shell.current() == "lanlobby" then
          return not shell.busy() and lanlobby.ui() ~= nil and game.lan.isOpen()
        end
        if menu and not menu:isOpen(3) then
          click(menu:hitRegion(3))
        elseif menu and not opened then
          opened = click(menu:hitRegion(3, 3))
        end
        return false
      end, function()
        return tostring(shell.current()) .. ", open " .. tostring(game.lan.isOpen())
      end },
  }
  if host then
    steps[#steps + 1] = { "CREATE: the game's setup, as its host", 15000, function()
        if shell.current() == "lansetup" then
          local st = setup()
          return not shell.busy() and lansetup.ui() ~= nil and st ~= nil and st.host and st.localSlot == 1
        end
        local u = lanlobby.ui()
        if u and u.create and clicks == 0 then
          clicks = click(u.create.content) and 1 or 0
        end
        return false
      end }
    steps[#steps + 1] = { "the map " .. MAP .. " from the list", 10000, function()
        local st = setup()
        local u = lansetup.ui()
        if not st or not u then
          return false
        end
        if st.map:find(MAP, 1, true) then
          return true
        end
        for i, m in ipairs(u.maps) do
          if m.name == MAP then
            u.mapList:show(i)
            local e = u.mapList:entry(i)
            click(e and e:child("hitRegion"))
          end
        end
        return false
      end, function()
        return tostring(setup() and setup().map)
      end }
    steps[#steps + 1] = { "slot 3: a hard computer", 10000, function()
        local r = row(3)
        choose(r and r.status, "hard")
        local st = setup()
        return st ~= nil and st.slots[3].state == "hard"
      end }
    steps[#steps + 1] = { "its own faction: the Allies", 10000, function()
        local r = row(1)
        choose(r and r.faction, template("Allies"))
        local st = setup()
        return st ~= nil and st.slots[1].faction == template("Allies")
      end }
    steps[#steps + 1] = { "the other player in slot 2: the Soviets, ready", 90000, function()
        local st = setup()
        local other = st and st.slots[2]
        if other and other.state == "player" and not said then
          said = game.lan.chat(HELLO)
        end
        local r = row(2)
        local done = other ~= nil and other.state == "player" and other.faction == template("Soviet")
                     and other.accepted and r and r.ready and r.ready:checked()
        if done then
          game.snapshot("lan_host_setup")
        end
        return done
      end, function()
        local o = setup() and setup().slots[2]
        return o and string.format("%s faction %d accepted %s", o.state, o.faction, tostring(o.accepted)) or "none"
      end }
    steps[#steps + 1] = { "START: the game", 30000, function()
        if game.mode() == "game" then
          return true
        end
        local u = lansetup.ui()
        if u and u.play and clicks < 2 and shell.current() == "lansetup" then
          clicks = click(u.play.content) and 2 or clicks
        end
        return false
      end, function()
        return game.mode()
      end }
  else
    steps[#steps + 1] = { "the host's game in the list; a double click: the game's setup, slot 2", 60000, function()
        if shell.current() == "lansetup" then
          local st = setup()
          return not shell.busy() and lansetup.ui() ~= nil and st ~= nil and not st.host and st.localSlot == 2
        end
        local u = lanlobby.ui()
        if u and #lanlobby.games() > 0 and u.games:count() > 0 and not shotLobby then
          shotLobby = true
          game.snapshot("lan_join_lobby")
          return false
        end
        if u and #lanlobby.games() > 0 and u.games:count() > 0 then
          local e = u.games:entry(1)
          local hit = e and e:child("hitRegion")
          if click(hit) then
            click(hit)
          end
        end
        return false
      end, function()
        return tostring(shell.current()) .. ", " .. #lanlobby.games() .. " games"
      end }
    steps[#steps + 1] = { "its own faction: the Soviets", 15000, function()
        local r = row(2)
        local st = setup()
        if st and st.slots[2].faction == template("Soviet") then
          return true
        end
        choose(r and r.faction, template("Soviet"))
        return false
      end }
    steps[#steps + 1] = { "the host's hello in the chat", 30000, function()
        local u = lansetup.ui()
        for _, line in ipairs(u and u.chat and u.chat:lines() or {}) do
          if line:find(HELLO, 1, true) then
            return true
          end
        end
        return false
      end }
    steps[#steps + 1] = { "READY ticked", 15000, function()
        local st = setup()
        if st and st.slots[2].accepted then
          game.snapshot("lan_join_setup")
          return true
        end
        local r = row(2)
        if r and r.ready and not r.ready:checked() then
          click(r.ready.content:child("hitRegion") or r.ready.content)
        end
        return false
      end }
    steps[#steps + 1] = { "the game starts", 60000, function()
        return game.mode() == "game"
      end, function()
        return game.mode()
      end }
  end
  steps[#steps + 1] = { "the game: three players, the Allies, the Soviets, the computer", 30000, function()
      local sides = {}
      local n = 0
      for _, p in ipairs(game.players()) do
        if p.side ~= "Observer" then
          n = n + 1
          sides[p.side] = (sides[p.side] or 0) + 1
        end
      end
      local me = game.player()
      return n == 3 and sides.Allies and sides.Soviet and me and me.side == mine
    end, function()
      local out = {}
      for _, p in ipairs(game.players()) do
        out[#out + 1] = p.name .. ":" .. tostring(p.side)
      end
      return table.concat(out, " ")
    end }
  steps[#steps + 1] = { "the game goes on to frame 600", 120000, function()
      return game.mode() == "game" and game.frame() >= 600
    end, function()
      return game.mode() .. " " .. tostring(game.frame())
    end }

  local current, waited = 1, 0
  local id
  id = ui.every(100, function()
    local st = steps[current]
    if not st then
      ui.cancel(id)
      print(string.format("lan: %d passed, %d failed", passed, failed))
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
end
