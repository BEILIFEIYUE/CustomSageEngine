-- tests/challenge/play.lua -- one of Uprising's Commander's Challenges played from the front end, its setup's PLAY button to its
-- results and back to the world map (the enemies' things that count are destroyed at once: game.testDefeatEnemies):
--   customsageengine.exe ... -raugame <Uprising dir> -win -ra3ui tests/challenge/play
-- the environment's CAMPAIGN_MISSION=1..50 (1). The test's own profile (RA3ProfilesTest.ini), made anew.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local setup = require("shell.scenariosetup")
local results = require("shell.scenariopostgame")
local pausemenu = require("hud.pausemenu")
local scenariopause = require("hud.scenariopause")
local experience = require("hud.experience")

local number = game.launch().testMission or 1
local passed, failed = 0, 0
local memo = {}

local function expect(ok, text)
  if ok then passed = passed + 1 else failed = failed + 1 end
  print(string.format("challenge_play: %s %02d %s", ok and "PASS" or "FAIL", number, text))
  return ok
end

local function click(obj)
  local x0, y0, x1, y1
  if obj and obj.alive then x0, y0, x1, y1 = obj:bounds() end
  if not x0 then return false end
  ui.input.move((x0 + x1) / 2, (y0 + y1) / 2)
  ui.input.click((x0 + x1) / 2, (y0 + y1) / 2)
  return true
end

local function pressed(button)
  return button and click(button.clip or button.content or button.holder)
end

game.resetScenarioState(true, true)
local catalog = game.scenarioCatalog()
local scenario, other
for _, sc in ipairs(catalog.scenarios) do
  if sc.number == number then scenario = sc elseif not other and sc.unitUnlockObject ~= scenario then other = sc end
end

local function recordOf(state)
  for _, r in ipairs(state.records) do
    if r.uiName == scenario.uiName then return r end
  end
end

local steps = {
  { "the setup", function()
      if shell.current() ~= "main" or shell.busy() then return false end
      return shell.go("scenariosetup", { scenario = scenario.uiName, faction = "Allies" })
    end },
  { "PLAY", function()
      if shell.current() ~= "scenariosetup" or shell.busy() then return false end
      local play = setup.ui().play
      if not pressed(play) then setup.play() end
      return true
    end },
  { "the game", function()
      if game.mode() ~= "game" or game.frame() < 30 then return false end
      local c = game.challenge()
      expect(c.active and c.uiName == scenario.uiName and c.faction == "Allies", "the game is the challenge " .. tostring(c.uiName))
      expect(#(game.players() or {}) >= #scenario.enemies + 1, #scenario.enemies .. " enemies")
      expect(game.canMake(game.localPlayer(), scenario.unitUnlockObject) == false, scenario.unitUnlockObject .. " is locked")
      local free
      for _, u in ipairs(catalog.units) do
        if u.unlockedByNumber == 0 and u.faction == "Allies" then free = free or u.objectName end
      end
      expect(game.canMake(game.localPlayer(), free) == true, tostring(free) .. " is not")
      expect(game.result() == nil, "it goes on")
      expect(game.player().money == game.skirmishRules().defaultMoney, "the skirmishes' starting money: " .. game.player().money)
      return true
    end },
  { "the pause menu", function()
      if not memo.paused then
        memo.paused = pausemenu.open()
        memo.at = ui.time()
        return false
      end
      if ui.time() - memo.at < 700 then return false end
      local t = scenariopause.texts() or {}
      expect(scenariopause.isOpen() and t.PauseMenu_scenarioName == scenario.title and t.PauseMenu_parTime == scenario.parTimeFormatted,
             "its pause menu: " .. tostring(t.PauseMenu_scenarioName) .. ", par " .. tostring(t.PauseMenu_parTime))
      expect(game.paused(), "the game stands still")
      pausemenu.close()
      expect(not pausemenu.isOpen() and not game.paused(), "and goes on")
      return true
    end },
  { "no red alert without a fund", function()
      if not memo.threat then
        memo.threat = game.testThreat(1000000)
        memo.at = game.frame()
        return false
      end
      if game.frame() < memo.at + 5 then return false end
      local _, open = experience.redAlertButton()
      expect(game.challenge().redAlertReady == false and not open and not game.redAlert(), "no fund, no red alert")
      return true
    end },
  { "again", function()
      memo.frame = game.frame()
      return expect(game.restartChallenge() == true, "started again")
    end },
  { "the game again", function()
      if game.mode() ~= "game" or game.frame() >= memo.frame or game.frame() < 30 then return false end
      expect(game.challenge().active and game.challenge().uiName == scenario.uiName, "the same challenge")
      expect(game.canMake(game.localPlayer(), scenario.unitUnlockObject) == false, "its unit is still locked")
      memo.killed = game.testDefeatEnemies()
      memo.at = ui.time()
      return true
    end },
  { "the results", function()
      if shell.current() ~= "scenariopostgame" or shell.busy() then
        if game.mode() == "game" and ui.time() - memo.at > 4000 and not game.result() then
          memo.at = ui.time()
          memo.killed = game.testDefeatEnemies()		-- (the map's scripts can bring more)
        end
        return false
      end
      local st = game.scenarioState()
      local pg, r = st.lastPostGame or {}, recordOf(st)
      expect(r.completed and r.bestTimeSeconds > 0 and r.bestTimeSeconds < 300, "won in " .. tostring(r.bestTimeSeconds) .. " s")
      local time = math.floor(scenario.parTimeSeconds / pg.completionSeconds * scenario.parTimeScoreBonus)
      expect(math.abs(pg.parBonus - time) <= 1 and pg.difficultyBonus == scenario.difficultyScoreBonus,
             string.format("time bonus %d, difficulty bonus %d", pg.parBonus, pg.difficultyBonus))
      local total = (pg.parBonus + pg.difficultyBonus) * math.min(pg.efficiency, scenario.maxEfficiencyMultiplier)
      expect(math.abs(pg.totalBonus - math.floor(total)) <= 1 and pg.emergencyFund == pg.totalBonus,
             string.format("efficiency %.2f, reward %d, fund %d", pg.efficiency, pg.totalBonus, pg.emergencyFund))
      expect(results.continueFlow(), "CONTINUE")
      return true
    end },
  { "the unlocked unit", function()
      if shell.busy() or shell.current() == "scenariopostgame" then return false end
      expect(shell.current() == "scenariounlocks", "the unit it unlocks is shown (" .. tostring(shell.current()) .. ")")
      return shell.go("scenariosetup", { scenario = scenario.uiName, faction = "Allies" })
    end },
  { "a second time, with a fund", function()
      if shell.current() ~= "scenariosetup" or shell.busy() then return false end
      -- enough for a red alert: as if won again and again
      for _ = 1, 200 do
        if (game.scenarioState().emergencyFund or 0) >= 20000 then break end
        game.completeScenario(scenario.uiName, 10, "Allies")
      end
      memo.fund = game.scenarioState().emergencyFund
      return setup.play()
    end },
  { "the red alert", function()
      if game.mode() ~= "game" or game.frame() < 30 then return false end
      if not memo.second then
        memo.second = true
        expect(game.canMake(game.localPlayer(), scenario.unitUnlockObject) == true, scenario.unitUnlockObject .. " is no longer locked")
        game.testThreat(1000000)
        memo.at = game.frame()
        return false
      end
      if game.frame() < memo.at + 30 then return false end
      local button, open = experience.redAlertButton()
      expect(button ~= nil and open, "the red alert's button is out")
      memo.money = game.player().money
      if not click(button and button:child("button")) then game.redAlert() end
      memo.at = game.frame()
      return true
    end },
  { "its money", function()
      local c = game.challenge()
      if game.frame() < memo.at + 5 then return false end
      if not memo.taken then
        memo.taken = true
        expect(c.fundTaken and c.redAlert, "the red alert is on")
        memo.left = game.scenarioState().emergencyFund
        expect(memo.fund - memo.left == math.min(memo.fund, catalog.maxRedAlertDeposit), "the fund is taken: " .. (memo.fund - memo.left))
      end
      if c.redAlert and game.frame() < memo.at + 3000 then return false end
      expect(not c.redAlert, "it is over after " .. (game.frame() - memo.at) .. " frames")
      expect(game.player().money - memo.money >= memo.fund - memo.left, "the money came: " .. (game.player().money - memo.money))
      expect(game.player().threat < 100, "the threat is gone")
      game.testDefeatEnemies()
      memo.at = ui.time()
      return true
    end },
  { "no reward", function()
      if shell.current() ~= "scenariopostgame" or shell.busy() then
        if game.mode() == "game" and ui.time() - memo.at > 4000 and not game.result() then
          memo.at = ui.time()
          game.testDefeatEnemies()
        end
        return false
      end
      local pg = game.scenarioState().lastPostGame
      expect(pg.completionSeconds == 5999 and pg.emergencyFund == memo.left, "the time counts as 99:59, no reward")
      return setup ~= nil and shell.go("scenariosetup", { scenario = scenario.uiName, faction = "Allies" })
    end },
  { "left", function()
      if not memo.third then
        if shell.current() ~= "scenariosetup" or shell.busy() then return false end
        memo.third = setup.play()
        return false
      end
      if game.mode() ~= "game" or game.frame() < 20 then return false end
      game.exitGame()
      return true
    end },
  { "the setup after leaving", function()
      if game.mode() ~= "shell" or shell.busy() or not shell.current() then return false end
      expect(shell.current() == "scenariosetup" and setup.state().scenario == scenario.uiName, "left: its setup again (" .. shell.current() .. ")")
      expect(game.scenarioState().lastPostGame.completionSeconds == 5999, "nothing was won")
      return true
    end },
}

if game.fastForward then game.fastForward(true) end
local at, since, timer = 1, ui.time(), nil
timer = ui.every(60, function()
  local step = steps[at]
  local ok, done = true, true
  if step then ok, done = pcall(step[2]) end
  if step and not ok then expect(false, step[1] .. ": " .. tostring(done)) at = #steps + 1 end
  if step and ok and done then at, since = at + 1, ui.time() end
  if step and ok and not done and ui.time() - since > 45000 then
    expect(false, string.format("%s: nothing for 45 s (mode %s, screen %s, frame %s)", step[1], game.mode(), tostring(shell.current()),
                                tostring(game.inGame() and game.frame())))
    at = #steps + 1
  end
  if at > #steps then
    ui.cancel(timer)
    print(string.format("challenge_play: DONE %02d (%d passed, %d failed)", number, passed, failed))
    ui.quit()
  end
end)
