-- tests/game/radarjam.lua -- CustomSageEngine (12-24): the in-game interface's radar jammed and hacked, as the scenario
-- tools/ra3/scenarios/radarjam.txt has it: open; jammed, its cover shut, the message over it counting down (B198A0, AE5FE0,
-- AEF1C0); back, the message gone. In a window with VK8_DUMP_DIR: radarjam_<frame>.bmp.

local ui = require("ui")
local hud = require("hud.tactical")
local radar = require("hud.radar")

local HEADLESS = game.launch and game.launch().headless
local EVERY = 3

local function message()
  local screen = ui.screen("tacticalhud")
  return screen and screen:find("upperSidebarLayer.upperSidebar.radar.jammedMessage")
end

local function said()
  local mc = message()
  local field = mc and mc:children()[1]
  return mc ~= nil and mc.visible, field and field.text or ""
end

local function check(t)
  local shown, text = said()
  local last = text:match("[^\r\n]*$")
  if t == 90 then
    scenario.expect(radar.isOpen() and not shown, "open, no message")
  elseif t == 201 then
    scenario.expect(not radar.isOpen() and shown and last == "Back Online In: 0:04", "jammed: shut, \"" .. last .. "\"")
  elseif t == 450 then
    scenario.expect(radar.isOpen() and not shown, "open again, no message")
  end
end

local function tick(t)
  if not ui.screen("tacticalhud") then
    ui.show("tacticalhud", nil, hud)
  end
  if HEADLESS then
    ui.update(EVERY * 1000 / 15)
  end
  if t == 90 or t == 201 or t == 450 then
    check(t)
  end
  if not HEADLESS and game.snapshot and (t == 201 or t == 510 or t == 600 or t == 750) then
    game.snapshot("radarjam_" .. t)
  end
end

local frames = {}
for t = 30, 750, EVERY do
  frames[t] = tick
end
return frames
