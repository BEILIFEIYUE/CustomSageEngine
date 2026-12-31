-- tests/shell/replay.lua -- CustomSageEngine (R7.8 (3)): a game from the front end that its replay must play back the same,
-- in a window:
--
--   customsageengine.exe ... -win -xres 1280 -yres 720 -ra3ui tests/shell/replay
--
-- With the mouse: VERSUS > Skirmish, map_mp_2_feasel1, the player Allies, the other slot a computer; BEGIN. In the game
-- the player's commands (game.*: the logic's messages, so they are in the replay): a power plant built and put down, then
-- barracks, three Peacekeepers made there, sent off together (a move, then an attack move towards the enemy); after
-- PLAY_FRAMES the game is left (the pause menu's way); its statistics; SAVE: the replays (shell/saveload.lua, its save
-- mode), the name REPLAY typed into the field (the keys, as the player types them), SAVE (when a file of that name is
-- there already: the question, YES); back to the statistics; the replay in game.replays(), playable; MAIN MENU, EXIT.
-- With CSE_CRC_LOG=1 the game's
-- logic CRCs go to stdout: a run of -replay REPLAY.rep must show the same (tools/ra3/README.md). The log has
-- "[ra3lua] replay: ..." lines, "replay: N passed, M failed" at the end.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local skirmish = require("shell.skirmish")
local postgame = require("shell.postgame")
local saveload = require("shell.saveload")
local messagebox = require("shell.messagebox")

local MAP = "map_mp_2_feasel1"
local REPLAY = "ocn_ra3_replay_test"
local PLAY_FRAMES = 2700	-- (90 seconds of the game)
local PLANT, BARRACKS, PEACEKEEPER = "AlliedPowerPlant", "AlliedBarracks", "AlliedAntiInfantryInfantry"

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("replay: " .. (ok and "PASS " or "FAIL ") .. text)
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

local function slots()
  local u = skirmish.ui()
  return u and u.slots or {}
end

-- a drop-down menu's value chosen with the mouse; true once chosen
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

