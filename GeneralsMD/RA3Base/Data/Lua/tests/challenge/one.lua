-- tests/challenge/one.lua -- one of Uprising's 50 Commander's Challenges, started as its data says and left alone:
-- the environment's CAMPAIGN_MISSION=1..50 and CAMPAIGN_FRAMES (default 900), so that several can run at once.
--   generalszh.exe ... -raugame <Uprising dir> -win -ra3ui tests/challenge/one

local ui = require("ui")
require("main")
local shell = require("shell.shell")

local launch = game.launch()
local number = launch.testMission or 1
local frames = launch.testFrames or 900
local passed, failed = 0, 0

local function expect(ok, text)
  if ok then passed = passed + 1 else failed = failed + 1 end
  print(string.format("challenge: %s %02d %s", ok and "PASS" or "FAIL", number, text))
  return ok
end

local function finish()
  print(string.format("challenge: DONE %02d (%d passed, %d failed)", number, passed, failed))
  ui.quit()
end

local scenario
for _, sc in ipairs((game.scenarioCatalog() or {}).scenarios or {}) do
  if sc.number == number then scenario = sc end
end

local function factionOf(side)
  for _, f in ipairs(game.factions() or {}) do
    if f.side == side and (f.name or ""):find("^Faction") then return f.template end
  end
end

local function slotsOf(sc)
  local slots = { { state = "player", faction = factionOf("Soviet"), color = 0, team = sc.playerTeam - 1, position = sc.playerStartPosition - 1 } }
  for i, e in ipairs(sc.enemies) do
    slots[#slots + 1] = { state = e.difficulty:lower(), faction = factionOf(e.faction), color = i, team = e.team - 1,
                          position = e.startPosition - 1, personality = e.personality }
  end
  return slots
end

local phase, ticks, last, timer = "start", 0, 0, nil
timer = ui.every(50, function()
  ticks = ticks + 1
  local mode = game.mode()
  if phase == "start" then
    if mode ~= "shell" or shell.busy() then return end
    if not expect(scenario ~= nil, "is in the data") then ui.cancel(timer) finish() return end
    local map = scenario.mapName:match("([^\\]+)%.map$")
    local ok, why = game.startSkirmish{ map = map, money = 10000, slots = slotsOf(scenario), scenario = scenario.uiName }
    if not expect(ok, string.format("starts: %s %s", map, tostring(why or ""))) then ui.cancel(timer) finish() return end
    phase, ticks = "game", 0
  elseif mode == "game" and game.frame() > 0 then
    last = game.frame()
    if last < frames then return end
    ui.cancel(timer)
    local me = game.player()
    expect(me and not me.defeated, string.format("the player is alive at frame %d", last))
    local alive = 0
    for _, p in ipairs(game.players() or {}) do if not p.defeated then alive = alive + 1 end end
    expect(alive == #scenario.enemies + 1, string.format("%d of %d players alive, %d objects", alive, #scenario.enemies + 1, #(game.objects() or {})))
    finish()
  elseif last > 0 and mode == "shell" then
    ui.cancel(timer)
    expect(false, "over by itself after frame " .. last)
    finish()
  elseif ticks > 1200 and last == 0 then
    ui.cancel(timer)
    expect(false, "does not get into the game")
    finish()
  end
end)
