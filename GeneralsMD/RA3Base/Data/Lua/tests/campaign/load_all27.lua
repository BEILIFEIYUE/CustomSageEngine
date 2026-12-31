-- tests/campaign/load_all27.lua -- CustomSageEngine (Route 3, Batch R3-2): automated end-to-end 3D mission load,
-- opening script/trigger execution (15+ logic frames), VictoryConditions keep-alive, MissionObjectives,
-- and clean map-stream unload verification across all 27 official Red Alert 3 (1.12) campaign missions
-- (Soviet 1..9, Allies 1..9, Japan 1..9).

local ui = require("ui")
require("main")
local shell = require("shell.shell")

-- minFrames: how long each mission runs (30: the opening scripts only)
local function runRange(firstArg, lastArg, forcedDiff, minFrames)
  minFrames = minFrames or 30
  local passed, failed = 0, 0
  local function expect(ok, text)
    if ok then
      passed = passed + 1
    else
      failed = failed + 1
    end
    print("campaign_all27: " .. (ok and "PASS " or "FAIL ") .. text)
    return ok
  end

  local catalog = (game.campaigns and game.campaigns()) or {}
  local byFaction = {}
  for _, f in ipairs(catalog) do
    if f and f.faction then
      byFaction[f.faction] = f
    end
  end

  local ORDER = { "Soviet", "Allies", "Japan" }
  local DIFFS = { "easy", "medium", "hard" }

  local queue = {}
  for _, fac in ipairs(ORDER) do
    local f = byFaction[fac]
    local ms = (f and f.missions) or {}
    expect(#ms >= 9, string.format("%s campaign has 9 missions in catalog (got %d)", fac, #ms))
    for mIdx = 1, math.min(9, #ms) do
      local diff = (forcedDiff and forcedDiff ~= "") and forcedDiff or DIFFS[((#queue) % #DIFFS) + 1]
      queue[#queue + 1] = {
        seq = #queue + 1,
        faction = fac,
        mission = mIdx,
        difficulty = diff,
        mapName = ms[mIdx].mapName or "?",
        id = ms[mIdx].id or string.format("%s_%d", fac, mIdx),
      }
    end
  end

  expect(#queue == 27, "27 official RA3 campaign missions queued (got " .. tostring(#queue) .. ")")

  local firstSeq = math.max(1, tonumber(firstArg) or 1)
  local lastSeq = math.min(#queue, tonumber(lastArg) or #queue)

  local idx = firstSeq
  local phase = "start"
  local shotOf = nil
  local waitTicks = 0
  local lastFrame = 0
  local totalTicks = 0
  local timerId

  timerId = ui.every(50, function()
    totalTicks = totalTicks + 1
    if totalTicks > 24000 + 27 * minFrames * 2 then
      expect(false, string.format("global timeout at mission #%d phase=%s mode=%s", idx, tostring(phase), tostring(game.mode())))
      ui.cancel(timerId)
      ui.quit()
      return
    end

    local mode = game.mode()
    if phase == "start" then
      if mode ~= "shell" or shell.busy() then
        return
      end
      if idx > lastSeq then
        print(string.format("campaign_all27: DONE (%d passed, %d failed)", passed, failed))
        ui.cancel(timerId)
        ui.quit()
        return
      end
      local item = queue[idx]
      local ok, err = game.startCampaignMission(item.faction, item.mission, item.difficulty)
      expect(ok == true, string.format("[%02d/27] start %s M%d (%s) map=%s err=%s",
        item.seq, item.faction, item.mission, item.difficulty, item.mapName, tostring(err)))
      if not ok then
        idx = idx + 1
        return
      end
      local cm = game.campaignMission and game.campaignMission() or {}
      expect(cm.active == true and cm.faction == item.faction and cm.mission == item.mission,
        string.format("[%02d/27] campaignMission active state (%s M%d)", item.seq, tostring(cm.faction), tonumber(cm.mission or 0)))
      phase = "wait_game"
      waitTicks = 0
      lastFrame = 0
    elseif phase == "wait_game" then
      waitTicks = waitTicks + 1
      if mode == "game" then
        lastFrame = game.frame()
      end
      if mode == "shell" and lastFrame > 0 then
        -- the mission's own scripts ended it (nobody plays the units here)
        local item = queue[idx]
        expect(false, string.format("[%02d/27] %s M%d over by itself after frame %d",
          item.seq, item.faction, item.mission, lastFrame))
        idx = idx + 1
        phase = "start"
      elseif mode == "game" and game.frame() >= minFrames and shotOf ~= idx then
        -- a picture of it first (when VK8_DUMP_DIR says where they go), and where it is played
        shotOf = idx
        if game.launch().testPictures then
          game.snapshot(string.format("mission%02d", queue[idx].seq))
        end
        local area = game.tutorial() or {}
        print(string.format("campaign_all27: [%02d/27] map area %d,%d size %d x %d", queue[idx].seq,
          math.floor(area.mapMinX or 0), math.floor(area.mapMinY or 0), math.floor(area.mapWidth or 0), math.floor(area.mapHeight or 0)))
      elseif mode == "game" and game.frame() >= minFrames then
        local item = queue[idx]
        local p = game.player()
        local tut = game.tutorial()
        local objs = (tut and tut.objectives) or {}
        local allUnits = game.objects() or {}
        local linfo = (game.loadInfo and game.loadInfo()) or {}
        local cm = (game.campaignMission and game.campaignMission()) or {}
        local aiList = cm.aiPlayers or {}
        local activeAICount = 0
        local coopSummary = "none"
        local partners = {}
        for _, ai in ipairs(aiList) do
          if ai.partner then
            partners[#partners + 1] = tostring(ai.name)
          end
          if ai.active and ai.campaignMode and tostring(ai.personality or "") ~= "" then
            activeAICount = activeAICount + 1
          end
          if tostring(ai.name or ""):lower() == "player_2" then
            coopSummary = string.format("%s(lvl=%s,coop=%s,build=%s)",
              tostring(ai.personality), tostring(ai.level), tostring(ai.coopAllowed), tostring(ai.buildStarted))
          end
        end
        expect(p ~= nil and p.side == item.faction,
          string.format("[%02d/27] %s M%d local player side == %s (got %s)",
            item.seq, item.faction, item.mission, item.faction, tostring(p and p.side)))
        expect(p ~= nil and not p.defeated,
          string.format("[%02d/27] %s M%d local player alive at frame %d",
            item.seq, item.faction, item.mission, game.frame()))
        if tut and tut.coopAIPresent ~= nil then
          expect(tut.coopAIPresent == (#partners == 1),
            string.format("[%02d/27] %s M%d co-commander %s, order panel %s, its buttons %s",
              item.seq, item.faction, item.mission, partners[1] or "none", tut.coopAIPresent and "there" or "gone",
              tut.coopAIEnabled and "on" or "off"))
        end
        expect(#objs >= 1,
          string.format("[%02d/27] %s M%d MissionObjectives loaded (%d defined)",
            item.seq, item.faction, item.mission, #objs))
        expect(#allUnits >= 5,
          string.format("[%02d/27] %s M%d map & opening script objects active (%d objects)",
            item.seq, item.faction, item.mission, #allUnits))
        expect(linfo.campaign == true and linfo.mission == item.mission,
          string.format("[%02d/27] %s M%d loadInfo campaign metadata intact",
            item.seq, item.faction, item.mission))
        expect(activeAICount >= 1,
          string.format("[%02d/27] %s M%d campaign SkirmishAI active (%d/%d AI sides, Player_2=%s)",
            item.seq, item.faction, item.mission, activeAICount, #aiList, coopSummary))
        game.exitGame()
        idx = idx + 1
        phase = "start"
      elseif waitTicks > 1800 + minFrames * 2 then
        local item = queue[idx]
        expect(false, string.format("[%02d/27] timeout waiting for %s M%d to enter game (mode=%s)",
          item and item.seq or idx, item and item.faction or "?", item and item.mission or 0, tostring(mode)))
        ui.cancel(timerId)
        ui.quit()
      end
    end
  end)
end

local launch = (game.launch and game.launch()) or {}
if tostring(launch.ui or "") == "tests/campaign/load_all27" then
  runRange(1, 27, nil)
end

return runRange
