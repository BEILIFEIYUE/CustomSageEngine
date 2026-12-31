-- tests/challenge/one.lua -- one of Uprising's 50 Commander's Challenges, started as its setup starts it (game.startChallenge) and left
-- alone for CAMPAIGN_FRAMES (default 900); then the enemies are destroyed (game.testDefeatEnemies): it is won. CAMPAIGN_MISSION=1..50, so
-- that several can run at once. The computers of number 15 wait first: 1500 frames for it.
--   customsageengine.exe ... -raugame <Uprising dir> -win -ra3ui tests/challenge/one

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

local phase, ticks, last, timer = "start", 0, 0, nil
if game.fastForward then game.fastForward(true) end
timer = ui.every(50, function()
  ticks = ticks + 1
  local mode = game.mode()
  if phase == "start" then
    if mode ~= "shell" or shell.busy() then return end
    if not expect(scenario ~= nil, "is in the data") then ui.cancel(timer) finish() return end
    local ok, why = game.startChallenge(scenario.uiName, "Soviet")
    if not expect(ok, string.format("starts: %s %s", scenario.mapName:match("([^\\]+)%.map$"), tostring(why or ""))) then ui.cancel(timer) finish() return end
    phase, ticks = "game", 0
  elseif mode == "game" and game.frame() > 0 then
    if last == 0 and game.fastForward then game.fastForward(true) end
    last = game.frame()
    if last < frames then return end
    if phase == "won" then
      if game.result() == "victory" or ticks > 240 then
        ui.cancel(timer)
        expect(game.result() == "victory", "won once the enemies are gone (" .. tostring(game.result()) .. ")")
        finish()
      elseif ticks % 40 == 0 then
        game.testDefeatEnemies()
      end
      return
    end
    local me = game.player()
    expect(me and not me.defeated, string.format("the player is alive at frame %d", last))
    local alive = 0
    for _, p in ipairs(game.players() or {}) do if not p.defeated then alive = alive + 1 end end
    expect(alive == #scenario.enemies + 1, string.format("%d of %d players alive, %d objects", alive, #scenario.enemies + 1, #(game.objects() or {})))
    local idle = {}
    for _, p in ipairs(game.players() or {}) do
      if not p.human and p.money == game.skirmishRules().defaultMoney then idle[#idle + 1] = p.side end
    end
    expect(#idle == 0, "every computer player has begun to build" .. (#idle > 0 and ", not: " .. table.concat(idle, " ") or ""))
    phase, ticks = "won", 0
    game.testDefeatEnemies()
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
