-- tests/window/bombs.lua -- CustomSageEngine (R10.10): the main menu's front bombs exploding (shell/wall.lua), to look at
-- (-ra3ui tests/window/bombs, VK8_DUMP_DIR: the picture). The first one to explode: the log has each update of it
-- ("bombs: <ms> ms: ..."): its state, timeline frame, place on the screen, rotation; a picture once it is above again
-- (bombs_after; none before: taking one holds the game for a second). Then it quits.

local ui = require("ui")
require("main")
local wall = require("shell.wall")

local watched = nil   -- the index of the bomb watched
local shots = 0
local done = false

local function poll()
  if done then
    return
  end
  local st = wall.state()
  if st and st.fronts then
    for i, b in ipairs(st.fronts) do
      if not watched and b.state == "fire" then
        watched = i
        shots = 1
      end
    end
    local b = watched and st.fronts[watched]
    if b then
      print(string.format("bombs: %.0f ms: %d %s frame %s at %.0f,%.0f-%.0f,%.0f y %.0f rotation %.0f", ui.time(), watched, b.state,
                          tostring(b.frame), b.x0 or -1, b.y0 or -1, b.x1 or -1, b.y1 or -1, b.y or -1, b.rotation or -1))
      shots = shots + 1
      if b.state == "ready" then
        game.snapshot("bombs_after")
        done = true
        ui.after(1000, function()
          ui.quit()
        end)
        return
      end
    end
  end
  ui.after(1, poll)
end

ui.after(3000, poll)
ui.after(40000, function()
  print("bombs: none exploded")
  ui.quit()
end)
