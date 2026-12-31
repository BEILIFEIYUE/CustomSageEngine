-- tests/game/playtest_bugs6_parity.lua -- Retail RA3 1.12 IDA-verified parity test for Bugs 1..6.
-- Driven by tools/ra3/scenarios/playtest_bugs6_parity.txt.

local ui = require("ui")
local bar = require("hud.commandbar")
local selection = require("hud.selection")

local HEADLESS = game.launch and game.launch().headless
local memo = {}

local function swNew(name)
  return not game.ruleSwitch or game.ruleSwitch(name)
end

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function centerOf(clip)
  if not clip or not clip.alive then
    return nil
  end
  local x0, y0, x1, y1 = clip:bounds()
  if not x0 then
    return nil
  end
  return (x0 + x1) / 2, (y0 + y1) / 2
end

local function clickClip(clip, right)
  local x, y = centerOf(clip)
  if not x then
    return false
  end
  ui.input.move(x, y)
  if right then
    ui.input.rightClick(x, y)
  else
    ui.input.click(x, y)
  end
  return true
end

local function queueInfo(factoryId, templateName)
  local total, held = 0, false
  for _, item in ipairs(game.queue(factoryId) or {}) do
    if item.name == templateName then
      total = total + (item.count or 1)
      if item.held then
        held = true
      end
    end
  end
  return total, held
end