local function mine(name)
  local out = {}
  for _, id in ipairs(game.objects { owner = game.localPlayer(), template = name }) do
    local o = game.object(id)
    if o then
      out[#out + 1] = o
    end
  end
  return out
end

local function yard()
  return mine("AlliedConstructionYard")[1]
end

local function enemyYard()
  for _, p in ipairs(game.players()) do
    if p.index ~= game.localPlayer() and p.side ~= "Observer" then
      for _, id in ipairs(game.objects { owner = p.index }) do
        local o = game.object(id)
        if o and o.structure then
          return o
        end
      end
    end
  end
end

local function entry(y, name)
  for _, q in ipairs(game.construction(y.id) or {}) do
    if q.name == name then
      return q
    end
  end
end

-- a building from the yard: built, then put down around it; true once it stands
local function building(name, memo)
  local y = yard()
  if not y then
    return false
  end
  if #mine(name) > 0 then
    return true
  end
  local e = entry(y, name)
  if not e then
    if not memo.asked then
      memo.asked = game.build(y.id, name)
    end
  elseif e.ready and not memo.placed then
    for r = 260, 700, 40 do
      for a = 0, 345, 15 do
        local x, yy = y.x + r * math.cos(math.rad(a)), y.y + r * math.sin(math.rad(a))
        if not memo.placed and game.canPlace(y.id, name, x, yy) == true then
          memo.placed = game.place(y.id, name, x, yy)
        end
      end
    end
  end
  return false
end

-- a text typed with the keys ("_": shift and minus)
local function typeText(text)
  for c in text:gmatch(".") do
    local name, shift = c:upper(), false
    if c == "_" then
      name, shift = "MINUS", true
    elseif c == "-" then
      name = "MINUS"
    elseif c == " " then
      name = "SPACE"
    elseif c:match("%u") then
      shift = true
    end
    ui.input.key(name, true, false, shift, false)
    ui.input.key(name, false, false, shift, false)
  end
end

local opened, begun, left, typed, asked = false, false, false, false, false
local plantMemo, barracksMemo, orders = {}, {}, {}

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
  { "the map " .. MAP .. ", the player Allies, a computer", 20000, function()
      local u = skirmish.ui()
      if skirmish.setup().map ~= MAP then
        for i, m in ipairs(skirmish.maps()) do
          if m.name == MAP then
            u.mapList:show(i)
            click(u.mapList:entry(i):child("hitRegion"))
          end
        end
        return false
      end
      if not choose(slots()[1].faction, template("Allies")) then
        return false
      end
      if not choose(slots()[2].status, "easy") then
        return false
      end
      local setup = skirmish.setup()
      return setup.slots[2] and setup.slots[2].state == "easy"
    end },
  { "BEGIN: the game, the in-game interface, not a replay", 120000, function()
      if not begun and game.mode() == "shell" then
        begun = click(skirmish.ui().play.content)
        return false
      end
      return game.mode() == "game" and ui.screen("tacticalhud") ~= nil and yard() ~= nil and game.replay() == nil
    end },
  { "a power plant built and put down", 60000, function()
      return building(PLANT, plantMemo)
    end },
  { "barracks built and put down", 60000, function()
      return building(BARRACKS, barracksMemo)
    end },
  { "three Peacekeepers made", 90000, function()
      local b = mine(BARRACKS)[1]
      if not b or b.underConstruction then
        return false
      end
      if not orders.produced then
        orders.produced = game.produce(b.id, PEACEKEEPER, 3)
      end
      return #mine(PEACEKEEPER) >= 3
    end },
  { "sent off together: a move, then an attack move towards the enemy", 30000, function()
      local units = mine(PEACEKEEPER)
      local ids = {}
      for _, u in ipairs(units) do
        ids[#ids + 1] = u.id
      end
      local y, e = yard(), enemyYard()
      if not (y and e) then
        return false
      end
      if not orders.moved then
        game.select(ids)
        orders.moved = game.move(y.x + 300, y.y + 300)
        orders.at = game.frame()
        return false
      end
      if game.frame() - orders.at < 150 then
        return false
      end
      if not orders.attacking then
        game.select(ids)
        orders.attacking = game.attackMove(e.x, e.y)
        return false
      end
      return true
    end },
  { "the game played on (" .. PLAY_FRAMES .. " frames), then left: its statistics", 180000, function()
      if not left then
        if game.mode() == "game" and game.frame() >= PLAY_FRAMES then
          print(string.format("replay: left at frame %d", game.frame()))
          left = game.exitGame()
        end
        return false
      end
      return game.mode() == "shell" and shell.current() == "postgame" and not shell.busy()
    end },
  { "SAVE: the replays, to save; the name typed; SAVE (YES when it is there already); back to the statistics", 30000,
    function()
      local cur = shell.current()
      if cur == "postgame" and not shell.busy() and not typed then
        click(postgame.buttons().save.content)
        return false
      end
      if cur == "saveload" and not shell.busy() then
        local st, u = saveload.state(), saveload.ui()
        if not typed then
          if st.mode ~= "save" or not u.field then
            return false
          end
          click(u.field.content:child("hitRegion"))
          typeText(REPLAY)
          typed = saveload.state().name == REPLAY
          return false
        end
        if messagebox.isOpen() then
          asked = true
          click(messagebox.buttons()[1].content)
          return false
        end
        click(u.action.content)
        return false
      end
      return typed and cur == "postgame" and not shell.busy()
    end },
  { "the replay kept as " .. REPLAY .. ": in the list, playable, its map", 10000, function()
      print("replay: " .. (asked and "it was there already: replaced" or "a new file"))
      for _, r in ipairs(game.replays()) do
        if r.file == REPLAY then
          print(string.format("replay: %s: %s, %s %s, %.0f s, %d players", r.file, tostring(r.mapName), r.date, r.time,
                              r.seconds, r.players))
          return r.playable and r.map:lower():find(MAP, 1, true) ~= nil and r.players == 2 and r.seconds >= PLAY_FRAMES / 30
        end
      end
      return false
    end },
  { "MAIN MENU: the main menu", 15000, function()
      if shell.current() == "postgame" and not shell.busy() then
        click(postgame.buttons().mainMenu.content)
        return false
      end
      return shell.current() == "main" and not shell.busy() and mainmenu.menu() ~= nil
    end },
}

local current, waited = 1, 0
local id
id = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(id)
    print(string.format("replay: %d passed, %d failed", passed, failed))
    local menu = mainmenu.menu()
    if not (menu and click(menu:hitRegion(6))) then
      ui.quit()
    end
    return
  end
  waited = waited + 100
  local ok, done = pcall(st[3])
  if not ok or done or waited > st[2] then
    expect(ok and done, st[1] .. (ok and "" or (": " .. tostring(done))))
    current, waited = current + 1, 0
  end
end)
