-- tests/window/compare.lua -- CustomSageEngine (R10.2): pictures to hold against Red Alert 3's own, in a window:
--
--   customsageengine.exe ... -win -xres 2048 -yres 1152 -ra3ui tests/window/compare     (VK8_DUMP_DIR: where they go)
--
-- the main menu (compare_menu), then a skirmish on map_mp_2_feasel1 as a player sets it up (40000 to start with, the
-- local player Allies on the second start position, yellow; a medium Soviet computer on the first): the view as the
-- game starts (compare_start), the construction yard selected with a click of the real mouse, the mouse still over it
-- (compare_hover: R10.4, its outline white), then moved away (compare_selected: the outline of what is selected).
-- Then it quits. The log has "[ra3lua] compare: ..." lines.

local ui = require("ui")
require("main")

local function say(fmt, ...)
  print("compare: " .. string.format(fmt, ...))
end

local function find(list, field, want)
  for _, e in ipairs(list) do
    if e[field] and string.lower(tostring(e[field])) == want then
      return e
    end
  end
end

local function colorIndex(rgb)
  -- the colour nearest to rgb (0xRRGGBB): its index in game.colors()
  local best, bestD = 0, nil
  for i, c in ipairs(game.colors()) do
    local r, g, b = (c.color >> 16) & 255, (c.color >> 8) & 255, c.color & 255
    local d = (r - (rgb >> 16 & 255)) ^ 2 + (g - (rgb >> 8 & 255)) ^ 2 + (b - (rgb & 255)) ^ 2
    if not bestD or d < bestD then
      best, bestD = i - 1, d
    end
  end
  return best
end

ui.after(4000, function()
  game.snapshot("compare_menu")
end)

ui.after(5000, function()
  local factions = game.factions()
  local allies, soviet = find(factions, "side", "allies"), find(factions, "side", "soviet")
  local ok, why = game.startSkirmish({
    map = "map_mp_2_feasel1",
    money = 40000,
    slots = {
      { state = "player", faction = allies and allies.template or -1, color = colorIndex(0xffd700), position = 1 },
      { state = "medium", faction = soviet and soviet.template or -1, color = colorIndex(0xff0000), position = 0 },
    },
  })
  say("skirmish started: %s %s", tostring(ok), tostring(why or ""))
end)

-- in the game: the start's view, then the yard selected
local started, shots = nil, 0
local function poll()
  if game.inGame() and not started then
    started = game.frame()
  end
  if started and game.frame() >= started + 90 and shots == 0 then
    shots = 1
    game.snapshot("compare_start")
    local me = game.localPlayer()
    local id = game.objects({ owner = me, template = "AlliedConstructionYard" })[1]
    local yard = id and game.object(id)
    if yard then
      local x, y = game.toScreen(yard.x, yard.y, yard.z + 20)
      say("the yard at %.0f, %.0f: on screen %s, %s", yard.x, yard.y, tostring(x), tostring(y))
      if x then
        ui.input.win32("move", x, y)
        ui.input.win32("leftDown", x, y)
        ui.after(120, function()
          ui.input.win32("leftUp", x, y)
        end)
      end
    end
  elseif shots == 1 and game.frame() >= started + 150 then
    shots = 2
    game.snapshot("compare_hover")
    say("%d selected", #game.selection())
    -- the mouse off the yard, onto the water
    ui.input.win32("move", 300, 650)
  elseif shots == 2 and game.frame() >= started + 180 then
    shots = 3
    game.snapshot("compare_selected")
    ui.after(1000, function()
      ui.quit()
    end)
  end
  if shots < 3 then
    ui.after(100, poll)
  end
end
ui.after(5100, poll)
