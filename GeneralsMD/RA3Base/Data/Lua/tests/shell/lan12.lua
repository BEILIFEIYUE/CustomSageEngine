-- tests/shell/lan12.lua -- CustomSageEngine (R9.6, the acceptance of Red Alert 3's 6v6): a network game of twelve set up from the
-- main menu and played to its end, by the host (this script, in a window) and eleven other instances of the game on the
-- same machine (tools/ra3/lan.sh's LAN_12=1: -lanTest join, without graphics; each picks its faction and team, slot i in
-- team i % 2, and accepts):
--   the main menu; VERSUS > Network: the lobby; CREATE: the game's setup; the twelve players' map (MAP below: made with
--   tools/maps/add_start_positions.py, in the user data's data\maps) from the list: twelve rows in two columns; its own
--   faction the Allies and team 1; the eleven others join, all ready (picture lan12_setup); START: the load screen, twelve
--   rows; the game: twelve players, two teams of six (picture lan12_game);
--   the second team's six instances give up at frame 900 (CSE_LAN_TEST_QUIT_TEAM=1:900: their things destroyed, as the
--   pause menu's QUIT) and leave: the first team has won: VICTORIOUS (picture lan12_victory);
--   the game left by itself for its statistics: twelve players (picture lan12_postgame); CONTINUE: the network lobby.
-- The log has "[ra3lua] lan12: ..." lines, "lan12: N passed, M failed" at the end; the logic's CRCs of the twelve
-- compared outside (tools/ra3/lan.sh).

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local lanlobby = require("shell.lanlobby")
local lansetup = require("shell.lansetup")
local loading = require("shell.loading")
local postgame = require("shell.postgame")
local endgame = require("hud.endgame")

local MAP = "map_mp_12_feasel1"
local PLAYERS = 12

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("lan12: " .. (ok and "PASS " or "FAIL ") .. text)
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

-- the players, and how many of the others (not the host, who does not accept) are ready
local function humans()
  local st = setup()
  local n, ready = 0, 0
  for i, sl in ipairs(st and st.slots or {}) do
    if sl.state == "player" then
      n = n + 1
      if i > 1 and sl.accepted then
        ready = ready + 1
      end
    end
  end
  return n, ready
end

local function playing()
  local out = {}
  for _, p in ipairs(game.players()) do
    if not p.observer and p.side ~= "Observer" then
      out[#out + 1] = p
    end
  end
  return out
end

local opened, created, started, shot = false, false, false, {}
local function snap(name)
  if not shot[name] then
    shot[name] = true
    game.snapshot(name)
  end
end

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
    end },
  { "CREATE: the game's setup", 15000, function()
      if shell.current() == "lansetup" then
        local st = setup()
        return not shell.busy() and lansetup.ui() ~= nil and st ~= nil and st.host
      end
      local u = lanlobby.ui()
      if u and u.create and not created then
        created = click(u.create.content)
      end
      return false
    end },
  { "the map " .. MAP .. " from the list: twelve rows in two columns", 10000, function()
      local st = setup()
      local u = lansetup.ui()
      if not st or not u then
        return false
      end
      if st.map:find(MAP, 1, true) then
        return u.big and #u.slots == PLAYERS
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
    end },
  { "its own faction the Allies, team 1", 10000, function()
      local u = lansetup.ui()
      local r = u and u.slots[1]
      local st = setup()
      if not st then
        return false
      end
      if st.slots[1].faction ~= template("Allies") then
        choose(r and r.faction, template("Allies"))
        return false
      end
      if st.slots[1].team ~= 0 then
        choose(r and r.team, 1)
        return false
      end
      return true
    end },
  { "the eleven others join, all ready", 240000, function()
      local n, ready = humans()
      local done = n == PLAYERS and ready == PLAYERS - 1
      if done then
        snap("lan12_setup")
      end
      return done
    end, function()
      local n, ready = humans()
      return n .. " players, " .. ready .. " ready"
    end },
  { "START: the load screen, twelve rows", 60000, function()
      if shell.current() == "loading" and #loading.rows() == PLAYERS then
        return true
      end
      local u = lansetup.ui()
      if u and u.play and not started and shell.current() == "lansetup" then
        started = click(u.play.content)
      end
      return false
    end, function()
      return tostring(shell.current()) .. ", " .. tostring(game.mode())
    end },
  { "the game: twelve players, two teams of six", 120000, function()
      local ps = playing()
      local teams = {}
      for _, p in ipairs(ps) do
        teams[p.team or 0] = (teams[p.team or 0] or 0) + 1
      end
      local ok = game.mode() == "game" and ui.screen("tacticalhud") ~= nil and #ps == PLAYERS and game.frame() > 150
      if ok then
        snap("lan12_game")
      end
      return ok
    end, function()
      return game.mode() .. ", " .. #playing() .. " players"
    end },
  { "the second team gives up and leaves: VICTORIOUS", 240000, function()
      local st = endgame.state()
      local ok = game.result() == "victory" and st ~= nil
      if ok then
        snap("lan12_victory")
      end
      return ok
    end, function()
      local out = 0
      for _, p in ipairs(playing()) do
        if p.defeated then
          out = out + 1
        end
      end
      local info = game.network()
      return string.format("frame %d, result %s, %d defeated, disconnect %s", game.frame(), tostring(game.result()), out,
                           tostring(info and info.disconnect))
    end },
  { "the game left by itself: its statistics, twelve players", 90000, function()
      local st = postgame.state()
      local ok = game.mode() == "shell" and shell.current() == "postgame" and not shell.busy() and st ~= nil
                 and #st.players == PLAYERS
      if ok then
        snap("lan12_postgame")
      end
      return ok
    end, function()
      local st = postgame.state()
      return string.format("%s %s, %s players", game.mode(), tostring(shell.current()), tostring(st and #st.players))
    end },
  { "CONTINUE: the network lobby again", 20000, function()
      if shell.current() == "postgame" and not shell.busy() then
        local b = postgame.buttons()
        click(b and b.next and b.next.content)
        return false
      end
      return shell.current() == "lanlobby" and not shell.busy() and game.lan.isOpen()
    end },
}

local current, waited = 1, 0
local id
id = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(id)
    print(string.format("lan12: %d passed, %d failed", passed, failed))
    ui.after(3000, function()
      ui.quit()
    end)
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
