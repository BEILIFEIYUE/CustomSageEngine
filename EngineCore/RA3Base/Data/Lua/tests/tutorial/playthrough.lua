-- tests/tutorial/playthrough.lua -- CustomSageEngine (Tutorial Module, T5):
-- End-to-end automated playthrough of all 6 official Red Alert 3 tutorial lessons (1..6),
-- driving every lesson purely via real player commands and UI interactions through
-- VICTORY_SCREEN / QUICKVICTORY -> persistent completion star lit -> return to feg_m_tutorialmenu.

local ui = require("ui")
require("main")
local shell = require("shell.shell")

if game.fastForward then
  game.fastForward(true)
end

local lessons = game.tutorials() or {}
local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("tutorial_play: " .. (ok and "PASS " or "FAIL ") .. text)
  return ok
end

expect(#lessons == 6, "6 tutorial lessons in catalog (got " .. tostring(#lessons) .. ")")
for i = 1, 6 do
  game.setTutorialCompleted(i, false)
end

local function lc(s)
  return type(s) == "string" and string.lower(s) or ""
end

local function hasSub(s, sub)
  return string.find(lc(s), lc(sub), 1, true) ~= nil
end

local function allObjects()
  local out = {}
  local ids = game.objects() or {}
  for _, id in ipairs(ids) do
    local o = game.object(id)
    if o and not o.dead and (o.health or 1) > 0 then
      out[#out + 1] = o
    end
  end
  return out
end

local function findByScriptName(name, objs)
  local want = lc(name)
  for _, o in ipairs(objs or allObjects()) do
    if lc(o.scriptName) == want then
      return o
    end
  end
  return nil
end

local function findMine(sub, objs, nearX, nearY)
  local me = game.localPlayer()
  local best, bestD2 = nil, 1e30
  for _, o in ipairs(objs or allObjects()) do
    if o.owner == me and hasSub(o.template, sub)
       and (hasSub(sub, "Drone") or not hasSub(o.template, "RepairDrone")) then
      if nearX and nearY then
        local dx, dy = (o.x or 0) - nearX, (o.y or 0) - nearY
        local d2 = dx * dx + dy * dy
        if d2 < bestD2 then
          best, bestD2 = o, d2
        end
      else
        return o
      end
    end
  end
  return best
end

local function listMine(sub, objs)
  local me = game.localPlayer()
  local out = {}
  for _, o in ipairs(objs or allObjects()) do
    if o.owner == me and (not sub or hasSub(o.template, sub)) then
      out[#out + 1] = o
    end
  end
  return out
end

local function listEnemies(objs)
  local out = {}
  for _, o in ipairs(objs or allObjects()) do
    if o.relationship == "enemies"
       and not hasSub(o.template, "SpellBook")
       and not hasSub(o.template, "_Collapse")
       and not hasSub(o.template, "_Debris")
       and (o.health or 0) > 0 then
      out[#out + 1] = o
    end
  end
  return out
end

local function findCommand(producerId, sub)
  local cmds = game.commands(producerId) or {}
  local fallback = nil
  for _, c in ipairs(cmds) do
    if hasSub(c.name, sub) then
      if c.enabled ~= false and c.available ~= false then
        return c
      end
      fallback = fallback or c
    end
  end
  return fallback
end

local function findAbility(unitId, sub)
  local abs = game.abilities(unitId) or {}
  for _, a in ipairs(abs) do
    if (a.power and hasSub(a.power, sub)) or (a.type and hasSub(a.type, sub)) or (a.place and hasSub(a.place, sub)) then
      return a
    end
  end
  return nil
end

local function findPlaceSpot(yardId, tmpl, cx, cy, maxR, step, angle)
  angle = angle or 0
  step = step or 30
  maxR = maxR or 360
  if game.canPlace(yardId, tmpl, cx, cy, angle) then
    return cx, cy
  end
  for r = step, maxR, step do
    for deg = 0, 330, 30 do
      local rad = math.rad(deg)
      local x = cx + math.cos(rad) * r
      local y = cy + math.sin(rad) * r
      if game.canPlace(yardId, tmpl, x, y, angle) then
        return x, y
      end
    end
  end
  return nil, nil
end

local function findUnpackSpot(unitId, bldgTmpl, cx, cy, maxR, step, angle)
  angle = angle or 0
  step = step or 25
  maxR = maxR or 250
  if game.canUnpack(unitId, bldgTmpl, cx, cy, angle) then
    return cx, cy
  end
  for r = step, maxR, step do
    for deg = 0, 330, 30 do
      local rad = math.rad(deg)
      local x = cx + math.cos(rad) * r
      local y = cy + math.sin(rad) * r
      if game.canUnpack(unitId, bldgTmpl, x, y, angle) then
        return x, y
      end
    end
  end
  return nil, nil
end

local function objStatus(tut, sub)
  for _, o in ipairs(tut and tut.objectives or {}) do
    if hasSub(o.id, sub) or hasSub(o.title, sub) or hasSub(o.description, sub) then
      return o.status, o
    end
  end
  return nil, nil
end

local function hasInfoBox(tut, sub)
  for _, b in ipairs(tut and tut.infoBoxes or {}) do
    if hasSub(b.message, sub) or hasSub(b.key, sub) then
      return true, b
    end
  end
  return false, nil
end

local function dist2D(ax, ay, bx, by)
  local dx, dy = (ax or 0) - (bx or 0), (ay or 0) - (by or 0)
  return math.sqrt(dx * dx + dy * dy)
end

-- Per-lesson mutable state
local L = {}

local function canAct(key, gapFrames)
  local now = game.frame()
  local prev = L.cooldowns[key] or -99999
  if now - prev >= (gapFrames or 15) then
    L.cooldowns[key] = now
    return true
  end
  return false
end

-- as findPlaceSpot, then turned along the placement grid (45 degrees, as the player's buildings stand): the lessons close the ground
-- round the place meant for a building (HUMAN_IMPASSABLE_AREA), which is cut along that grid
local function findPlaceSpotTurned(yardId, tmpl, cx, cy, maxR, step, angle)
  local x, y = findPlaceSpot(yardId, tmpl, cx, cy, maxR, step, angle)
  if x then
    return x, y, angle or 0
  end
  for _, turned in ipairs({ 45, 135, 225, 315 }) do
    x, y = findPlaceSpot(yardId, tmpl, cx, cy, math.min(maxR, 300), 15, turned)
    if x then
      return x, y, turned
    end
  end
end

local function stepBuildAndPlace(yardId, sub, cx, cy, angle, maxR)
  local cmd = findCommand(yardId, sub)
  local cqs = game.construction(yardId) or {}
  for _, q in ipairs(cqs) do
    if q.name and hasSub(q.name, sub) then
      if q.ready then
        if not L.placingTick[sub] then
          L.placingTick[sub] = game.frame()
          game.setTutorialProposition("PlacingAStructure", true)
          return false
        end
        if canAct("place_" .. sub, 10) then
          local sx, sy, turned = findPlaceSpotTurned(yardId, q.name, cx, cy, maxR or 520, 30, angle or 0)
          if sx and sy then
            game.place(yardId, q.name, sx, sy, turned)
            game.setTutorialProposition("PlacingAStructure", false)
            L.placingTick[sub] = nil
            return true
          end
        end
      elseif q.held and canAct("unhold_" .. sub, 15) then
        game.hold(yardId, q.name, false)
      end
      return false
    end
  end
  if cmd and cmd.available ~= false and canAct("build_" .. sub, 25) then
    if cmd.kind == "building" then
      game.build(yardId, cmd.name)
    else
      game.produce(yardId, cmd.name, 1)
    end
  end
  return false
end

local function ackPopups(tut)
  for _, pop in ipairs(tut and tut.popups or {}) do
    if pop.serial and not L.acked[pop.serial] then
      L.acked[pop.serial] = true
      game.ackTutorialPopup(pop.serial)
    end
  end
end

-- ============================================================================
-- Lesson 1: TUTORIAL_Controls_Smith
-- ============================================================================
local function driveLesson1(tut, objs)
  local txt = tut.tutorialText or ""
  if hasSub(txt, "MOVECAMERA") then
    L.scrollDir = (L.scrollDir or 1) * -1
    game.camera({ scrollBy = { 320 * L.scrollDir, 220 } })
    return
  elseif hasSub(txt, "ROTATECAMERA") then
    local cam = game.camera()
    game.camera({ angle = (cam.angle or 0) + 0.75 })
    return
  elseif hasSub(txt, "ZOOMCAMERA") then
    L.zoomFlip = not L.zoomFlip
    -- as the wheel does: the way the player moves it counts (1.12: 0x5EC730), not a zoom that is set
    game.camera({ zoom = L.zoomFlip and -60 or 60 })
    return
  end

  local pks = listMine("AlliedAntiInfantryInfantry", objs)
  local pkIds = {}
  for _, u in ipairs(pks) do pkIds[#pkIds + 1] = u.id end

  if hasSub(txt, "SELECTUNITS") and #pkIds > 0 and canAct("sel_pk", 10) then
    game.select(pkIds)
    return
  end

  if objStatus(tut, "Move Units Here") == "active" and #pkIds > 0 and canAct("l1_move", 20) then
    game.select(pkIds)
    game.move(1316.7, 1229.8)
    return
  end

  if objStatus(tut, "Attack Units") == "active" and #pkIds > 0 and canAct("l1_atk", 20) then
    game.select(pkIds)
    for i = 1, 4 do
      local c = findByScriptName("UNIT - Conscript 0" .. i, objs)
      if c and c.relationship == "enemies" then
        game.attack(c.id)
        return
      end
    end
    local enemies = listEnemies(objs)
    if #enemies > 0 then
      game.attack(enemies[1].id)
    end
    return
  end

  if objStatus(tut, "Attack Move") == "active" and canAct("l1_atkmv", 25) then
    local combat = {}
    for _, o in ipairs(listMine(nil, objs)) do
      if o.selectable ~= false and not o.structure then
        combat[#combat + 1] = o.id
      end
    end
    if #combat > 0 then
      game.select(combat)
      local enemies = listEnemies(objs)
      if not L.sentInitialAtkMove then
        L.sentInitialAtkMove = true
        game.attackMove(685.2, 2045.2)
      elseif #enemies > 0 then
        game.attackMove(enemies[1].x, enemies[1].y)
      else
        game.attackMove(685.2, 2045.2)
      end
    end
  end
end

-- ============================================================================
-- Lesson 2: TUTORIAL_BaseBuilding_Smith
-- ============================================================================
local function driveLesson2(tut, objs)
  local txt = tut.tutorialText or ""

  -- Click Tsunami / Guardian whenever MoveAlong / MissionEnd InfoBox is up
  if hasInfoBox(tut, "T02_INFO_MOVEALONG") and canAct("l2_tsunami", 15) then
    local tsu = findByScriptName("UNIT - Tsunami", objs)
    if tsu then
      game.select(tsu.id)
      return
    end
  end
  if hasInfoBox(tut, "T02_INFO_MISSIONEND") and canAct("l2_guardian", 15) then
    local g = findByScriptName("UNIT - Guardian", objs)
    if g then
      game.select(g.id)
      return
    end
  end

  -- 1. Unpack Allied MCV
  local mcv = findMine("AlliedMCV", objs)
  if mcv and (hasSub(txt, "UNPACKMCV") or not findMine("AlliedConstructionYard", objs)) then
    local ab = findAbility(mcv.id, "UnPack")
    if ab and ab.power and canAct("l2_unpack_mcv", 20) then
      local sx, sy = findUnpackSpot(mcv.id, ab.place or "RA3_AlliedConstructionYard", mcv.x, mcv.y, 180, 20, 0)
      game.select(mcv.id)
      game.power(mcv.id, ab.power, sx or mcv.x, sy or mcv.y, 0)
      return
    end
  end

  -- 2. Allied Base construction
  local allCy = findMine("AlliedConstructionYard", objs)
  if allCy then
    game.setTutorialProposition("MainStructureBuildPageIsOpen", true)
    if #listMine("AlliedPowerPlant", objs) < 1 then
      stepBuildAndPlace(allCy.id, "AlliedPowerPlant", 1213, 828, 0, 380)
    elseif #listMine("AlliedRefinery", objs) < 1 then
      stepBuildAndPlace(allCy.id, "AlliedRefinery", 1075, 975, 0, 420)
    elseif #listMine("AlliedBarracks", objs) < 1 then
      stepBuildAndPlace(allCy.id, "AlliedBarracks", 1260, 960, 0, 420)
    end

    local rax = findMine("AlliedBarracks", objs)
    if rax then
      game.setTutorialProposition("InfantryBuildPageIsOpen", true)
      local pks = listMine("AlliedAntiInfantryInfantry", objs)
      local q = game.queue(rax.id) or {}
      local pkCmd = findCommand(rax.id, "AlliedAntiInfantryInfantry")
      if #pks < 3 and #q == 0 and pkCmd and pkCmd.available ~= false and canAct("l2_train_pk", 25) then
        game.produce(rax.id, pkCmd.name, 3 - #pks)
      end
    end

    if objStatus(tut, "Outpost") == "active" and #listMine("AlliedOutpost", objs) < 1 then
      local miner = findMine("AlliedMiner", objs, 1300, 850)
      if miner and not miner.unpacking then
        local ab = findAbility(miner.id, "UnPack")
        if ab and ab.power and canAct("l2_outpost", 120) then
          -- 'AREA - Look for Outpost' spans x=[620..3008], y=[-10..1509] (whose midpoint (1813, 750) is in shrouded ocean);
          -- unpack on flat unshrouded land right next to our Allied base inside the trigger area.
          local cx = math.max(800, math.min(1550, miner.x or 1300))
          local cy = math.max(350, math.min(1250, miner.y or 850))
          local placeTmpl = ab.place or "RA3_AlliedOutpost"
          local sx, sy = findUnpackSpot(miner.id, placeTmpl, cx, cy, 320, 25, 0)
          if not sx then
            sx, sy = findUnpackSpot(miner.id, placeTmpl, 1320, 820, 380, 25, 0)
          end
          if sx and sy then
            game.select(miner.id)
            game.power(miner.id, ab.power, sx, sy, 0)
          end
        end
      end
    end

    if objStatus(tut, "Heightened Clearance") == "active" and canAct("l2_tech2", 45) then
      local upgName = "RA3_Upgrade_AlliedTech2"
      local techCmd = findCommand(allCy.id, "Upgrade_AlliedTech2")
      if techCmd and techCmd.name then
        upgName = techCmd.name
      else
        for _, ab in ipairs(game.abilities(allCy.id) or {}) do
          if ab.upgrade and hasSub(ab.upgrade, "Upgrade_AlliedTech2") then
            upgName = ab.upgrade
            break
          end
        end
      end
      if not game.hasUpgrade(allCy.id, upgName) then
        local q = game.queue(allCy.id) or {}
        if #q == 0 then
          game.research(allCy.id, upgName)
        end
      end
      local outp = findMine("AlliedOutpost", objs)
      if outp and not game.hasUpgrade(outp.id, upgName) then
        local oq = game.queue(outp.id) or {}
        if #oq == 0 then
          game.research(outp.id, upgName)
        end
      end
    end
  end

  -- 3. Soviet Base construction
  if objStatus(tut, "Soviet Base") == "active" then
    local sovCy = findMine("SovietConstructionYard", objs)
    if sovCy then
      game.setTutorialProposition("MainStructureBuildPageIsOpen", true)
      if #listMine("SovietPowerPlant", objs) < 1 then
        stepBuildAndPlace(sovCy.id, "SovietPowerPlant", 1324, 2176, 0, 420)
      elseif #listMine("SovietCrane", objs) < 1 then
        stepBuildAndPlace(sovCy.id, "SovietCrane", 1360, 2050, 0, 420)
      end
    end
  end

  -- 4. Empire (Japan) Base construction
  if objStatus(tut, "Japan Base") == "active" then
    local japCy = findMine("JapanConstructionYard", objs)
    local haveJapanPP = false
    for _, o in ipairs(listMine("JapanPowerPlant", objs)) do
      if not hasSub(o.template, "Egg") then
        haveJapanPP = true
        break
      end
    end
    if japCy and not haveJapanPP then
      game.setTutorialProposition("MainStructureBuildPageIsOpen", true)
      local egg = findMine("JapanPowerPlantEgg", objs)
      if not egg then
        local q = game.queue(japCy.id) or {}
        local cq = game.construction(japCy.id) or {}
        local eggCmd = findCommand(japCy.id, "JapanPowerPlantEgg")
        if #q == 0 and (#cq == 0 or not cq[1].name) and eggCmd and eggCmd.available ~= false and canAct("l2_egg", 25) then
          if eggCmd.kind == "building" then
            game.build(japCy.id, eggCmd.name)
          else
            game.produce(japCy.id, eggCmd.name, 1)
          end
        end
      else
        local ab = findAbility(egg.id, "UnPack")
        if ab and ab.power and canAct("l2_unpack_egg", 25) then
          local sx, sy = findUnpackSpot(egg.id, ab.place or "RA3_JapanPowerPlant", 1816, 3752, 200, 25, 0)
          game.select(egg.id)
          game.power(egg.id, ab.power, sx or 1816, sy or 3752, 0)
        end
      end
    end
  end
end

-- ============================================================================
-- Lesson 3: TUTORIAL_UnitFunctions_Smith
-- ============================================================================
local function driveLesson3(tut, objs)
  local txt = tut.tutorialText or ""
  local me = game.localPlayer()

  if hasSub(txt, "T03_TEXT1") and not hasSub(txt, "TEXT10") and not hasSub(txt, "TEXT11")
     and not hasSub(txt, "TEXT12") and not hasSub(txt, "TEXT13") and not hasSub(txt, "TEXT14")
     and not hasSub(txt, "TEXT15") and not hasSub(txt, "TEXT16") then
    local cryo = findByScriptName("Cryocopter", objs)
    if cryo and canAct("l3_sel_cryo", 12) then
      game.select(cryo.id)
    end
  elseif hasSub(txt, "T03_TEXT2") then
    local cryo = findByScriptName("Cryocopter", objs)
    local g = findByScriptName("IntroGuardian", objs)
    if cryo and g and canAct("l3_shrink", 20) then
      local ab = findAbility(cryo.id, "Shrink")
      if ab and ab.power then
        game.select(cryo.id)
        game.power(cryo.id, ab.power, g.id)
      end
    end
  elseif hasSub(txt, "T03_TEXT3") then
    local hydro = findByScriptName("Hydrofoil", objs)
    if hydro and canAct("l3_hydro_tog", 20) then
      game.select(hydro.id)
      local ab = findAbility(hydro.id, "WeaponScrambler")
      if ab and ab.power and ab.state == 1 then
        game.power(hydro.id, ab.power)
      end
    end
  elseif hasSub(txt, "T03_TEXT4") then
    local hydro = findByScriptName("Hydrofoil", objs)
    local apoc = findByScriptName("IntroApoc", objs)
    if hydro and apoc and canAct("l3_hydro_atk", 20) then
      game.select(hydro.id)
      local ab = findAbility(hydro.id, "WeaponScrambler")
      if ab and ab.power and ab.state == 1 then
        game.power(hydro.id, ab.power)
      end
      game.attack(apoc.id)
    end
  elseif hasSub(txt, "T03_TEXT5") then
    local tengu = findByScriptName("Tengu", objs) or findMine("JapanAntiInfantryVehicle", objs)
    if tengu and canAct("l3_tengu_tf", 30) then
      game.select(tengu.id)
      local ab = findAbility(tengu.id, "Transform")
      if ab and ab.power and (not ab.state or ab.state == 1) then
        game.power(tengu.id, ab.power)
      end
    end
  elseif hasSub(txt, "T03_TEXT6") then
    local tengu = findByScriptName("Tengu", objs)
    if tengu and canAct("l3_tengu_atk", 20) then
      game.select(tengu.id)
      -- Attack enemy Cryocopter
      for _, o in ipairs(objs) do
        if o.relationship == "enemies" and hasSub(o.template, "AlliedSupportAircraft") then
          game.attack(o.id)
          return
        end
      end
      local enemies = listEnemies(objs)
      if #enemies > 0 then
        game.attack(enemies[1].id)
      end
    end
  elseif hasSub(txt, "T03_TEXT7") then
    local engi = findByScriptName("Engi1", objs)
    if engi and canAct("l3_engi", 20) then
      game.select(engi.id)
      if not L.engiVisitedCap and dist2D(engi.x, engi.y, 248.8, 292.8) > 38 then
        game.move(248.8, 292.8)
        return
      end
      L.engiVisitedCap = true
      -- Find Oil Derrick near EngiCap (248.8, 292.8) or anywhere capturable
      local best, bestD = nil, 1e30
      for _, o in ipairs(objs) do
        if o.owner ~= me and o.structure and (hasSub(o.template, "Derrick") or hasSub(o.template, "TechStructure")) then
          local d = dist2D(o.x, o.y, 248.8, 292.8)
          if d < bestD then
            best, bestD = o, d
          end
        end
      end
      if best then
        game.enter(best.id)
      end
    end
  elseif hasSub(txt, "T03_TEXT8") then
    local house = findByScriptName("House1", objs)
    local pks = listMine("AlliedAntiInfantryInfantry", objs)
    if house and #pks > 0 and canAct("l3_garrison", 20) then
      local ids = {}
      for _, u in ipairs(pks) do ids[#ids + 1] = u.id end
      game.select(ids)
      game.enter(house.id)
    end
  elseif hasSub(txt, "T03_TEXT9") then
    local house = findByScriptName("House1", objs)
    if house and canAct("l3_evac_house", 20) then
      game.select(house.id)
      game.evacuate()
    end
  elseif hasSub(txt, "T03_TEXT10") then
    local ifv = findByScriptName("IFV", objs) or findMine("AlliedAntiAirVehicleTech1", objs)
    local pk = findByScriptName("PK1", objs) or findMine("AlliedAntiInfantryInfantry", objs)
    if ifv and pk and canAct("l3_enter_ifv", 20) then
      game.select(pk.id)
      game.enter(ifv.id)
    end
  elseif hasSub(txt, "T03_TEXT11") then
    local rtide = findByScriptName("RTide", objs) or findMine("AlliedAntiInfantryVehicle", objs)
    local pks = listMine("AlliedAntiInfantryInfantry", objs)
    if rtide and #pks > 0 and canAct("l3_enter_rtide", 20) then
      local ids = {}
      for _, u in ipairs(pks) do ids[#ids + 1] = u.id end
      game.select(ids)
      game.enter(rtide.id)
    end
  elseif hasSub(txt, "T03_TEXT12") then
    local rtide = findByScriptName("RTide", objs) or findMine("AlliedAntiInfantryVehicle", objs)
    if rtide and canAct("l3_move_rtide", 25) then
      game.select(rtide.id)
      game.move(2156.7, 198.2)
    end
  elseif hasSub(txt, "T03_TEXT13") then
    local rtide = findByScriptName("RTide", objs) or findMine("AlliedAntiInfantryVehicle", objs)
    if rtide and canAct("l3_evac_rtide", 20) then
      game.select(rtide.id)
      if dist2D(rtide.x, rtide.y, 2156.7, 198.2) > 90 then
        game.move(2156.7, 198.2)
      else
        game.evacuate()
      end
    end
  elseif hasSub(txt, "T03_TEXT14") then
    local tanya = findByScriptName("Tanya", objs) or findMine("AlliedCommandoTech1", objs)
    if tanya and tanya.owner == me and tanya.selectable ~= false and canAct("l3_sel_tanya", 12) then
      game.select(tanya.id)
    end
  elseif hasSub(txt, "T03_TEXT15") then
    local tanya = findByScriptName("Tanya", objs) or findMine("AlliedCommandoTech1", objs)
    if tanya and canAct("l3_tanya_atk", 75) then
      game.select(tanya.id)
      local best, bestD = nil, 1e30
      for _, o in ipairs(listEnemies(objs)) do
        if not o.structure and o.selectable ~= false and not hasSub(o.scriptName or "", "SpyCscript")
           and ((o.y or 0) > -20 or hasSub(o.scriptName or "", "TanyaCscript"))
           and dist2D(1853.8, 165.5, o.x, o.y) < 700 then
          local d = dist2D(tanya.x, tanya.y, o.x, o.y)
          if d < bestD then
            best, bestD = o, d
          end
        end
      end
      if best then
        game.attack(best.id)
        return
      end
      local tiki = findByScriptName("Tiki1", objs)
      if tiki then
        if tiki.relationship == "enemies" then
          game.attack(tiki.id)
        elseif game.forceAttack then
          game.forceAttack(tiki.id)
        else
          game.attack(tiki.id)
        end
      end
    end
  elseif hasSub(txt, "T03_TEXT16") then
    local spy = findByScriptName("Spy", objs) or findMine("AlliedInfiltrationInfantry", objs)
    local target = findByScriptName("SpyCscript1", objs) or findByScriptName("SpyCscript2", objs) or findByScriptName("SpyCscript3", objs)
    if spy and target and canAct("l3_spy_disg", 45) then
      game.select(spy.id)
      local ab = findAbility(spy.id, "Disguise")
      if ab and ab.power then
        game.power(spy.id, ab.power, target.id)
      else
        game.attack(target.id)
      end
    end
  end
end

-- ============================================================================
-- Lesson 4: TUTORIAL_Protocols_Smith
-- ============================================================================
local function driveLesson4(tut, objs)
  local txt = tut.tutorialText or ""

  if hasSub(txt, "T04_TEXT1") then
    local pp = findByScriptName("PPlant Sell", objs) or findByScriptName("PPlantSell", objs)
    if pp and canAct("l4_sell", 20) then
      game.sell(pp.id)
    end
  elseif hasSub(txt, "T04_TEXT2") then
    local cy = findByScriptName("Conyard", objs) or findMine("AlliedConstructionYard", objs)
    if cy and (cy.health or 0) < (cy.maxHealth or 1) * 0.97 and not L.repairSent and canAct("l4_repair", 40) then
      L.repairSent = true
      game.repair(cy.id)
    end
  elseif hasSub(txt, "T04_TEXT3") then
    game.setTutorialProposition("PlayerTechStoreIsOpen", true)
  elseif hasSub(txt, "T04_TEXT4") then
    game.setTutorialProposition("PlayerTechStoreIsOpen", true)
    if canAct("l4_buy_sweep", 30) then
      game.buyProtocol("PlayerTech_Allied_SatelliteSweep")
    end
  elseif hasSub(txt, "T04_TEXT5") then
    game.setTutorialProposition("PlayerTechStoreIsOpen", false)
  elseif hasSub(txt, "T04_TEXT6") then
    game.setTutorialProposition("PlayerTechStoreIsOpen", false)
    local pws = game.playerPowers() or {}
    for _, pw in ipairs(pws) do
      if hasSub(pw.name, "SatelliteSweep") and pw.usable and pw.source and canAct("l4_cast_sweep", 25) then
        local c = game.camera()	-- (in the area that is played in: nothing goes outside it)
        game.power(pw.source, pw.name, c.x, c.y, nil, { { c.x + 150, c.y + 100 } })
        return
      end
    end
  end

  if objStatus(tut, "Destroy Enemies") == "active" then
    game.setTutorialProposition("PlayerTechStoreIsOpen", false)
    -- Buy available Allied protocols (prioritize AirPower -> PrecisionStrike / TimeBomb / Cryo)
    if canAct("l4_buy_protos", 15) then
      for _, pr in ipairs(game.protocols() or {}) do
        if pr.canBuy then
          game.buyProtocol(pr.name)
          break
        end
      end
    end

    -- Target non-wall enemy structures & units (PlyrSoviet/BaseTeam)
    local structTargets = {}
    local unitTargets = {}
    for _, e in ipairs(listEnemies(objs)) do
      if not hasSub(e.template, "Wall") then
        if e.structure then
          structTargets[#structTargets + 1] = e
        else
          unitTargets[#unitTargets + 1] = e
        end
      end
    end
    local targets = #structTargets > 0 and structTargets or unitTargets
    if #targets == 0 then
      targets = listEnemies(objs)
    end

    -- Fire offensive player powers on alive BaseTeam structures/units when ready!
    if #targets > 0 and canAct("l4_powers", 25) then
      local tgt = findByScriptName("SovFac", objs) or targets[1]
      local pws = game.playerPowers() or {}
      for i = #pws, 1, -1 do
        local pw = pws[i]
        if pw.usable and (pw.readyIn or 0) == 0 and pw.source then
          if hasSub(pw.name, "Precision") or hasSub(pw.name, "Surgical") then
            game.power(pw.source, pw.name, tgt.x, tgt.y, nil, { { tgt.x + 80, tgt.y + 80 } })
            break
          elseif hasSub(pw.name, "TimeBomb") or hasSub(pw.name, "Cryo") then
            game.power(pw.source, pw.name, tgt.x, tgt.y, 0)
            break
          end
        end
      end
    end

    -- Upgrade ConYard to Heightened & Max Clearance so Guardian Tanks, Century Bombers & Assault Destroyers unlock
    local cy = findMine("AlliedConstructionYard", objs)
    if cy and canAct("l4_cy_tech", 75) then
      local upg = findCommand(cy.id, "AlliedTech2")
      if not (upg and upg.available == true) then
        upg = findCommand(cy.id, "AlliedTech3")
      end
      if upg and upg.available == true then
        game.research(cy.id, upg.name)
      end
    end

    -- Produce Century Bombers & Vindicators at Airfield (flies directly over Soviet walls!)
    local af = findMine("AlliedAirfield", objs)
    local bombers = #listMine("AlliedBomberAircraft", objs) + #listMine("AlliedAntiGroundAircraft", objs)
    if af and bombers < 4 then
      local q = game.queue(af.id) or {}
      local airCmd = findCommand(af.id, "AlliedBomberAircraft")
      if not (airCmd and airCmd.available == true) then
        airCmd = findCommand(af.id, "AlliedAntiGroundAircraft")
      end
      if #q < 2 and airCmd and airCmd.available == true and canAct("l4_prod_air", 30) then
        game.produce(af.id, airCmd.name, 1)
      end
    end

    -- Produce Amphibious Assault Destroyers at Naval Yard (can drive onto Soviet island!)
    local sy = findMine("AlliedNavalYard", objs)
    local ships = #listMine("AlliedAntiNavyShipTech1", objs) + #listMine("AlliedAntiStructureShip", objs)
    if sy and ships < 6 then
      local q = game.queue(sy.id) or {}
      local sCmd = findCommand(sy.id, "AlliedAntiStructureShip")
      if not (sCmd and sCmd.available == true) then
        sCmd = findCommand(sy.id, "AlliedAntiNavyShipTech1")
      end
      if #q < 2 and sCmd and sCmd.available == true and canAct("l4_prod_ship", 35) then
        game.produce(sy.id, sCmd.name, 1)
      end
    end

    -- Produce Amphibious Riptide ACVs & Guardian Tanks at War Factory
    local myVeh = #listMine("AlliedAntiVehicleVehicleTech1", objs) + #listMine("AlliedAntiInfantryVehicle", objs)
    local wfac = findMine("AlliedWarFactory", objs)
    if wfac and myVeh < 8 then
      local q = game.queue(wfac.id) or {}
      local vCmd = findCommand(wfac.id, "AlliedAntiVehicleVehicleTech1")
      if not (vCmd and vCmd.available == true) then
        vCmd = findCommand(wfac.id, "AlliedAntiInfantryVehicle")
      end
      if #q < 2 and vCmd and vCmd.available == true and canAct("l4_prod_gt", 35) then
        game.produce(wfac.id, vCmd.name, 1)
      end
    end
    local myInf = #listMine("AlliedAntiVehicleInfantry", objs)
    local rax = findMine("AlliedBarracks", objs)
    if rax and myInf < 8 then
      local q = game.queue(rax.id) or {}
      local jvCmd = findCommand(rax.id, "AlliedAntiVehicleInfantry")
      if #q < 2 and jvCmd and jvCmd.available == true and canAct("l4_prod_inf", 40) then
        game.produce(rax.id, jvCmd.name, 1)
      end
    end

    -- Send combat units at surviving BaseTeam target
    if #targets > 0 and canAct("l4_assault", 45) then
      local tgt = findByScriptName("SovFac", objs) or targets[1]
      local army = {}
      for _, o in ipairs(listMine(nil, objs)) do
        if not o.structure and o.selectable ~= false
           and not hasSub(o.template, "Miner")
           and not hasSub(o.template, "RepairDrone")
           and not hasSub(o.template, "SpellBook") then
          army[#army + 1] = o.id
        end
      end
      if #army >= 1 then
        game.select(army)
        game.attack(tgt.id)
      end
    end
  end
end

-- ============================================================================
-- Lesson 5: TUTORIAL_Advanced_Smith
-- ============================================================================
local function driveLesson5(tut, objs)
  local txt = tut.tutorialText or ""
  local gt1 = findByScriptName("GT1", objs)
  local gt2 = findByScriptName("GT2", objs)
  local gt3 = findByScriptName("GT3", objs)

  if hasSub(txt, "T05_TEXT1") and not hasSub(txt, "TEXT10") and not hasSub(txt, "TEXT11")
     and not hasSub(txt, "TEXT12") and not hasSub(txt, "TEXT13") and not hasSub(txt, "TEXT14")
     and not hasSub(txt, "TEXT15") and not hasSub(txt, "TEXT16") and not hasSub(txt, "TEXT17")
     and not hasSub(txt, "TEXT18") then
    local spy = findByScriptName("Spy", objs)
    local gen1 = findByScriptName("Gen1", objs)
    if spy and gen1 and canAct("l5_infiltrate", 25) then
      game.select(spy.id)
      game.enter(gen1.id)
    end
  elseif hasSub(txt, "T05_TEXT2") or hasSub(txt, "T05_TEXT3") then
    if gt1 and gt2 and canAct("l5_revmove", 25) then
      game.select({ gt1.id, gt2.id })
      game.reverseMove(751.2, 2061.5)
    end
  elseif hasSub(txt, "T05_TEXT4") then
    if canAct("l5_jump_yuriko", 15) then
      game.lookAt(205.0, 2772.2)
    end
  elseif hasSub(txt, "T05_TEXT5") then
    if canAct("l5_jump_home", 15) then
      game.lookAt(782.8, 1762.5)
    end
  elseif hasSub(txt, "T05_TEXT6") then
    if gt1 and gt2 and canAct("l5_ctrl_grp", 15) then
      game.select({ gt1.id, gt2.id })
      -- CTRL with 1, on the next tick (the selection is there by then)
      ui.after(200, function()
        ui.input.gameKey("1", true, true, false, false)
        ui.input.gameKey("1", false, true, false, false)
      end)
    end
  elseif hasSub(txt, "T05_TEXT7") or hasSub(txt, "T05_TEXT8") then
    if gt1 and gt2 and canAct("l5_sel_gt", 15) then
      game.select({ gt1.id, gt2.id })
    end
  elseif hasSub(txt, "T05_TEXT9") then
    -- Crush enemy Imperial Warriors in PlyrJapan/InfTeam
    if gt1 and gt2 and canAct("l5_crush", 18) then
      game.select({ gt1.id, gt2.id })
      local enemies = listEnemies(objs)
      local best, bestD = nil, 1e30
      for _, e in ipairs(enemies) do
        if e.infantry then
          local d = dist2D(gt1.x, gt1.y, e.x, e.y)
          if d < bestD then
            best, bestD = e, d
          end
        end
      end
      if best then
        -- Drive slightly through the infantry position to guarantee crush contact
        local dx, dy = best.x - gt1.x, best.y - gt1.y
        local len = math.max(1.0, math.sqrt(dx * dx + dy * dy))
        game.move(best.x + dx / len * 35, best.y + dy / len * 35)
      end
    end
  elseif hasSub(txt, "T05_TEXT10") then
    if gt1 and gt2 then
      game.select({ gt1.id, gt2.id })
    end
    game.setTutorialProposition("AdvancedCommandPanelIsOpen", true)
  elseif hasSub(txt, "T05_TEXT11") then
    game.setTutorialProposition("AdvancedCommandPanelIsOpen", true)
    if gt1 and gt2 and canAct("l5_stance", 15) then
      game.select({ gt1.id, gt2.id })
      game.stance({ gt1.id, gt2.id }, "HOLD_POSITION")
    end
  elseif hasSub(txt, "T05_TEXT12") then
    if canAct("l5_def_pos", 25) then
      if gt1 then
        game.stance(gt1.id, "HOLD_POSITION")
        if dist2D(gt1.x, gt1.y, 408.5, 2318.5) > 35 then
          game.select(gt1.id)
          game.move(408.5, 2318.5)
        end
      end
      if gt2 then
        game.stance(gt2.id, "HOLD_POSITION")
        if dist2D(gt2.x, gt2.y, 855.8, 2482.5) > 35 then
          game.select(gt2.id)
          game.move(855.8, 2482.5)
        end
      end
      if gt3 then
        game.stance(gt3.id, "HOLD_POSITION")
        if dist2D(gt3.x, gt3.y, 1169.8, 2003.8) > 35 then
          game.select(gt3.id)
          game.move(1169.8, 2003.8)
        end
      end
    end
  elseif hasSub(txt, "T05_TEXT13") then
    local cy = findByScriptName("Conyard", objs) or findMine("AlliedConstructionYard", objs)
    if cy and #listMine("AlliedBaseDefense", objs) < 1 then
      stepBuildAndPlace(cy.id, "AlliedBaseDefense", cy.x + 120, cy.y + 120, 0, 380)
    end
  elseif hasSub(txt, "T05_TEXT14") then
    local cy = findByScriptName("Conyard", objs) or findMine("AlliedConstructionYard", objs)
    if cy and #listMine("AlliedWallPiece", objs) < 2 then
      local cqs = game.construction(cy.id) or {}
      local wallReady = nil
      local wallInQueue = false
      for _, q in ipairs(cqs) do
        if q.name and hasSub(q.name, "AlliedWallPiece") then
          wallInQueue = true
          if q.ready then wallReady = q.name end
        end
      end
      if wallReady and canAct("l5_place_wall", 15) then
        local sx, sy = findPlaceSpot(cy.id, wallReady, cy.x - 140, cy.y + 140, 380, 25, 0)
        if sx and sy then
          game.placeWall(cy.id, wallReady, sx, sy, sx + 90, sy)
        end
      elseif not wallInQueue then
        local cmd = findCommand(cy.id, "AlliedWallPiece")
        if cmd and cmd.enabled ~= false and canAct("l5_build_wall", 20) then
          game.build(cy.id, cmd.name)
        end
      end
    end
  elseif hasSub(txt, "T05_TEXT15") or hasSub(txt, "T05_TEXT16") then
    local ids = {}
    for _, nm in ipairs({ "Mirage", "GT1", "GT2", "GT3" }) do
      local u = findByScriptName(nm, objs)
      if u and u.selectable ~= false then ids[#ids + 1] = u.id end
    end
    if #ids > 0 and canAct("l5_sel_mirage", 15) then
      game.select(ids)
    end
  elseif hasSub(txt, "T05_TEXT17") then
    local ids = {}
    local first = nil
    for _, nm in ipairs({ "Mirage", "GT1", "GT2", "GT3" }) do
      local u = findByScriptName(nm, objs)
      if u and u.selectable ~= false then
        ids[#ids + 1] = u.id
        first = first or u
      end
    end
    if first and canAct("l5_wpmode", 15) then
      -- the event is an order given in waypoint mode, not the key (1.12: 0x4EC460); a step aside is enough
      game.select(ids)
      game.commandMode("waypoint", true)
      game.move(first.x + 20, first.y)
      game.commandMode("waypoint", false)
    end
  elseif hasSub(txt, "T05_TEXT18") or objStatus(tut, "Suppression") == "active" then
    local house = findByScriptName("Hosue1", objs)
    local javs = {}
    for _, nm in ipairs({ "Jav1", "Jav2", "Jav3" }) do
      local j = findByScriptName(nm, objs)
      if j then javs[#javs + 1] = j.id end
    end
    if house and #javs > 0 and canAct("l5_jav_atk", 20) then
      game.select(javs)
      game.attack(house.id)
    end
  else
    -- Between HF7 and T05_TEXT10, selecting GT1 & GT2 advances HF7!
    if gt1 and gt2 and gt1.selectable ~= false and objStatus(tut, "Advanced Commands") == "active" and canAct("l5_idle_sel", 25) then
      game.select({ gt1.id, gt2.id })
    end
  end
end

-- ============================================================================
-- Lesson 6: TUTORIAL_AICommander_Smith
-- ============================================================================
local function driveLesson6(tut, objs)
  -- Activate HotSpot whenever visible
  for _, hs in ipairs(tut.hotSpots or {}) do
    if hs.visible and not hs.active and canAct("l6_hs_" .. hs.id, 20) then
      game.activateHotSpot(hs.id)
      return
    end
  end

  if objStatus(tut, "OBJECTIVE01") == "active" and tut.coopAIOrder ~= "holdPosition" and canAct("l6_o1", 25) then
    game.setCoopAIOrder("holdPosition", 344.6, 1672.1)
  elseif objStatus(tut, "OBJECTIVE02") == "active" and tut.coopAIOrder ~= "holdObject" and canAct("l6_o2", 25) then
    local bar = findByScriptName("UNIT - Allied Barracks", objs) or findByScriptName("UNIT - Allied Barracks 01", objs)
    if not bar then
      for _, e in ipairs(listEnemies(objs)) do
        if hasSub(e.template, "AlliedBarracks") then
          bar = e
          break
        end
      end
    end
    if bar then
      game.setCoopAIOrder("holdObject", bar.x, bar.y, bar.id)
    end
  elseif objStatus(tut, "OBJECTIVE03") == "active" and tut.coopAIOrder ~= "assault" and canAct("l6_o3", 25) then
    game.setCoopAIOrder("assault", 2353.7, 1855.1)
  elseif objStatus(tut, "OBJECTIVE04") == "active" and tut.coopAIOrder ~= "normal" and canAct("l6_o4", 25) then
    game.setCoopAIOrder("normal")
  end
end

local DRIVERS = {
  [1] = driveLesson1,
  [2] = driveLesson2,
  [3] = driveLesson3,
  [4] = driveLesson4,
  [5] = driveLesson5,
  [6] = driveLesson6,
}

-- CAMPAIGN_MISSION=1..6: that lesson only, so that several can run at once
local only = game.launch().testMission
local startIdx, lastIdx = only or 1, only or 6
local idx = startIdx
local phase = "start"
local lessonTicks = 0
local totalTicks = 0
local timerId

local function resetLessonState()
  L = {
    cooldowns = {},
    placingTick = {},
    acked = {},
    lastText = "",
    objStates = {},
    completedCount = 0,
    sawVictoryResult = false,
  }
end

timerId = ui.every(15, function()
  totalTicks = totalTicks + 1
  if totalTicks > 12000 then
    expect(false, string.format("global timeout at lesson %d phase=%s mode=%s frame=%s",
      idx, tostring(phase), tostring(game.mode()), tostring(game.inGame() and game.frame() or -1)))
    ui.cancel(timerId)
    ui.quit()
    return
  end

  local mode = game.mode()
  if phase == "start" then
    if mode ~= "shell" or shell.busy() then
      return
    end
    if idx > lastIdx then
      local finalCatalog = game.tutorials() or {}
      local allStars = true
      for i = startIdx, lastIdx do
        if not (finalCatalog[i] and finalCatalog[i].completed) then
          allStars = false
        end
      end
      expect(allStars, "the tutorial completion stars persisted as completed")
      print(string.format("tutorial_play: DONE (%d passed, %d failed)", passed, failed))
      ui.cancel(timerId)
      ui.quit()
      return
    end

    resetLessonState()
    local ok, err = game.startTutorial(idx)
    expect(ok == true, string.format("start lesson %d (%s) err=%s",
      idx, lessons[idx] and lessons[idx].map or "?", tostring(err)))
    if not ok then
      idx = idx + 1
      return
    end
    phase = "play"
    lessonTicks = 0
  elseif phase == "play" then
    lessonTicks = lessonTicks + 1
    if mode == "game" and game.inGame() then
      if not L.ffSet and game.fastForward then
        L.ffSet = true
        game.fastForward(true)
      end
      local res = game.result()
      if res == "victory" and not L.sawVictoryResult then
        L.sawVictoryResult = true
        print(string.format("[L%d f=%d] VICTORY RESULT!", idx, game.frame()))
      elseif res == "defeat" then
        expect(false, string.format("lesson %d ended in DEFEAT at frame %d", idx, game.frame()))
        game.exitGame()
        phase = "wait_return"
        return
      end

      local tut = game.tutorial() or {}
      ackPopups(tut)

      if idx == 1 then
        if (tut.subtitle or "") ~= "" and (tut.subtitle or ""):sub(1, 1) ~= "*" then
          L.sawSubtitle = true
        end
        local cam = game.camera and game.camera() or nil
        if cam and cam.angle and math.abs(cam.angle - 0.8228) < 0.15 then
          L.sawFinalCamAngle = true
        end
        if not L.sawPk12AtParking then
          local pk8 = findByScriptName("UNIT - Peacekeeper 08")
          local pk12 = findByScriptName("UNIT - Peacekeeper 12")
          if pk8 and pk12 and not L.sentInitialAtkMove
             and dist2D(pk8.x, pk8.y, 1312.5, 1389.1) < 35.0
             and dist2D(pk12.x, pk12.y, 1430.6, 1505.3) < 35.0 then
            L.sawPk12AtParking = true
          end
        end
      end

      if (tut.subtitle or "") ~= (L.lastSubtitle or "") then
        L.lastSubtitle = tut.subtitle
        print(string.format("[L%d f=%d] subtitle -> %s", idx, game.frame(), L.lastSubtitle))
      end
      if (tut.tutorialText or "") ~= L.lastText then
        L.lastText = tut.tutorialText or ""
        if L.lastText ~= "" then
          print(string.format("[L%d f=%d] prompt -> %s", idx, game.frame(), L.lastText))
        end
      end

      local comp = 0
      for _, o in ipairs(tut.objectives or {}) do
        if o.status == "completed" then
          comp = comp + 1
        end
        if L.objStates[o.id] ~= o.status then
          L.objStates[o.id] = o.status
          print(string.format("[L%d f=%d] objective '%s' (%s) -> %s",
            idx, game.frame(), tostring(o.id), tostring(o.description), tostring(o.status)))
        end
      end
      if comp > L.completedCount then
        L.completedCount = comp
      end

      if not L.sawVictoryResult and not tut.inputDisabled and game.frame() >= 5 then
        local drv = DRIVERS[idx]
        if drv then
          drv(tut, allObjects())
        end
      end

      if lessonTicks > 3000 or game.frame() > 25000 then
        expect(false, string.format("lesson %d timed out at frame %d (lastPrompt=%s completedObjs=%d)",
          idx, game.frame(), tostring(L.lastText), L.completedCount))
        game.exitGame()
        phase = "wait_return"
      end
    elseif mode == "shell" and lessonTicks > 10 then
      -- Mission exited back to shell! Verify completion star & tutorial menu screen
      local cat = game.tutorials() or {}
      local starLit = cat[idx] and cat[idx].completed == true
      expect(starLit, string.format("lesson %d completed end-to-end & completion star lit (completedObjs=%d)",
        idx, L.completedCount))
      expect(L.completedCount >= 1, string.format("lesson %d completed >= 1 primary objectives (got %d)",
        idx, L.completedCount))
      if idx == 1 then
        -- a dialog event's text is shown only if it begins with a star (0xAC4CB0, Uprising's 0xADB7B0): none of Uprising's lessons' does
        local starred = (ui.string("DIALOGEVENT:MT01_GUARDIAN01") or ""):sub(1, 1) == "*"
        expect((L.sawSubtitle == true) == starred, "lesson 1's dialog subtitles, without the leading '*', if the data has them")
        expect(L.sawPk12AtParking == true, "lesson 1 Donut Shop Peacekeeper 12 exited synchronously and walked to parking spot waypoint")
        expect(L.sawFinalCamAngle == true, "lesson 1 Final Camera rotated camera yaw to ~0.823 rad")
      end
      idx = idx + 1
      phase = "start"
    end
  elseif phase == "wait_return" then
    if mode == "shell" and not shell.busy() then
      idx = idx + 1
      phase = "start"
    end
  end
end)
