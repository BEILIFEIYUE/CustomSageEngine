-- tests/game/debugmode.lua -- CustomSageEngine (R10.13): the debug mode (GameClient/DebugMode.h), as the scenario
-- tools/ra3/scenarios/debugmode.txt sets it up (started with -debugMode, windowed): a Guardian tank and two peacekeepers
-- sent off, the tank selected.
--   1. the debug mode is on, its window shows the logic frame;
--   2. the window lists the selected tank: its ObjectID, GameObject, health, model condition, object status, AI, path;
--   3. the overlay draws their cells (yellow), goal cells and paths; snapshots debug_overlay (the view) and
--      debug_window (its window);
--   4. paused: the frame stands; one frame on: one more, paused again; ten frames on: ten more; going again;
--   5. only the selected: one object drawn; the buildings' cells: the yard's (snapshot debug_buildings);
--   6. Ctrl+Shift+D's switch (game.debugMode): off, the overlay draws nothing; on again.
-- It runs on the interface's clock (ui.every), not on the game's frames: the game is paused on the way.

local ui = require("ui")

local function expect(ok, text)
  return scenario.expect(ok, text)
end

local memo = {}
local steps

local function id(name)
  return scenario.unit(name)
end

local function has(text, part)
  return text:find(part, 1, true) ~= nil
end

steps = {
  { "the debug mode is on, its window shows the logic frame", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      return game.inGame() and game.frame() > 60 and game.debugMode() and has(game.debugText(), "逻辑帧")
    end, 200 },
  { "the window lists the selected tank: ObjectID, GameObject, health, model condition, object status, AI, path",
    function()
      local t1 = id("t1")
      local text = game.debugText()
      memo.log = text:sub(1, 400)
      return t1 ~= nil and game.frame() > 50 and has(text, "ObjectID " .. t1) and has(text, "AlliedAntiVehicleVehicleTech1")
             and has(text, "血量") and has(text, "模型状态") and has(text, "物体状态") and has(text, "AI: 状态")
             and has(text, "路径: ") and has(text, "寻路格")
    end, 100 },
  { "the overlay, the view on the tank: their cells, goal cells, paths (snapshots)", function()
      local o = game.object(id("t1"))
      game.lookAt(o.x, o.y)
      local d = game.debugDrawn()
      memo.log = string.format("%d objects, %d cells, %d goal cells, %d path points", d.objects, d.cells, d.goalCells,
                               d.pathPoints)
      if not (d.objects >= 3 and d.cells > 0 and d.pathPoints > 0) then
        return false
      end
      game.snapshot("debug_overlay")
      memo.window = game.debugWindowShot("debug_window")
      scenario.log("debug: " .. memo.log .. ", window saved " .. tostring(memo.window))
      return true
    end, 150 },
  { "paused: the frame stands", function()
      if not memo.paused then
        local ok, why = game.debugPause(true)
        memo.paused = { frame = game.frame(), at = ui.time(), ok = ok, why = why }
        return false
      end
      memo.log = string.format("paused %s (%s) at frame %d, now %d", tostring(memo.paused.ok), tostring(memo.paused.why),
                               memo.paused.frame, game.frame())
      if ui.time() - memo.paused.at < 1500 then
        return false
      end
      memo.stood = game.frame()
      return memo.paused.ok and game.paused() and game.frame() - memo.paused.frame <= 1 and has(game.debugText(), "暂停中")
    end, 40 },
  { "one frame on: one more, paused again", function()
      if not memo.step1 then
        memo.step1 = { ok = game.debugStep(1), at = ui.time() }
        return false
      end
      memo.log = string.format("stood at %d, now %d, paused %s", memo.stood, game.frame(), tostring(game.paused()))
      return ui.time() - memo.step1.at > 1000 and memo.step1.ok and game.frame() == memo.stood + 1 and game.paused()
    end, 40 },
  { "ten frames on: ten more, paused again", function()
      if not memo.step10 then
        memo.step10 = { ok = game.debugStep(10), at = ui.time() }
        return false
      end
      memo.log = string.format("stood at %d, now %d, paused %s", memo.stood, game.frame(), tostring(game.paused()))
      return ui.time() - memo.step10.at > 1500 and memo.step10.ok and game.frame() == memo.stood + 11 and game.paused()
    end, 50 },
  { "going again", function()
      if not memo.going then
        memo.going = { ok = game.debugPause(false), frame = game.frame() }
        return false
      end
      return memo.going.ok and not game.paused() and game.frame() > memo.going.frame + 10
    end, 50 },
  { "only the selected: one object drawn", function()
      game.debugOptions { selectedOnly = true }
      local d = game.debugDrawn()
      memo.log = string.format("%d objects", d.objects)
      return d.objects == 1
    end, 30 },
  { "the buildings' cells: the yard's", function()
      local cy = game.object(id("cy"))
      game.lookAt(cy.x, cy.y)
      game.debugOptions { selectedOnly = false, buildings = true }
      local d = game.debugDrawn()
      memo.log = string.format("%d buildings' cells", d.buildingCells)
      if d.buildingCells > 20 and not memo.buildingsShot then
        memo.buildingsShot = true
        game.snapshot("debug_buildings")
        return false
      end
      return memo.buildingsShot == true
    end, 30 },
  { "switched off: nothing drawn; on again", function()
      if game.debugMode() and not memo.off then
        memo.off = true
        game.debugMode(false)
        return false
      end
      local d = game.debugDrawn()
      if d.objects ~= 0 then
        return false
      end
      game.debugOptions { buildings = false }
      return game.debugMode(true)
    end, 30 },
}

local current, waited = 1, 0
local id0 = nil
id0 = ui.every(100, function()
  local step = steps[current]
  if not step then
    ui.cancel(id0)
    scenario.log("all steps done at frame " .. game.frame())
    scenario.quit()
    return
  end
  waited = waited + 1
  local ok, done = pcall(step[2])
  if not ok then
    expect(false, step[1] .. ": " .. tostring(done))
    current, waited, memo.log = current + 1, 0, nil
  elseif done then
    expect(true, step[1])
    current, waited, memo.log = current + 1, 0, nil
  elseif waited > step[3] then
    expect(false, step[1] .. " (not after " .. step[3] / 10 .. " s)" .. (memo.log and (": " .. memo.log) or ""))
    current, waited, memo.log = current + 1, 0, nil
  end
end)

return {}