local function barRows(obj, kind)
  local out = {}
  for _, r in ipairs((obj and obj.bars) or {}) do
    if not kind or r.kind == kind then
      out[#out + 1] = r
    end
  end
  return out
end

local steps = {
  { "TacticalHUD active", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      bar.update(0)
      selection.update(0)
      return ui.screen("tacticalhud") ~= nil
    end, 10 },

  { "Bug 1 (0x005EEE50/0x00741990/0x00741AB0) & Bug 4a (ground cell): Tech lines only visible on endpoint selection; Mecha Tengu claims ground cell", function()
      local cy1, bar1, bar2 = unit("cy1"), unit("bar1"), unit("bar2")
      local tengu1 = unit("tengu1")
      if not (cy1 and bar1 and bar2 and tengu1) then
        memo.log = "waiting for spawned objects"
        return false
      end

      -- Bug 4a: Before transforming at t=24, Mecha Tengu claims a valid ground pathfind cell
      local cx, cy, isGnd = game.pathfindCellOf(tengu1.id)
      if not (cx and cx >= 0 and cy >= 0 and isGnd == true) then
        memo.log = string.format("Bug 4a expected ground cell before transform, got (%s,%s,%s)", tostring(cx), tostring(cy), tostring(isGnd))
        return false
      end
      memo.tenguGroundCell0 = { cx = cx, cy = cy }

      -- Bug 1: Unselected -> 0 lines (OLD=1 -> 2 lines)
      game.select({}, true)
      local linesNone = game.activeTechLines()
      -- Select sender (cy1) -> 2 outgoing lines (cy1->bar1 & cy1->bar2)
      game.select({ cy1.id }, true)
      local linesSender = game.activeTechLines()
      -- Select receiver 1 (bar1) -> 1 incoming line (cy1->bar1)
      game.select({ bar1.id }, true)
      local linesRecv1 = game.activeTechLines()
      -- Select receiver 2 (bar2) -> 1 incoming line (cy1->bar2)
      game.select({ bar2.id }, true)
      local linesRecv2 = game.activeTechLines()
      game.select({}, true)

      memo.log = string.format("none=%d sender=%d recv1=%d recv2=%d tenguCell=(%d,%d)",
        #linesNone, #linesSender, #linesRecv1, #linesRecv2, cx, cy)
      scenario.log("bugs6 #1/#4a: " .. memo.log)

      if swNew("CSE_RA3_TECH_LINE_SELECT_ONLY_OLD") then
        return #linesNone == 0
          and #linesSender == 2
          and #linesRecv1 == 1 and linesRecv1[1].source == cy1.id and linesRecv1[1].receiver == bar1.id
          and #linesRecv2 == 1 and linesRecv2[1].source == cy1.id and linesRecv2[1].receiver == bar2.id
      else
        return #linesNone == 2 and #linesSender == 2 and #linesRecv1 == 2 and #linesRecv2 == 2
      end
    end, 12 },

  { "Bug 2 (0x0090ECF0/0x006F6CB0) & Bug 6 (0x00AF3C40/0x00ACCC40): Unpacking progress advances & single-type selection expands to individual unit buttons with individual HP bars", function()
      local spp = unit("spp_upk")
      local pk1, pk2, pk3, gt1 = unit("sel_pk1"), unit("sel_pk2"), unit("sel_pk3"), unit("sel_gt1")
      if not (spp and pk1 and pk2 and pk3 and gt1) then
        memo.log = "waiting for spp_upk and sel units"
        return false
      end
      local ub = barRows(spp, "unpack")
      if not (#ub == 1 and ub[1].ratio > 0.02 and ub[1].ratio < 0.98) then
        memo.log = "waiting for spp_upk active unpack ratio"
        return false
      end

      -- Bug 6a: Select 3 Peacekeepers (1 distinct subgroup) -> expands to 3 individual unit buttons on Tab 0!
      game.select({ pk1.id, pk2.id, pk3.id }, true)
      selection.update(0)
      bar.update(500)
      local btns, ids, counts = bar.chosen()
      if swNew("CSE_RA3_REFINEMENT_SINGLE_TYPE_EXPAND_OLD") then
        local byId = {}
        for i, id in ipairs(ids) do
          byId[id] = btns[i]
        end
        if not (bar.selected() == 0 and #btns == 3 and byId[pk1.id] and byId[pk2.id] and byId[pk3.id]
            and counts[1] == 1 and counts[2] == 1 and counts[3] == 1) then
          memo.log = string.format("Bug 6a expected 3 expanded buttons, got tab=%s n=%d", tostring(bar.selected()), #btns)
          return false
        end
        local hb1 = byId[pk1.id]:child("healthBar")
        local hb2 = byId[pk2.id]:child("healthBar")
        local hb3 = byId[pk3.id]:child("healthBar")
        local num1 = btns[1]:child("numberText")
        local ov1 = btns[1]:child("selectedOverlay")
        -- pk1 is at 50% HP (frame 51), pk2 & pk3 are at 100% HP (frame 101), quantity badge & selectedOverlay hidden!
        if not (hb1 and hb1.visible and hb1.frame == 51
            and hb2 and hb2.visible and hb2.frame == 101
            and hb3 and hb3.visible and hb3.frame == 101
            and (not num1 or num1.visible == false)
            and (not ov1 or ov1.visible == false)) then
          memo.log = string.format("Bug 6a visuals hb=(%s,%s,%s) numVis=%s ovVis=%s",
            tostring(hb1 and hb1.frame), tostring(hb2 and hb2.frame), tostring(hb3 and hb3.frame),
            tostring(num1 and num1.visible), tostring(ov1 and ov1.visible))
          return false
        end
        -- Right-click 2nd slot -> removes only ids[2], leaving 2 individual buttons ({ ids[1], ids[3] } as a set)!
        local droppedId, wantKeep1, wantKeep2 = ids[2], ids[1], ids[3]
        clickClip(btns[2], true)
        bar.update(0)
        local btnsAfterRmb, idsAfterRmb = bar.chosen()
        local keptSet = {}
        for _, kid in ipairs(idsAfterRmb) do
          keptSet[kid] = true
        end
        if not (#btnsAfterRmb == 2 and keptSet[wantKeep1] and keptSet[wantKeep2] and not keptSet[droppedId]) then
          memo.log = "Bug 6a RMB did not remove individual unit cleanly: n=" .. tostring(#btnsAfterRmb)
          return false
        end
        -- Left-click 2nd remaining button -> refines selection to that single individual unit!
        local targetRefineId = idsAfterRmb[2]
        clickClip(btnsAfterRmb[2], false)
        bar.update(0)
        local selAfterLmb = game.selection()
        if not (#selAfterLmb == 1 and selAfterLmb[1] == targetRefineId) then
          memo.log = "Bug 6a LMB did not refine to single unit"
          return false
        end
      else
        if not (#btns == 1 and counts[1] == 3) then
          memo.log = "Bug 6a OLD=1 expected 1 collapsed group button of count 3, got n=" .. tostring(#btns)
          return false
        end
      end

      -- Bug 6b: Select mixed types (2 Peacekeepers + 1 Guardian Tank = 2 distinct subgroups) -> grouped into 2 buttons with count badges!
      game.select({ pk1.id, pk2.id, gt1.id }, true)
      selection.update(0)
      bar.update(500)
      local mBtns, _, mCounts = bar.chosen()
      game.select({}, true)
      bar.update(0)
      local mixedOk = (#mBtns == 2) and ((mCounts[1] == 2 and mCounts[2] == 1) or (mCounts[1] == 1 and mCounts[2] == 2))
      if not mixedOk then
        memo.log = string.format("Bug 6b mixed expected 2 subgroup buttons, got n=%d", #mBtns)
        return false
      end
      scenario.log(string.format("bugs6 #2/#6 ok: unpackRatio=%.2f expanded=3 mixed=2", ub[1].ratio))
      return true
    end, 16 },

  { "Bug 3 (0x00ABBB10/0x006DA800/0x006DA780): Shift+LMB queues 5, caps Tanya at build limit 1, unholds without extra queue, and Shift+RMB cancels 5", function()
      local bar1 = unit("bar1")
      if not bar1 then
        return false
      end
      if not memo.b3Stage then
        game.select({ bar1.id }, true)
        bar.update(500)
        bar.select(3)
        bar.update(0)
        local bPk = bar.button("AlliedAntiInfantryInfantry")
        local bTanya = bar.button("AlliedCommandoTech1")
        if not (bPk and bTanya) then
          memo.log = "waiting for infantry production buttons on bar1"
          return false
        end
        -- Shift + LMB once on Peacekeeper (+5 in new, +1 in OLD=1) and Shift + LMB once on Tanya (capped at +1 by MaxSimultaneousOfType=1)
        ui.input.key("LSHIFT", true)
        clickClip(bPk, false)
        clickClip(bTanya, false)
        ui.input.key("LSHIFT", false)
        memo.b3Stage = 1
        return false
      elseif memo.b3Stage == 1 then
        bar.update(0)
        local pkCnt = queueInfo(bar1.id, "AlliedAntiInfantryInfantry")
        local tanyaCnt, tanyaHeld = queueInfo(bar1.id, "AlliedCommandoTech1")
        local wantPk = swNew("CSE_RA3_SHIFT_PRODUCE_FIVE_OLD") and 5 or 1
        if not (pkCnt == wantPk and tanyaCnt == 1 and tanyaHeld == false) then
          memo.log = string.format("Bug 3 stage1 pk=%d(want %d) tanya=%d", pkCnt, wantPk, tanyaCnt)
          return false
        end
        -- Put Tanya on hold with normal RMB, and add +2 Peacekeepers with 2 normal LMB clicks (total 7 in new, 3 in OLD=1)
        local bPk = bar.button("AlliedAntiInfantryInfantry")
        local bTanya = bar.button("AlliedCommandoTech1")
        clickClip(bTanya, true)
        clickClip(bPk, false)
        clickClip(bPk, false)
        memo.b3Stage = 2
        return false
      elseif memo.b3Stage == 2 then
        bar.update(0)
        local pkCnt = queueInfo(bar1.id, "AlliedAntiInfantryInfantry")
        local tanyaCnt, tanyaHeld = queueInfo(bar1.id, "AlliedCommandoTech1")
        local wantPk = swNew("CSE_RA3_SHIFT_PRODUCE_FIVE_OLD") and 7 or 3
        if not (pkCnt == wantPk and tanyaCnt == 1 and tanyaHeld == true) then
          memo.log = string.format("Bug 3 stage2 pk=%d(want %d) tanya=%d(held=%s)", pkCnt, wantPk, tanyaCnt, tostring(tanyaHeld))
          return false
        end
        -- Now Shift + LMB on held Tanya (must ONLY unhold, adding 0 extra units!) and Shift + RMB once on Peacekeeper (-5 -> leaves 2!)
        local bPk = bar.button("AlliedAntiInfantryInfantry")
        local bTanya = bar.button("AlliedCommandoTech1")
        ui.input.key("LSHIFT", true)
        clickClip(bTanya, false)
        clickClip(bPk, true)
        ui.input.key("LSHIFT", false)
        memo.b3Stage = 3
        return false
      elseif memo.b3Stage == 3 then
        bar.update(0)
        local pkCnt = queueInfo(bar1.id, "AlliedAntiInfantryInfantry")
        local tanyaCnt, tanyaHeld = queueInfo(bar1.id, "AlliedCommandoTech1")
        -- (12-26) 4F23E0's 518 (E1) goes to 6DA800, not to 6DA780: SHIFT and the right button first hold all seven, and nothing is taken off; the second
        -- time, none left to hold, all of them go (6DA780, as many as MaxQueueEntries). CSE_RA3_SHIFT_CANCEL_ALL_OLD=1: five go at once, as below
        if swNew("CSE_RA3_SHIFT_PRODUCE_FIVE_OLD") and swNew("CSE_RA3_SHIFT_CANCEL_ALL_OLD") then
          local _, pkHeld = queueInfo(bar1.id, "AlliedAntiInfantryInfantry")
          if not memo.b3Held then
            if not (pkCnt == 7 and pkHeld == true and tanyaCnt == 1 and tanyaHeld == false) then
              memo.log = string.format("Bug 3 stage3 pk=%d(want 7, held=%s) tanya=%d(held=%s)", pkCnt, tostring(pkHeld), tanyaCnt, tostring(tanyaHeld))
              return false
            end
            memo.b3Held = true
            ui.input.key("LSHIFT", true)
            clickClip(bar.button("AlliedAntiInfantryInfantry"), true)
            ui.input.key("LSHIFT", false)
            return false
          end
          if not (pkCnt == 0 and tanyaCnt == 1 and tanyaHeld == false) then
            memo.log = string.format("Bug 3 stage4 pk=%d(want 0) tanya=%d(held=%s)", pkCnt, tanyaCnt, tostring(tanyaHeld))
            return false
          end
          game.select({}, true)
          bar.update(0)
          scenario.log("bugs6 #3 ok: shift+LMB=5 tanyaCap=1 unholdOnly=true shift+RMB holds 7, then none left")
          return true
        end
        -- Shift+RMB batch-cancels 5 from tail (7 - 5 = 2); OLD=1: single RMB puts front entry on hold (stays 3)
        local wantPk = swNew("CSE_RA3_SHIFT_PRODUCE_FIVE_OLD") and 2 or 3
        if not (pkCnt == wantPk and tanyaCnt == 1 and tanyaHeld == false) then
          memo.log = string.format("Bug 3 stage3 pk=%d(want %d) tanya=%d(held=%s)", pkCnt, wantPk, tanyaCnt, tostring(tanyaHeld))
          return false
        end
        game.select({}, true)
        bar.update(0)
        scenario.log(string.format("bugs6 #3 ok: shift+LMB=5 tanyaCap=1 unholdOnly=true shift+RMB->%d", pkCnt))
        return true
      end
      return false
    end, 24 },

  { "Bug 4b (0x007CB660/0x00997E60) & Bug 5 (0x007D2310/0x0052A660/0x006FBA90): Jet Tengu unclaims ground cell & flies over tanks without entanglement; dead-shooter fatal hit spawns impact particles", function()
      local tengu1 = unit("tengu1")
      local tk1, tk2, tk3 = unit("gnd_tk1"), unit("gnd_tk2"), unit("gnd_tk3")
      local shooter, victim = unit("fx_shooter"), unit("fx_victim")
      if not (tengu1 and tk1 and tk2 and tk3) then
        memo.log = "missing Bug 4 units"
        return false
      end

      -- Record airborne pathfind cell (-1, -1, false) and initial ground tank positions once Jet Tengu is airborne (t >= 46)
      if not memo.b4AirChecked then
        if not tengu1.transformed then
          memo.log = "waiting for tengu1 transform to Jet Tengu"
          return false
        end
        local cx, cy, isGnd = game.pathfindCellOf(tengu1.id)
        if swNew("CSE_RA3_AIRBORNE_TRANSFORM_COLLIDE_OLD") then
          if not (cx == -1 and cy == -1 and isGnd == false) then
            memo.log = string.format("Bug 4b expected unclaimed cell (-1,-1,false) in air, got (%s,%s,%s)", tostring(cx), tostring(cy), tostring(isGnd))
            return false
          end
        end
        memo.tkStart = {
          { x = tk1.x, y = tk1.y },
          { x = tk2.x, y = tk2.y },
          { x = tk3.x, y = tk3.y },
        }
        memo.b4AirChecked = true
      end

      -- Bug 5: At t=84..85, fx_shooter has fired (t=83) and its projectile is mid-air while fx_victim still exists & health > 0;
      -- 85: remove fx_shooter deletes fx_shooter right before t=86 fatal impact. Reset particleStats now so ONLY the
      -- dead-shooter fatal impact & death FX on fx_victim are counted!
      local shooterAlive = shooter ~= nil and (shooter.health or 0) > 0
      local victimAlive = victim ~= nil and (victim.health or 0) > 0
      if not memo.b5Armed and game.frame() >= 84 and victimAlive then
        game.particleStats(true)
        memo.b5Armed = true
      end

      if not (memo.b5Armed and not shooterAlive and not victimAlive) then
        memo.log = string.format("waiting for fatal impact (armed=%s shAlive=%s vicAlive=%s t=%d)",
          tostring(memo.b5Armed), tostring(shooterAlive), tostring(victimAlive), game.frame())
        return false
      end

      -- In retail parity mode, Jet Tengu flies cleanly past tk1/tk2/tk3 (x >= 1540); in OLD=1 it gets entangled at x ~ 1464!
      if swNew("CSE_RA3_AIRBORNE_TRANSFORM_COLLIDE_OLD") and tengu1.x < 1540 then
        memo.log = string.format("waiting for Jet Tengu flyover x=%.1f", tengu1.x)
        return false
      end

      local stImpact = game.particleStats(false)
      local d1 = math.sqrt((tk1.x - memo.tkStart[1].x) ^ 2 + (tk1.y - memo.tkStart[1].y) ^ 2)
      local d2 = math.sqrt((tk2.x - memo.tkStart[2].x) ^ 2 + (tk2.y - memo.tkStart[2].y) ^ 2)
      local d3 = math.sqrt((tk3.x - memo.tkStart[3].x) ^ 2 + (tk3.y - memo.tkStart[3].y) ^ 2)
      memo.log = string.format("tenguX=%.1f tankShift=(%.3f,%.3f,%.3f) impactFX=(lists=%d,sys=%d,emit=%d)",
        tengu1.x, d1, d2, d3, stImpact.fxListsPlayed, stImpact.systemsCreated, stImpact.particlesEmitted)
      scenario.log("bugs6 #4b/#5: " .. memo.log)

      if swNew("CSE_RA3_AIRBORNE_TRANSFORM_COLLIDE_OLD") then
        if not (d1 < 0.05 and d2 < 0.05 and d3 < 0.05) then
          return false
        end
      end
      if swNew("CSE_RA3_HIT_PARTICLE_LIFE_OLD") then
        if not (stImpact.fxListsPlayed >= 2 and stImpact.systemsCreated >= 2 and (HEADLESS or stImpact.particlesEmitted > 0)) then
          return false
        end
      end
      return true
    end, 85 },

  { "Bug 4c (0x007CB660 -> 0x006B1C90): Landing back to Mecha Tengu reclaims ground pathfind cell", function()
      local tengu1 = unit("tengu1")
      if not tengu1 or tengu1.transformed then
        memo.log = "waiting for tengu1 to land back to Mecha Tengu"
        return false
      end
      local cx, cy, isGnd = game.pathfindCellOf(tengu1.id)
      memo.log = string.format("landed cell=(%s,%s) isGnd=%s", tostring(cx), tostring(cy), tostring(isGnd))
      if not (cx and cx >= 0 and cy >= 0 and isGnd == true) then
        return false
      end
      scenario.log("bugs6 #4c ok: " .. memo.log)
      return true
    end, 55 },
}

local current, since = 1, 0
local EVERY = 1

local function tick(t)
  if HEADLESS then
    ui.update(EVERY * 1000 / 15)
  end
  local step = steps[current]
  if not step then
    return
  end
  since = since + EVERY
  local ok, done = pcall(step[2])
  if not ok then
    scenario.expect(false, step[1] .. ": " .. tostring(done))
    current, since, memo.log = current + 1, 0, nil
  elseif done then
    scenario.expect(true, step[1])
    current, since, memo.log = current + 1, 0, nil
  elseif since > step[3] then
    scenario.expect(false, step[1] .. " (not after " .. step[3] .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log = current + 1, 0, nil
  end
end

local frames = {}
for t = 10, 162, EVERY do
  frames[t] = tick
end
return frames
