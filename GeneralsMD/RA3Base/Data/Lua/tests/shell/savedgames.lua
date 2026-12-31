-- tests/shell/savedgames.lua -- CustomSageEngine: a mission's own saved game, gone on with from the front end, in a window (alone:
-- several games at once make none; CSE_USER_DATA_DIR: a folder of its own):
--
--   customsageengine.exe ... -win -xres 1280 -yres 720 -ra3ui tests/shell/savedgames
--
-- The Soviets' second mission is played until its script CAMPAIGN_CREATE_AUTO_SAVE has saved it (frame 641) and to frame
-- 660, and left; the front end's LOAD (shell/saveload.lua, "campaign_load") has the saved game; it is chosen and loaded:
-- the same mission, from where it was saved, the same player, and it goes on. The log has "savedgames: ..." lines.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local saveload = require("shell.saveload")

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("savedgames: " .. (ok and "PASS " or "FAIL ") .. text)
end

local first, objects = nil, 0
-- the mission's objectives and what is known of them, as one text
local function goals()
  local out = {}
  for _, o in ipairs((game.tutorial() or {}).objectives or {}) do
    out[#out + 1] = tostring(o.id) .. "=" .. tostring(o.status)
  end
  return table.concat(out, " ")
end
local goalsFirst = nil
local before = #game.savedGames()

local steps = {
  { "the mission starts", 60000, function()
      if game.mode() ~= "shell" or shell.busy() then
        return false
      end
      return (game.startCampaignMission("Soviet", 2, "medium"))
    end },
  { "a script saves it", 240000, function()
      if game.mode() ~= "game" or game.frame() < 660 then
        return false
      end
      goalsFirst = goals()
      first, objects = game.savedGames()[1], #game.objects()
      print(string.format("savedgames: %d before, %d now: %s \"%s\" %s %s %s", before, #game.savedGames(), tostring(first and first.file),
        tostring(first and first.name), tostring(first and first.mapName), tostring(first and first.date), tostring(first and first.time)))
      game.exitGame()
      return first ~= nil and #game.savedGames() == before + 1
    end },
  { "the front end again", 60000, function()
      if game.mode() ~= "shell" or shell.busy() then
        return false
      end
      shell.go("saveload", { mode = "campaign_load" })
      return true
    end },
  { "the saved game is in the list", 20000, function()
      return shell.current() == "saveload" and not shell.busy() and saveload.choose(first.file)
    end },
  { "a picture of the list", 5000, function()
      if game.launch().testPictures then
        game.snapshot("savedgames_list")
      end
      return true
    end },
  { "it is loaded", 5000, function()
      local u = saveload.ui()
      local x0, y0, x1, y1 = u.action.content:bounds()
      ui.input.move((x0 + x1) / 2, (y0 + y1) / 2)
      ui.input.click((x0 + x1) / 2, (y0 + y1) / 2)
      return true
    end },
  { "the game goes on from there", 120000, function()
      return game.mode() == "game" and game.frame() >= 641
    end },
  { "it is the same mission", 100, function()
      local cm, p = game.campaignMission(), game.player()
      print(string.format("savedgames: frame %d, %s mission %s, active %s, %s, %d objects (%d at 660 in the first game)", game.frame(),
        tostring(cm.faction), tostring(cm.mission), tostring(cm.active), tostring(p and p.side), #game.objects(), objects))
      return cm.active and cm.faction == "Soviet" and cm.mission == 2 and p ~= nil and p.side == "Soviet" and game.frame() < 700
    end },
  { "its objectives are as they were", 100, function()
      print("savedgames: objectives " .. goals())
      return #goalsFirst > 0 and goals() == goalsFirst
    end },
  { "it goes on", 60000, function()
      if game.frame() < 760 then
        return false
      end
      if game.launch().testPictures then
        game.snapshot("savedgames_loaded")
      end
      return true
    end },
  { "it is left", 1000, function()
      if game.frame() < 765 then
        return false
      end
      game.exitGame()
      return true
    end },
  { "the front end once more", 60000, function()
      return game.mode() == "shell" and not shell.busy()
    end },
  { "the saved game is deleted", 1000, function()
      return game.deleteSavedGame(first.file) and #game.savedGames() == before
    end },
}

local current, waited = 1, 0
local id
id = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(id)
    print(string.format("savedgames: %d passed, %d failed", passed, failed))
    ui.quit()
    return
  end
  waited = waited + 100
  local ok, done = pcall(st[3])
  if not ok or done or waited > st[2] then
    expect(ok and done, st[1] .. (ok and "" or (": " .. tostring(done))))
    if not (ok and done) then
      current = #steps
    end
    current, waited = current + 1, 0
  end
end)
