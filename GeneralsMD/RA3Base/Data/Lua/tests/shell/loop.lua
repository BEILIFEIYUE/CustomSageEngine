-- tests/shell/loop.lua -- CustomSageEngine (R7.8 (5)): a long run of the front end and games, in a window, that nothing grows:
--
--   customsageengine.exe ... -win -xres 1280 -yres 720 -noFPSLimit -ra3ui tests/shell/loop
--
-- CYCLES times, with the mouse: VERSUS > Skirmish, map_mp_2_feasel1, the player's faction by turns (Allies, Soviet,
-- Japan: each one's art read once in the first three), the other slot a computer; BEGIN; in the game a power plant built
-- and put down (game.* commands; not the Empire's), the game played on to PLAY_FRAMES (-noFPSLimit: the logic as fast as it can), then
-- left (the pause menu's way); its statistics; MAIN MENU. At each return to the main menu what the process and the
-- renderer hold (game.resources: private bytes, handles, GDI and USER objects, textures, buffers, GPU memory, pipelines)
-- and the Lua state's memory (after a full collection) go to the log; from the end of the third cycle (every faction
-- seen) to the end of the last none may grow by more than GROWTH allows. Then EXIT. The log has "[ra3lua] loop: ..."
-- lines, "loop: N passed, M failed" at the end.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local skirmish = require("shell.skirmish")
local postgame = require("shell.postgame")

local MAP = "map_mp_2_feasel1"
local CYCLES = 6
local PLAY_FRAMES = 1800	-- (a minute of the game)
local FACTIONS = { "Allies", "Soviet", "Japan" }
local YARDS = { Allies = "AlliedConstructionYard", Soviet = "SovietConstructionYard", Japan = "JapanConstructionYard" }
-- (the Empire's yard makes cores that unfold where they are driven: not put down like these)
local PLANTS = { Allies = "AlliedPowerPlant", Soviet = "SovietPowerPlant" }
local BASELINE = 3	-- the cycle after which nothing new should be read
-- how much may each grow from the baseline to the end
local GROWTH = { privateMB = 48, handles = 32, gdi = 16, user = 16, textures = 8, buffers = 8, gpuUsedMB = 16,
                 pipelines = 16, luaKB = 2048 }

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("loop: " .. (ok and "PASS " or "FAIL ") .. text)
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

local function entry(y, name)
  for _, q in ipairs(game.construction(y.id) or {}) do
    if q.name == name then
      return q
    end
  end
end

-- what is held now (the Lua state's memory after a full collection)
local function sample()
  collectgarbage("collect")
  local r = game.resources()
  r.luaKB = collectgarbage("count")
  return r
end

local function describe(r)
  return string.format("private %.0f MB, handles %d, GDI %d, USER %d, textures %s, buffers %s, GPU %s of %s MB, "
                       .. "pipelines %s, Lua %.0f KB", r.privateMB, r.handles, r.gdi, r.user, tostring(r.textures),
                       tostring(r.buffers), r.gpuUsedMB and string.format("%.0f", r.gpuUsedMB) or "-",
                       r.gpuMB and string.format("%.0f", r.gpuMB) or "-", tostring(r.pipelines), r.luaKB)
end

local samples = {}
local cycle = 0
local memo = {}

local function faction()
  return FACTIONS[(cycle - 1) % #FACTIONS + 1]
end

-- one cycle's steps (memo is cleared at its start)
local CYCLE = {
  { "the main menu", 60000, function()
      return shell.current() == "main" and not shell.busy() and mainmenu.menu() ~= nil
    end },
  { "VERSUS > Skirmish: the skirmish's setup", 15000, function()
      local menu = mainmenu.menu()
      if shell.current() == "skirmish" then
        return not shell.busy() and skirmish.ui() ~= nil
      end
      if menu and not menu:isOpen(3) then
        click(menu:hitRegion(3))
      elseif menu and not memo.opened then
        memo.opened = click(menu:hitRegion(3, 1))
      end
      return false
    end },
  { "the map, the player's faction, a computer", 20000, function()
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
      local slots = u.slots or {}
      if not choose(slots[1].faction, template(faction())) then
        return false
      end
      if not choose(slots[2].status, "easy") then
        return false
      end
      local setup = skirmish.setup()
      return setup.slots[2] and setup.slots[2].state == "easy"
    end },
  { "BEGIN: the game, the in-game interface", 120000, function()
      if not memo.begun and game.mode() == "shell" then
        memo.begun = click(skirmish.ui().play.content)
        return false
      end
      return game.mode() == "game" and ui.screen("tacticalhud") ~= nil and mine(YARDS[faction()])[1] ~= nil
    end },
  { "a power plant built and put down (Allies, Soviet)", 60000, function()
      local y = mine(YARDS[faction()])[1]
      local name = PLANTS[faction()]
      if not name then
        return true
      end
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
    end },
  { "played on, then left: its statistics", 120000, function()
      if not memo.left then
        if game.mode() == "game" and game.frame() >= PLAY_FRAMES then
          memo.left = game.exitGame()
        end
        return false
      end
      return game.mode() == "shell" and shell.current() == "postgame" and not shell.busy()
    end },
  { "MAIN MENU: the main menu", 15000, function()
      if shell.current() == "postgame" and not shell.busy() then
        click(postgame.buttons().mainMenu.content)
        return false
      end
      return shell.current() == "main" and not shell.busy() and mainmenu.menu() ~= nil
    end },
}

local function finish()
  local base, last = samples[BASELINE], samples[#samples]
  if base and last and #samples > BASELINE then
    for _, key in ipairs({ "privateMB", "handles", "gdi", "user", "textures", "buffers", "gpuUsedMB", "pipelines", "luaKB" }) do
      if base[key] and last[key] then
        local grown = last[key] - base[key]
        expect(grown <= GROWTH[key], string.format("%s from the end of cycle %d to the end of cycle %d: %+.1f (at most %+d)",
                                                   key, BASELINE, #samples, grown, GROWTH[key]))
      end
    end
  else
    expect(false, string.format("%d cycles done: too few to compare", #samples))
  end
  print(string.format("loop: %d passed, %d failed", passed, failed))
  local menu = mainmenu.menu()
  if not (menu and click(menu:hitRegion(6))) then
    ui.quit()
  end
end

local current, waited = 1, 0
local id
id = ui.every(100, function()
  if cycle == 0 then
    -- the main menu first: what is held before any game
    if shell.current() == "main" and not shell.busy() and mainmenu.menu() ~= nil then
      print("loop: before the first game: " .. describe(sample()))
      cycle, current, waited, memo = 1, 2, 0, {}
    end
    return
  end
  local st = CYCLE[current]
  if not st then
    -- the cycle is done, back in the main menu
    samples[cycle] = sample()
    print(string.format("loop: cycle %d (%s): %s", cycle, faction(), describe(samples[cycle])))
    if cycle >= CYCLES then
      ui.cancel(id)
      finish()
      return
    end
    cycle, current, waited, memo = cycle + 1, 2, 0, {}
    return
  end
  waited = waited + 100
  local ok, done = pcall(st[3])
  if not ok or done or waited > st[2] then
    if not (ok and done) then
      expect(false, string.format("cycle %d: %s%s", cycle, st[1], ok and "" or (": " .. tostring(done))))
      ui.cancel(id)
      finish()
      return
    end
    current, waited = current + 1, 0
  end
end)
