-- tests/game/hudclipskin.lua -- CustomSageEngine (E264 12-15: the user's report, the build bar's tabs in the Allies' pictures): every clip of the
-- in-game interface that has the factions' frames shows the player's faction's, whenever it was made, as
-- tools/ra3/scenarios/hudclipskin_soviet.txt / hudclipskin_japan.txt set it up (the player Soviet / Japanese, a barracks, a war
-- factory, ... of the player's, so that the tabs and the sub-tabs are there):
--   1. the seven tabs at each of their states (disabled, up, over, down, selected);
--   2. each page shown in turn: its tabs, sub-tabs, buttons, arrows: the whole interface looked over.
-- With HUDCLIPSKIN_OLD (tests/game/hudclipskinold.lua, CSE_RA3_HUD_CLIP_SKIN_OLD=1, the o runs): some are left in the Allies'.
-- No mouse wanted: it runs without graphics too. What it checks goes to scenario.expect.

local ui = require("ui")
local hud = require("hud.tactical")
local bar = require("hud.commandbar")

local HEADLESS = game.launch and game.launch().headless
local OLD = rawget(_G, "HUDCLIPSKIN_OLD") == true
local STATES = { "_disabled", "_up", "_over", "_down", "_selected" }

-- the clips down from obj that are not at the faction's frame though they have it (its first frames are the Allies', 10 for each
-- faction; looking sends one that is wrong to its place and back)
local function wrong(obj, faction, path, out, seen)
  if not obj or obj.kind ~= "movieclip" then
    return
  end
  local was = obj.frame
  if obj.frames == 30 and was and obj:gotoAndStop(faction) then
    local want = obj.frame
    seen.n = seen.n + 1
    if was < want or was > want + 9 then
      out[#out + 1] = path .. " at " .. was .. " (want " .. want .. ")"
    end
    obj:gotoAndStop(was)
  end
  for _, c in ipairs(obj:children()) do
    wrong(c, faction, path .. "." .. ((c.name and c.name ~= "") and c.name or "#" .. tostring(c.depth)), out, seen)
  end
end

local bad = 0
local function look(what, obj)
  local out, seen = {}, { n = 0 }
  wrong(obj, hud.faction(), what, out, seen)
  bad = bad + #out
  for i = 1, math.min(#out, 12) do
    scenario.log("hudclipskin: " .. out[i])
  end
  scenario.log(string.format("hudclipskin: %s: %d faction clips, %d wrong", what, seen.n, #out))
  if not OLD then
    scenario.expect(seen.n > 0 and #out == 0, string.format("%s: at the faction's frames (%d clips, %d not)", what, seen.n, #out))
  end
end

local frames = {}
frames[30] = function()
  if not ui.screen("tacticalhud") then
    ui.show("tacticalhud", nil, hud)
  end
end

local function tick(ms)
  if HEADLESS then
    ui.update(ms)
  end
end
for t = 33, 400, 3 do
  frames[t] = function()
    tick(200)
  end
end

-- 1: the states, by hand (the bar puts the tabs back at its own next change)
frames[90] = function()
  scenario.expect(hud.faction() ~= "Allies", "the player is not the Allies (" .. tostring(hud.faction()) .. ")")
  for _, state in ipairs(STATES) do
    for k = 0, 6 do
      local tab = bar.tab(k)
      local was = tab.label
      tab:gotoAndPlay(state)
      look("tab " .. k .. " " .. state, tab)
      if was then
        tab:gotoAndPlay(was)
      end
    end
  end
end

-- 2: the pages
for k = 1, 6 do
  frames[90 + k * 30 + 1] = function()
    scenario.log("hudclipskin: page " .. k .. " taken: " .. tostring(bar.select(k)))
  end
  frames[90 + k * 30 + 19] = function()
    look("page " .. k, ui.screen("tacticalhud"))
    if not HEADLESS and game.snapshot then
      game.snapshot("hudclipskin_page" .. k)
    end
  end
end

frames[310] = function()
  if OLD then
    scenario.expect(bad > 0, "o: clips made anew are left in the Allies' frames (" .. bad .. ")")
  end
end

return frames
