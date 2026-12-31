-- tests/campaign/rau_one.lua -- one of Uprising's campaign missions, till CAMPAIGN_FRAMES: the environment's CAMPAIGN_MISSION
-- counts through the data's catalog (game.campaigns()) in its order. (tests/campaign/one is Red Alert 3's.)
local ui = require("ui")
require("main")
local shell = require("shell.shell")

local launch = game.launch()
local number, frames = launch.testMission or 1, launch.testFrames or 900
local passed, failed = 0, 0
local function expect(ok, text)
  if ok then passed = passed + 1 else failed = failed + 1 end
  print(string.format("rau_campaign: %s %02d %s", ok and "PASS" or "FAIL", number, text))
  return ok
end

local queue = {}
for _, f in ipairs(game.campaigns() or {}) do
  for i, m in ipairs(f.missions or {}) do
    queue[#queue + 1] = { faction = f.faction, mission = i, map = m.mapName or "?" }
  end
end
local item = queue[number]

local phase, ticks, last, timer = "start", 0, 0, nil
local function finish()
  ui.cancel(timer)
  print(string.format("rau_campaign: DONE %02d (%d passed, %d failed)", number, passed, failed))
  ui.quit()
end

timer = ui.every(50, function()
  ticks = ticks + 1
  local mode = game.mode()
  if phase == "start" then
    if mode ~= "shell" or shell.busy() then return end
    if not expect(item ~= nil, string.format("is one of the data's %d missions", #queue)) then finish() return end
    local ok, why = game.startCampaignMission(item.faction, item.mission, "medium")
    if not expect(ok == true, string.format("starts: %s %d %s %s", item.faction, item.mission, item.map, tostring(why or ""))) then finish() return end
    phase, ticks = "game", 0
  elseif mode == "game" and game.frame() > 0 then
    last = game.frame()
    if last < frames then return end
    local me = game.player()
    expect(me and not me.defeated, string.format("the player (%s) is alive at frame %d", tostring(me and me.side), last))
    local objects = #(game.objects() or {})
    expect(objects >= 5, string.format("%d objects", objects))
    finish()
  elseif last > 0 and mode == "shell" then
    expect(false, "over by itself after frame " .. last)
    finish()
  elseif ticks > 1200 and last == 0 then
    expect(false, "does not get into the game")
    finish()
  end
end)
