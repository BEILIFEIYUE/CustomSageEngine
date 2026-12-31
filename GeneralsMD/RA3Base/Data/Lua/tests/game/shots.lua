-- tests/game/shots.lua -- CustomSageEngine (R7.8 (6)): pictures of the in-game interface at the window's size, as
-- tools/ra3/scenarios/shots.txt runs it (windowed, at the game's own speed; VK8_DUMP_DIR: where they go):
--   hud_selection: the interface, the local player's units selected (the selection panel, the build bar, the radar,
--                  the power meter);
--   hud_techstore: the secret protocols' store open;
--   hud_pause:     the pause menu (the game stands still: taken on the interface's time);
--   hud_victory:   the end of the game, VICTORIOUS (the scenario kills the enemy at frame 420).
-- The log has "[ra3scenario] ... lua: shots: ..." lines.

local ui = require("ui")
local experience = require("hud.experience")
local techstore = require("hud.techstore")
local pausemenu = require("hud.pausemenu")
local endgame = require("hud.endgame")

local function center(obj)
  local x0, y0, x1, y1 = obj:bounds()
  return (x0 + x1) / 2, (y0 + y1) / 2
end

-- a click on an object of the interface, only when the mouse at its middle is over it
local function click(obj)
  if not obj or not obj.alive then
    return false
  end
  local x, y = center(obj)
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

local function shot(name)
  game.snapshot(name)
  scenario.log("shots: " .. name)
end

local frames = {}

frames[1] = function()
  if not ui.screen("tacticalhud") then
    ui.show("tacticalhud", nil, require("hud.tactical"))
  end
end

-- a box around the units with the mouse (as the player selects them: the selection panel shows them)
local function boxSelect(names)
  local x0, y0, x1, y1 = 1e9, 1e9, -1e9, -1e9
  for _, name in ipairs(names) do
    local id = scenario.unit(name)
    local o = id and game.object(id)
    local sx, sy = nil, nil
    if o then
      sx, sy = game.toScreen(o.x, o.y, o.z)
    end
    if sx then
      x0, y0, x1, y1 = math.min(x0, sx), math.min(y0, sy), math.max(x1, sx), math.max(y1, sy)
    end
  end
  if x0 < x1 then
    ui.input.gameDrag(x0 - 40, y0 - 50, x1 + 40, y1 + 30)
  end
end

frames[60] = function()
  boxSelect({ "t1", "t2", "t3", "t4", "i1", "i2", "i3", "i4" })
end

frames[90] = function()
  scenario.log(string.format("shots: %d selected", #game.selection()))
  ui.input.move(10, 10)	-- (the mouse out of the way)
end

frames[150] = function()
  shot("hud_selection")
end

frames[180] = function()
  click(experience.storeButton())
end

frames[240] = function()
  scenario.log("shots: the store " .. (techstore.isOpen() and "is open" or "did not open"))
  ui.input.move(10, 10)
  shot("hud_techstore")
end

frames[270] = function()
  techstore.close()
end

frames[300] = function()
  pausemenu.open()
  -- (the game stands still while it is open: the rest on the interface's time)
  ui.after(2500, function()
    ui.input.move(10, 10)
    shot("hud_pause")
    ui.after(1000, function()
      pausemenu.close()
    end)
  end)
end

-- the end of the game: once it is shown, at its loops' middle
local seen = false
for t = 430, 800, 3 do
  frames[t] = function()
    local st = endgame.state()
    if not seen and st and st.shown and ui.screen("tacticalendgamedialog") then
      seen = true
      ui.after(1500, function()
        shot("hud_victory")
      end)
    end
  end
end

return frames
