-- tests/game/playtest11.lua -- Playtest-11 retail parity verification across d (retail) and o (*_OLD=1) modes.
-- Driven by tools/ra3/scenarios/playtest11_parity.txt.

local ui = require("ui")
local bar = require("hud.commandbar")

local HEADLESS = game.launch and game.launch().headless
local memo = {}

local function swNew(name)
  return not game.ruleSwitch or game.ruleSwitch(name)
end

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function findRepairDrone()
  for _, id in ipairs(game.objects()) do
    local o = game.object(id)
    if o and o.template and string.find(o.template, "AlliedWarFactoryRepairDrone", 1, true) then
      return o
    end
  end
  return nil
end

local steps = {
  { "TacticalHUD active and commandbar initialized", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      bar.update(0)
      return ui.screen("tacticalhud") ~= nil
    end, 15 },

  { "Issues #2 & #9: EngineerContain/InfiltratorContain buildings hide ShowPips while Riptide ACV shows 5 pips", function()
      local cy, bk, acv = unit("cy1"), unit("bk1"), unit("acv1")
      if not (cy and bk and acv) then
        memo.log = "waiting for cy1/bk1/acv1"
        return false
      end
      local cyShown, cyCnt = game.containPips(cy.id)
      local bkShown, bkCnt = game.containPips(bk.id)
      local acvShown, acvCnt, acvGarr = game.containPips(acv.id)
      memo.log = string.format("cy=%s(%d) bk=%s(%d) acv=%s(%d,garr=%s)",
        tostring(cyShown), cyCnt, tostring(bkShown), bkCnt, tostring(acvShown), acvCnt, tostring(acvGarr))
      scenario.log("playtest11 #2/#9: " .. memo.log)
      if swNew("GGC_RA3_CONTAIN_PIPS_REPAIR_ANCHOR_OLD") then
        return cyShown == false and bkShown == false and acvShown == true and acvCnt == 5 and acvGarr == false
      else
        return cyShown == true and bkShown == true and acvShown == true and acvCnt == 5
      end
    end, 15 },

  { "Issues #3 & #7: 4-column SelectionRefinementPage layout (52x52) and production ghost RallyPointMarker", function()
      local u1, u2, u3, u4, u5 = unit("u_pk"), unit("u_eng"), unit("u_dog"), unit("acv1"), unit("jav1")
      if not (u1 and u2 and u3 and u4 and u5) then
        memo.log = "waiting for 5 unit types"
        return false
      end
      -- Test #7: AlliedBarracks has non-zero NaturalRallyPoint -> spawns RallyPointMarker ghost; AlliedConstructionYard (0,0,0) -> none
      local okB, _, hasRallyB, rx1, ry1 = game.ghost("AlliedBarracks", 1700, 1850, 0, true)
      local _, _, hasRallyRot, rx2, ry2 = game.ghost("AlliedBarracks", 1700, 1850, 90, true)
      local okCy, _, hasRallyCy = game.ghost("AlliedConstructionYard", 1700, 1850, 0, true)
      game.ghost(nil)

      -- Test #3: Select 5 distinct unit types and check button coordinates on Page 0
      game.select({ u1.id, u2.id, u3.id, u4.id, u5.id }, true)
      bar.select(0)
      bar.update(0)
      local btns = bar.chosen()
      local coords = {}
      for i, b in ipairs(btns) do
        coords[i] = { x = b.x, y = b.y }
      end
      game.select({}, true)
      bar.update(0)

      local distB = (rx1 and ry1) and math.sqrt((rx1 - 1700) ^ 2 + (ry1 - 1850) ^ 2) or 0
      local rotDiff = (rx1 and rx2) and (math.abs(rx1 - rx2) + math.abs(ry1 - ry2)) or 0
      memo.log = string.format("btns=%d b4=(%s,%s) b5=(%s,%s) rallyB=%s(d=%.1f,rot=%.1f) rallyCy=%s",
        #btns,
        tostring(coords[4] and coords[4].x), tostring(coords[4] and coords[4].y),
        tostring(coords[5] and coords[5].x), tostring(coords[5] and coords[5].y),
        tostring(hasRallyB), distB, rotDiff, tostring(hasRallyCy))
      scenario.log("playtest11 #3/#7: " .. memo.log)

      if swNew("GGC_RA3_GHOST_RALLY_REFINEMENT_GRID_OLD") then
        return okB == true and okCy == true and hasRallyB == true and hasRallyRot == true and hasRallyCy == false and
               distB > 35.0 and rotDiff > 35.0 and
               #btns == 5 and
               coords[1].x == 0 and coords[1].y == 0 and
               coords[2].x == 52 and coords[2].y == 0 and
               coords[3].x == 104 and coords[3].y == 0 and
               coords[4].x == 156 and coords[4].y == 0 and
               coords[5].x == 0 and coords[5].y == 52
      else
        return hasRallyB == false and hasRallyCy == false and
               (#btns == 0 or (#btns == 5 and coords[4].x == 0 and coords[4].y == 52))
      end
    end, 15 },

  { "Issues #10a, #11, #5 & #8 (mid-game window f22..f70): Javelin USER_7 + PREATTACK_B without laser, force-attack hover gate, Spectrum FX_WeaponA beam, and Chrono Rift lost collision", function()
      local f = game.frame()
      local jav = unit("jav1")
      local fa, byp, forced = unit("fa_tank"), unit("ally_bystander"), unit("ally_forced")
      local stMain, stAssist = unit("st_main"), unit("st_assist")
      local cy, riftPp, walker = unit("cy1"), unit("rift_pp"), unit("walker_tk")
      if not (jav and fa and byp and forced and stMain and stAssist and cy and riftPp and walker) then
        memo.log = "waiting for combat units"
        return false
      end

      -- Record USER_7 right after toggle (frames 21..35)
      if f >= 21 and f <= 40 then
        local u7 = game.drawConditions(jav.id, "USER_7")
        if u7 then
          memo.sawUser7 = true
        end
      end

      -- Record Javelin PreAttackDelay (frames 30..65): PREATTACK_B on, PREATTACK_A off, LaserId=1 OFF!
      if f >= 30 and f <= 65 then
        local preB, preA = game.drawConditions(jav.id, "PREATTACK_B", "PREATTACK_A")
        local laserOn = game.activeLaser(jav.id, 1)
        if preB and not preA then
          memo.sawPreAttackB = true
        end
        if laserOn then
          memo.prematureLaser = true
        end
      end

      -- Record Spectrum Tower assist beam (LaserId=2) hitting st_main's FX_WeaponA crystal (z - stMain.z ~ 53.6 vs 25.5)
      local linkOn, _, _, lz = game.activeLaser(stAssist.id, 2)
      if linkOn and lz then
        memo.prismRelZ = lz - (stMain.z or 0)
      end

      -- Record Issue #11 while fa_tank is actively force-attacking ally_forced (frames 25..70)
      if f >= 25 and f <= 70 and memo.hoverCanAttackBystander == nil then
        memo.hoverCanAttackBystander = game.canAttackObject(fa.id, byp.id, false)
        memo.forcedCanAttackBystander = game.canAttackObject(fa.id, byp.id, true)
      end

      -- Record Issue #8 while rift_pp is phased out in Chrono Rift (frames 40..68)
      if f >= 40 and f <= 68 then
        if memo.canPlaceOverRift == nil then
          memo.canPlaceOverRift = (game.canPlace(cy.id, "AlliedPowerPlant", 1700, 1980, -45) == true)
        end
        local dx = (walker.x or 0) - 1700
        local dy = (walker.y or 0) - 1980
        local d = math.sqrt(dx * dx + dy * dy)
        if not memo.minWalkerDist or d < memo.minWalkerDist then
          memo.minWalkerDist = d
        end
      end

      if f < 68 then
        return false
      end

      memo.log = string.format(
        "u7=%s preB=%s premLaser=%s prismRelZ=%s hoverAlly=%s forceAlly=%s placeRift=%s walkDist=%.1f",
        tostring(memo.sawUser7), tostring(memo.sawPreAttackB), tostring(memo.prematureLaser),
        tostring(memo.prismRelZ and string.format("%.1f", memo.prismRelZ)),
        tostring(memo.hoverCanAttackBystander), tostring(memo.forcedCanAttackBystander),
        tostring(memo.canPlaceOverRift), memo.minWalkerDist or 999)
      scenario.log("playtest11 mid: " .. memo.log)

      local okLaser = true
      if swNew("GGC_RA3_LASER_TARGET_BONE_ORDERING_OLD") then
        okLaser = (memo.sawUser7 == true) and (memo.sawPreAttackB == true) and (memo.prematureLaser ~= true) and
                  (memo.prismRelZ ~= nil and memo.prismRelZ > 45.0)
      else
        okLaser = (memo.sawUser7 ~= true) and (memo.prismRelZ == nil or memo.prismRelZ < 35.0)
      end

      local okHover = true
      if swNew("GGC_RA3_FORCE_ATTACK_HOVER_CLICK_OLD") then
        okHover = (memo.hoverCanAttackBystander == false) and (memo.forcedCanAttackBystander == true)
      elseif swNew("GGC_RA3_FORCE_ATTACK_FRIEND_OLD") then
        okHover = (memo.hoverCanAttackBystander == true)
      else
        okHover = (memo.hoverCanAttackBystander == false)
      end

      local okRift = true
      if swNew("GGC_RA3_CHRONO_RIFT_PHASE_COLLIDE_OLD") then
        okRift = (memo.canPlaceOverRift == true) and ((memo.minWalkerDist or 999) < 22.0)
      else
        okRift = (memo.canPlaceOverRift == false) and ((memo.minWalkerDist or 999) > 25.0)
      end

      return okLaser and okHover and okRift
    end, 90 },

  { "Issues #10b, #8 return & #4 (f80..f155): Javelin FIRING_B + active LaserId=1, Chrono Rift collision restored, and RepairDrone returns to idle", function()
      local f = game.frame()
      local jav = unit("jav1")
      local cy = unit("cy1")
      local drone = findRepairDrone()
      local tank = unit("tank_dmg")
      if not (jav and cy and drone and tank) then
        memo.log = "waiting for jav/drone/tank"
        return false
      end

      -- Record Javelin firing phase (frames 78..120): FIRING_B and LaserId=1 active!
      if f >= 78 and f <= 130 then
        local firB = game.drawConditions(jav.id, "FIRING_B")
        local laserOn = game.activeLaser(jav.id, 1)
        if firB then
          memo.sawFiringB = true
        end
        if laserOn then
          memo.sawFiringLaser = true
        end
      end

      -- Record RepairDrone returning to idle once tank_dmg is full health (480/480) and detached
      if (tank.health or 0) >= (tank.maxHealth or 480) and drone.idle == true then
        memo.sawDroneIdleAfterHeal = true
      end

      -- After frame 135, rift_pp returned to world (at frame ~101): placement at (1700, 1980) must be blocked again!
      if f < 135 then
        return false
      end
      local placeAfterReturn = (game.canPlace(cy.id, "AlliedPowerPlant", 1700, 1980, -45) == true)
      memo.log = string.format("firB=%s firLaser=%s droneIdle=%s(cur=%s) placeAfterReturn=%s",
        tostring(memo.sawFiringB), tostring(memo.sawFiringLaser),
        tostring(memo.sawDroneIdleAfterHeal), tostring(drone.idle), tostring(placeAfterReturn))
      scenario.log("playtest11 late: " .. memo.log)

      local okFiring = true
      if swNew("GGC_RA3_LASER_TARGET_BONE_ORDERING_OLD") then
        okFiring = (memo.sawFiringB == true) and (memo.sawFiringLaser == true)
      end

      local okDrone = true
      if swNew("GGC_RA3_DRONE_DETACH_IDLE_OLD") then
        okDrone = (memo.sawDroneIdleAfterHeal == true)
      elseif swNew("GGC_RA3_ATTACH_PARITY_1B3_OLD") then
        okDrone = (memo.sawDroneIdleAfterHeal ~= true)
      else
        okDrone = (memo.sawDroneIdleAfterHeal == true)
      end

      return okFiring and okDrone and (placeAfterReturn == false)
    end, 100 },
}

local current, since = 1, 0
local EVERY = 2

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
for t = 10, 166, EVERY do
  frames[t] = tick
end
return frames
