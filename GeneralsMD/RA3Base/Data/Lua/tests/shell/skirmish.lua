-- tests/shell/skirmish.lua -- CustomSageEngine (R7.7): a skirmish set up and started with the mouse, in a window:
--
--   customsageengine.exe ... -win -xres 1280 -yres 720 -ra3ui tests/shell/skirmish
--
-- starts the game's interface as main.lua does (the front end), then: VERSUS > Skirmish shows the skirmish's setup (the
-- multiplayer maps, the chosen one's picture, the local player and a computer); a click on Rock Ridge (four players);
-- the drop-down menus: slot 2 Easy, slot 3 Hard, slot 1 Allies, slot 2 Soviets and the first colour, slots 2 and 3 in
-- team 1; a click on the first start position gives it to slot 1; $20,000 to start with; BEGIN: the load screen (the
-- map's picture, the three players, their armies and teams, the progress); the game starts: three players, the local
-- player's Allies with 20000, the computers' Soviets; the game is left: its statistics (R7.7: the three players, the
-- table, a line a player on the graph; the Stats tab; the music: the menu's stopped when the game started, then the
-- Allies' StatsLoseTrack), MAIN MENU: the main menu. Then EXIT ends the game. The log has
-- "[ra3lua] skirmish: ..." lines, "skirmish: N passed, M failed" at the end.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local skirmish = require("shell.skirmish")
local engagingload = require("shell.engagingload")
local postgame = require("shell.postgame")

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("skirmish: " .. (ok and "PASS " or "FAIL ") .. text)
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

local MAP = "map_mp_4_feasel2"

local function slots()
  local u = skirmish.ui()
  return u and u.slots or {}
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

local opened = false
local begun = false
local most = 0

local steps = {
  { "the main menu", 30000, function()
      return shell.current() == "main" and not shell.busy() and mainmenu.menu() ~= nil
    end },
  { "VERSUS > Skirmish: the skirmish's setup", 10000, function()
      local menu = mainmenu.menu()
      if shell.current() == "skirmish" then
        return not shell.busy() and skirmish.ui() ~= nil
      end
      if menu and not menu:isOpen(3) then
        click(menu:hitRegion(3))
      elseif menu and not opened then
        opened = click(menu:hitRegion(3, 1))
      end
      return false
    end },
  { "the setup: the multiplayer maps, the map's picture, the local player and a computer", 3000, function()
      local u = skirmish.ui()
      local s = slots()
      return #skirmish.maps() >= 20 and u.preview and (u.preview.image or ""):find("^file:") ~= nil
             and s[1] and s[1].status:value() == "player" and s[2].status:value() ~= "closed" and not u.big
    end },
  { "a click on Rock Ridge: four start positions, its picture", 5000, function()
      local u = skirmish.ui()
      local index = nil
      for i, m in ipairs(skirmish.maps()) do
        if m.name == MAP then
          index = i
        end
      end
      if not index then
        return false
      end
      if skirmish.setup().map ~= MAP then
        u.mapList:show(index)
        click(u.mapList:entry(index):child("hitRegion"))
        return false
      end
      local shown = 0
      for _, b in ipairs(u.positions) do
        if b.holder.visible then
          shown = shown + 1
        end
      end
      return shown == 4 and (u.preview.image or ""):find(MAP, 1, true) ~= nil and u.mapList:selected() == index
    end },
  { "slot 2: Easy", 5000, function()
      return choose(slots()[2].status, "easy")
    end },
  { "slot 3: Hard", 5000, function()
      return choose(slots()[3].status, "hard")
    end },
  { "slot 1: Allies", 5000, function()
      return choose(slots()[1].faction, template("Allies"))
    end },
  { "slot 2: Soviets", 5000, function()
      return choose(slots()[2].faction, template("Soviet"))
    end },
  { "slot 2: the first colour; no other slot can have it", 5000, function()
      if not choose(slots()[2].color, 0) then
        return false
      end
      for _, v in ipairs(slots()[3].color.values) do
        if v == 0 then
          return false
        end
      end
      return skirmish.setup().slots[2].color == 0
    end },
  { "slots 2 and 3: team 1", 8000, function()
      return choose(slots()[2].team, 1) and choose(slots()[3].team, 1)
    end },
  { "a click on the first start position: slot 1 starts there", 5000, function()
      local b = skirmish.ui().positions[1]
      if skirmish.setup().slots[1].position ~= 0 then
        click(b.content)
        return false
      end
      local label = b.content:find("labelMC.labelTF")
      return label and label.text == "1"
    end },
  { "$20,000 to start with", 5000, function()
      return choose(skirmish.ui().money, 20000) and skirmish.setup().money == 20000
    end },
  { "BEGIN: the EngagingContent load screen (feg_m_load), its LoadScreen_* artwork, and the three players (Player, Easy, Hard)", 30000,
    function()
      if not begun and game.mode() == "shell" then
        begun = click(skirmish.ui().play.content)
        return false
      end
      if shell.current() ~= "engagingload" then
        return false
      end
      local rows = engagingload.rows()
      if #rows ~= 3 then
        return false
      end
      local preview = engagingload.preview()
      local st = engagingload.state()
      local ok = rows[1].player == "Player" and rows[1].faction == "Allies" and rows[1].team == "-"
                 and rows[2].faction == "Soviets" and rows[2].team == "1" and rows[3].team == "1"
                 and preview ~= nil and (preview.image or ""):find("LoadScreen_", 1, true) == 1
                 and st ~= nil and st.sequence == "DefaultEngagingContentSequence" and st.pipCount == 64
      if ok then
        print(string.format("skirmish: load screen (%s, %s): %s %s %s %d%%; %s %s %s; %s %s %s",
                            tostring(st.sequence), tostring(preview.image), rows[1].player, rows[1].faction,
                            rows[1].team, rows[1].progress, rows[2].player, rows[2].faction, rows[2].team, rows[3].player,
                            tostring(rows[3].faction), rows[3].team))
      end
      return ok
    end, function()
      local t = {}
      for _, r in ipairs(engagingload.rows()) do
        t[#t + 1] = string.format("%s/%s/%s/%s", tostring(r.player), tostring(r.faction), tostring(r.team), tostring(r.progress))
      end
      return tostring(shell.current()) .. " " .. table.concat(t, " ")
    end },
  { "the game starts; the load screen showed the progress", 60000, function()
      if shell.current() == "engagingload" then
        for _, r in ipairs(engagingload.rows()) do
          most = math.max(most, r.progress or 0)
        end
      end
      return game.mode() == "game" and shell.current() == nil and most > 0
    end, function()
      return "most " .. most .. "%, mode " .. game.mode()
    end },
  { "in the game: three players, the local player's Allies with 20000, the computers' Soviets", 10000, function()
      -- (and the game's own observer of a multiplayer game, as in Zero Hour)
      local players = {}
      for _, p in ipairs(game.players()) do
        if p.side ~= "Observer" then
          players[#players + 1] = p
        end
      end
      if #players ~= 3 then
        return false
      end
      local me = game.player()
      local soviets = 0
      for _, p in ipairs(players) do
        if p.side == "Soviet" then
          soviets = soviets + 1
        end
      end
      return me and me.side == "Allies" and me.money == 20000 and soviets >= 1
    end, function()
      local t = {}
      for _, p in ipairs(game.players()) do
        t[#t + 1] = string.format("%s %s %s %s", tostring(p.index), tostring(p.name), tostring(p.side), tostring(p.money))
      end
      local me = game.player()
      return #t .. " players: " .. table.concat(t, "; ") .. "; local: " .. tostring(me and me.side) .. " " .. tostring(me and me.money)
    end },
  { "the menu's music stopped when the game started", 3000, function()
      return game.musicState().event == ""
    end },
  { "the game left: its statistics, the three players (Player first, his faction's flag), the table's rows",
    20000, function()
      if game.mode() == "game" then
        game.exitGame()
        return false
      end
      local st = postgame.state()
      if not (game.mode() == "shell" and shell.current() == "postgame" and not shell.busy() and st) then
        return false
      end
      local wantRows = (game.postgameStatsOn and not game.postgameStatsOn()) and 11 or 16
      local ok = #st.players == 3 and st.players[1].name == "Player" and st.players[1].flag ~= nil and #st.rows == wantRows
                 and st.columns == 6 and #st.rows[1].values == 3
      if ok then
        local t = {}
        for _, r in ipairs(st.rows) do
          t[#t + 1] = r.label .. " " .. table.concat(r.values, "/")
        end
        print("skirmish: statistics: " .. table.concat(t, "; "))
      end
      return ok
    end, function()
      local st = postgame.state()
      return tostring(shell.current()) .. " " .. (st and (#st.players .. " players, " .. #st.rows .. " rows") or "none")
    end },
  { "the graph (Units): a line a player, the time and the values on its ticks", 3000, function()
      local st = postgame.state()
      if st and st.tab == "units" and st.lines == 3 then
        print("skirmish: graph: " .. table.concat(st.xticks, " ") .. " | " .. table.concat(st.yticks, " "))
        return true
      end
      return false
    end, function()
      local st = postgame.state()
      return st and (tostring(st.tab) .. " " .. tostring(st.lines)) or "none"
    end },
  { "a click on the Stats tab: the table, the players' numbers over it", 5000, function()
      local st = postgame.state()
      if st.tab ~= "stats" then
        local tab = postgame.tabs().stats
        click(tab and tab.content:child("hitRegion"))
        return false
      end
      local circles = 0
      for _, c in ipairs(st.circles) do
        if c.visible then
          circles = circles + 1
        end
      end
      return circles == 3 and ui.screen(postgame.SCREEN):child("mcStats").visible
    end },
  { "the statistics' music: StatsLoseTrack, the Allies' (from node 71)", 15000, function()
      local m = game.musicState()
      return m.event == "StatsLoseTrack" and m.output and (m.node == 71 or m.node == 72) and m.seconds > 0.2
    end, function()
      local m = game.musicState()
      return string.format("%s node %d sample %d %.1f s", m.event, m.node, m.sample, m.seconds)
    end },
  { "MAIN MENU: the main menu again", 20000, function()
      if shell.current() == "postgame" and not shell.busy() then
        click(postgame.buttons().mainMenu.content)
        return false
      end
      return game.mode() == "shell" and shell.current() == "main" and not shell.busy()
    end },
}

local current, waited = 1, 0
local id
id = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(id)
    print(string.format("skirmish: %d passed, %d failed", passed, failed))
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
