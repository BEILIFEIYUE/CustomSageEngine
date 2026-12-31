-- tests/shell/twelve.lua -- CustomSageEngine (R7.7 (7), the front end's acceptance): a skirmish of twelve from the main menu,
-- played and won, back to its statistics, in a window:
--
--   customsageengine.exe ... -win -xres 1280 -yres 720 -ra3ui tests/shell/twelve
--
-- needs a twelve-player map of Red Alert 3, MAP below: tools/maps/add_start_positions.py makes one from an original
-- map (map_mp_6_feasel1 with six start positions more), copied into the user data's Maps folder (it is the game's data:
-- for tests, not to be given away). With the mouse: VERSUS > Skirmish, the map (twelve start positions, the setup's two
-- columns), the player Allies, the other eleven slots computers; BEGIN: the load screen's twelve rows; the game: twelve
-- players, the view on the local player's construction yard, which builds a power plant that is put down next to it;
-- the enemies defeated (game.testDefeatEnemies: the computer players do not play yet): VICTORIOUS, the game left by
-- itself for its statistics (twelve players, the victory's music); MAIN MENU. Then EXIT ends the game. The log has
-- "[ra3lua] twelve: ..." lines, "twelve: N passed, M failed" at the end.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local skirmish = require("shell.skirmish")
local engagingload = require("shell.engagingload")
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
  print("twelve: " .. (ok and "PASS " or "FAIL ") .. text)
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

-- the players in the game (not the observer)
local function playing()
  local out = {}
  for _, p in ipairs(game.players()) do
    if p.side ~= "Observer" then
      out[#out + 1] = p
    end
  end
  return out
end

local function myYard()
  for _, id in ipairs(game.objects{ owner = game.localPlayer() }) do
    local o = game.object(id)
    if o and o.template == "AlliedConstructionYard" then
      return o
    end
  end
end

local opened, begun, defeated = false, false, false
local slot = 2
local placed = nil
local structuresAtFirst = 0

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
  { "a click on the twelve-player map (" .. MAP .. "): twelve start positions, the setup's two columns", 8000, function()
      local u = skirmish.ui()
      local index = nil
      for i, m in ipairs(skirmish.maps()) do
        if m.name == MAP and m.players == PLAYERS then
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
      return shown == PLAYERS and u.big and #slots() == PLAYERS
    end, function()
      local names = {}
      for _, m in ipairs(skirmish.maps()) do
        if m.players > 6 then
          names[#names + 1] = m.name .. "/" .. m.players
        end
      end
      return "maps of more than six: " .. table.concat(names, " ")
    end },
  { "slot 1: Allies", 5000, function()
      return choose(slots()[1].faction, template("Allies"))
    end },
  { "slots 2 .. 12: computers (Easy)", 90000, function()
      while slot <= PLAYERS do
        if not choose(slots()[slot].status, "easy") then
          return false
        end
        slot = slot + 1
      end
      local setup = skirmish.setup()
      local computers = 0
      for k = 2, PLAYERS do
        if setup.slots[k] and setup.slots[k].state == "easy" then
          computers = computers + 1
        end
      end
      return computers == PLAYERS - 1
    end, function()
      return "at slot " .. slot
    end },
  { "BEGIN: the EngagingContent load screen, twelve players loading", 60000, function()
      if not begun and game.mode() == "shell" then
        begun = click(skirmish.ui().play.content)
        return false
      end
      return shell.current() == "engagingload" and #engagingload.rows() == PLAYERS
    end, function()
      return tostring(shell.current()) .. ", " .. #engagingload.rows() .. " rows"
    end },
  { "the game: twelve players, the in-game interface", 180000, function()
      return game.mode() == "game" and #playing() == PLAYERS and ui.screen("tacticalhud") ~= nil
    end, function()
      return game.mode() .. ", " .. #playing() .. " players"
    end },
  { "the view at the start: the local player's construction yard in the middle of the window", 5000, function()
      local yard = myYard()
      if not yard then
        return false
      end
      local w, h = ui.viewport()
      local sx, sy = game.toScreen(yard.x, yard.y, yard.z)
      structuresAtFirst = #game.objects{ owner = game.localPlayer() }
      return sx ~= nil and math.abs(sx - w / 2) < w / 8 and math.abs(sy - h / 2) < h / 6
    end, function()
      local yard = myYard()
      local sx, sy = nil, nil
      if yard then
        sx, sy = game.toScreen(yard.x, yard.y, yard.z)
      end
      return string.format("yard %s at %s,%s", yard and string.format("%.0f,%.0f", yard.x, yard.y) or "-", tostring(sx),
                           tostring(sy))
    end },
  { "the construction yard builds a power plant; it is put down next to it", 60000, function()
      local yard = myYard()
      if not yard then
        return false
      end
      if placed then
        for _, id in ipairs(game.objects{ owner = game.localPlayer(), template = "AlliedPowerPlant" }) do
          local o = game.object(id)
          if o then
            return true
          end
        end
        return false
      end
      local ready = false
      for _, q in ipairs(game.construction(yard.id) or {}) do
        if q.name == "AlliedPowerPlant" and q.ready then
          ready = true
        end
      end
      if not ready then
        local building = false
        for _, q in ipairs(game.construction(yard.id) or {}) do
          if q.name == "AlliedPowerPlant" then
            building = true
          end
        end
        if not building then
          game.build(yard.id, "AlliedPowerPlant")
        end
        return false
      end
      -- (a place next to the yard: around it, further out)
      for r = 250, 600, 50 do
        for k = 0, 15 do
          local a = k * math.pi / 8
          local x, y = yard.x + r * math.cos(a), yard.y + r * math.sin(a)
          if game.canPlace(yard.id, "AlliedPowerPlant", x, y) then
            placed = { x, y }
            game.place(yard.id, "AlliedPowerPlant", x, y)
            return false
          end
        end
      end
      return false
    end },
  { "the enemies defeated (the computers do not play yet): VICTORIOUS", 30000, function()
      if not defeated then
        local n = game.testDefeatEnemies()
        print("twelve: " .. tostring(n) .. " of the enemies' things destroyed")
        defeated = true
        return false
      end
      local st = endgame.state()
      return game.result() == "victory" and st ~= nil
    end, function()
      return tostring(game.result())
    end },
  { "the game left by itself: its statistics, twelve players, the victory's music", 90000, function()
      local st = postgame.state()
      local m = game.musicState()
      return game.mode() == "shell" and shell.current() == "postgame" and not shell.busy() and st ~= nil
             and #st.players == PLAYERS and postgame.music() == "StatsWinTrack" and m.event == "StatsWinTrack"
    end, function()
      local st = postgame.state()
      return string.format("%s %s, %s players, music %s", game.mode(), tostring(shell.current()),
                           tostring(st and #st.players), tostring(game.musicState().event))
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
    print(string.format("twelve: %d passed, %d failed", passed, failed))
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
