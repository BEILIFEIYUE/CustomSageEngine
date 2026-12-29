-- tests/campaign/mapdata_skirmish.lua -- a campaign mission (CAMPAIGN_MISSION, 0: none), then a skirmish in the same session:
-- the skirmish must have the game's own units again, not the mission's. With GGC_RA3_MAP_DATA_LOG=1 the log has the values
-- ("[ra3mapdata] object ...") after each load: the skirmish's are to be the same with a mission before it and without.
local ui = require("ui")
require("main")
local shell = require("shell.shell")

local function template(side)
  for _, f in ipairs(game.factions()) do
    if f.side == side then
      return f.template
    end
  end
end

local mission = (game.launch() or {}).testMission or 1
local step = mission > 0 and "mission" or "skirmish"
local timer
timer = ui.every(100, function()
  if step == "mission" and game.mode() == "shell" and not shell.busy() then
    local ok, err = game.startCampaignMission(({ "Soviet", "Allies", "Japan" })[(mission - 1) // 9 + 1], (mission - 1) % 9 + 1, "medium")
    print("mapdata: " .. (ok and "PASS " or "FAIL ") .. "the mission starts " .. tostring(err or ""))
    step = "leave"
  elseif step == "leave" and game.mode() == "game" and game.frame() > 30 then
    game.exitGame()
    step = "skirmish"
  elseif step == "skirmish" and game.mode() == "shell" and not shell.busy() then
    local ok, err = game.startSkirmish{ map = "map_mp_2_feasel1", money = 10000, slots = {
      { state = "player", faction = template("Soviet"), color = 0, team = -1, position = -1 },
      { state = "medium", faction = template("Allies"), color = 1, team = -1, position = -1 } } }
    print("mapdata: " .. (ok and "PASS " or "FAIL ") .. "the skirmish starts " .. tostring(err or ""))
    step = "end"
  elseif step == "end" and game.mode() == "game" and game.frame() > 30 then
    print("mapdata: DONE")
    ui.cancel(timer)
    ui.quit()
  end
end)
