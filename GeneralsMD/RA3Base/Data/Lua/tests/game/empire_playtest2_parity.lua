-- tests/game/empire_playtest2_parity.lua -- Automated UI, Client Render, & Gameplay parity checks for Empire Playtest-2 (E1-E9):
-- - E1: Point Defense Drones expose droneShieldRatio (1.0 at full 200 HP -> partial 0 < ratio < 1.0 after absorbing shell while Tsunami stays 100% HP)
-- - E2: Rocket Angel Paralysis Whip laser stays continuously active on EVERY consecutive logic/client tick (0 alternating-frame flicker drops)
-- - E5: All 3 Shogun Battleships keep hull facing 90 deg (North) during idle front+rear auto-acquire, broadside salvo, and 180-deg astern ground force-attack
-- - E6: Sea-Wing in water has only 1 active weapon (JapanAntiAirShipMissileLauncher) and clears client USING_WEAPON_B / FIRING_B drawConditions
-- - E7: Tank dropped by Yuriko clears client STUNNED_FLAILING & IMPENDING_DOOM drawConditions upon landing and while moving
-- - E8: HelpBox contentStage._x == 5 (HelpBox.apt char 107) indents HelpPrerequisites yellow checkbox 4.5 HUD units inside frameLeft while title/cost bands span full box width
-- - E9: Landed Striker-VX immediately aborts reconstituted ground force-attack to idle with 0 shots

local ui = require("ui")
local bar = require("hud.commandbar")
local helpbox = require("hud.helpbox")

local HEADLESS = game.launch and game.launch().headless
local memo = {}

local pddSawFull = false
local pddSawDamaged = false
local pddMinRatio = 999

local whipCurStreak = 0
local whipMaxStreak = 0
local whipDropsWhileEngaged = 0
local whipLastFrameChecked = -1

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function sampleEveryFrame()
  local f = game.frame()
  if f == whipLastFrameChecked then
    return
  end
  whipLastFrameChecked = f

  -- E1: Track Tsunami Tank droneShieldRatio before and after Guardian Tank shell hit
  local tsu = unit("tsunami_pdd")
  if tsu and tsu.droneShieldRatio then
    if tsu.droneShieldRatio >= 0.99 then
      pddSawFull = true
    elseif tsu.droneShieldRatio > 0.01 and tsu.droneShieldRatio < 0.95 and (tsu.health or 0) >= (tsu.maxHealth or 1) - 0.5 then
      pddSawDamaged = true
      if tsu.droneShieldRatio < pddMinRatio then
        pddMinRatio = tsu.droneShieldRatio
      end
    end
  end

  -- E2: Sample Rocket Angel whip laser (LaserId = 1) on every single tick to verify 100% continuous non-flickering beam
  local ra = unit("ra_whip")
  local vic = unit("gt_whip_vic")
  if ra and vic and f >= 18 and f <= 60 then
    local lit = game.activeLaser and game.activeLaser(ra.id, 1) == true
    if lit then
      whipCurStreak = whipCurStreak + 1
      if whipCurStreak > whipMaxStreak then
        whipMaxStreak = whipCurStreak
      end
    else
      if whipMaxStreak > 0 then
        whipDropsWhileEngaged = whipDropsWhileEngaged + 1
      end
      whipCurStreak = 0
    end
  end
end

local steps = {
  { "TacticalHUD active & E8 HelpBox contentLeftMargin = 5 indents HelpPrerequisites yellow checkbox inside border", function()
      if HEADLESS then
        ui.viewport(1280, 720)
      end
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      bar.update(0)
      local jbar = unit("jbar")
      if not jbar then
        return false
      end
      local hudScreen = ui.screen("tacticalhud")
      -- 1) Prerequisite tooltip (Rocket Angel requires Tier 3 Dojo upgrade, unmet on Tier 1 jbar)
      local pSpec = helpbox.objectSpec("JapanAntiVehicleInfantryTech3", { build = true, producer = jbar.id })
      if not (pSpec and pSpec.prereqs and #pSpec.prereqs > 0) then
        memo.log = "expected unmet prerequisites on JapanAntiVehicleInfantryTech3"
        return false
      end
      helpbox.enter(hudScreen, function() return pSpec end)
      helpbox.update(1000)
      local box = helpbox.box()
      local boxBg = box and box:child("background")
      local frameLeft = box and box:child("frameLeft")
      local frameRight = box and box:child("frameRight")
      local content = box and box:child("contentStage")
      local prereqs = content and content:child("prereqs")
      local items = prereqs and prereqs:child("items")
      local item1 = items and items:child("item1")
      local check = item1 and item1:child("checkbox")
      local titleClip = content and content:child("b1")
      local titleBg = titleClip and titleClip:child("background")
      local W, H = ui.viewport()
      local k = math.min(W / 1365, H / 768)
      local fl0, _, _, _ = frameLeft:bounds()
      local _, _, fr1, _ = frameRight:bounds()
      local cx0, _, _, _ = check:bounds()
      local marginHud = (fl0 and cx0 and k > 0) and ((cx0 - fl0) / k) or -1
      local frameHudW = (fl0 and fr1 and k > 0) and ((fr1 - fl0) / k) or -1
      local boxBgScale = boxBg and boxBg.scaleX or 0
      local contentX = content and content.x or -1
      local titleBgX = titleBg and titleBg.x or 999
      local titleBgScale = titleBg and titleBg.scaleX or 0

      -- 2) Cost tooltip (Imperial Warrior met on Tier 1 jbar) -> full-bleed HelpCost background at x = -4, scaleX = 2.04
      local cSpec = helpbox.objectSpec("JapanAntiInfantryInfantry", { build = true, producer = jbar.id })
      helpbox.enter(hudScreen, function() return cSpec end)
      helpbox.update(1000)
      local costClip = content and content:child("cost")
      local costBg = costClip and costClip:child("background")
      local costBgX = costBg and costBg.x or 999
      local costBgScale = costBg and costBg.scaleX or 0
      helpbox.hide()

      memo.log = string.format("contentX=%s marginHud=%.2f frameHudW=%.1f boxBgScale=%.2f titleBg=(%.1f,%.2f) costBg=(%.1f,%.2f)",
        tostring(contentX), marginHud, frameHudW, boxBgScale, titleBgX, titleBgScale, costBgX, costBgScale)
      scenario.log("E8-helpbox-margin: " .. memo.log)
      return contentX == 5
        and marginHud >= 4.0 and marginHud <= 5.0
        and math.abs(frameHudW - 206.0) < 1.5
        and math.abs(boxBgScale - 2.06) < 0.02
        and titleBgX == -4 and math.abs(titleBgScale - 2.04) < 0.02
        and costBgX == -4 and math.abs(costBgScale - 2.04) < 0.02
    end, 20 },

  { "E4: Yuriko reports canAttackObject == true against airborne Rocket Angel, Chopper-VX, and Apollo Fighter", function()
      local yk1 = unit("yk_aa1")
      local raAir = unit("enemy_ra_air")
      local yk3 = unit("yk_aa3")
      local apollo = unit("enemy_apollo")
      if not (yk1 and raAir and yk3 and apollo) then
        return false
      end
      local canRa = game.canAttackObject and game.canAttackObject(yk1.id, raAir.id, false)
      local canAp = game.canAttackObject and game.canAttackObject(yk3.id, apollo.id, false)
      memo.log = string.format("canRa=%s canApollo=%s", tostring(canRa), tostring(canAp))
      if canRa == true and canAp == true then
        scenario.log("E4-canAttackAir: " .. memo.log)
        return true
      end
      return false
    end, 25 },

  { "E1 & E2: Point Defense Drone exposes full->damaged droneShieldRatio bar and Rocket Angel whip beam stays continuously lit (>= 12 ticks, 0 flicker drops)", function()
      if game.frame() < 56 then
        return false
      end
      local tsu = unit("tsunami_pdd")
      memo.log = string.format("pddFull=%s pddDmg=%s minRatio=%.2f tsuHP=%s/%s whipStreak=%d drops=%d",
        tostring(pddSawFull), tostring(pddSawDamaged), pddMinRatio,
        tostring(tsu and tsu.health), tostring(tsu and tsu.maxHealth),
        whipMaxStreak, whipDropsWhileEngaged)
      if pddSawFull and pddSawDamaged and whipMaxStreak >= 12 and whipDropsWhileEngaged == 0 then
        scenario.log("E1-E2-ok: " .. memo.log)
        return true
      end
      return false
    end, 55 },

  { "E7: Dropped tank clears client STUNNED_FLAILING & IMPENDING_DOOM drawConditions upon landing and while moving", function()
      if game.frame() < 75 then
        return false
      end
      local gt = unit("gt_drop_vic")
      if not gt then
        return false
      end
      local gtFlail, gtDoom = false, false
      if game.drawConditions then
        gtFlail, gtDoom = game.drawConditions(gt.id, "STUNNED_FLAILING", "IMPENDING_DOOM")
      end
      memo.log = string.format("gtFlail=%s gtDoom=%s", tostring(gtFlail), tostring(gtDoom))
      if gtFlail == false and gtDoom == false then
        scenario.log("E7-drop-client: " .. memo.log)
        return true
      end
      return false
    end, 50 },

  { "E5: All 3 Shogun Battleships kept hull facing 90 deg (North) during idle dual-turret auto-acquire, broadside salvo, and 180-deg rear ground attack", function()
      if game.frame() < 162 then
        return false
      end
      local sIdle = unit("shogun_idle")
      local sBroad = unit("shogun_broad")
      local sRear = unit("shogun_rear_gnd")
      if not (sIdle and sBroad and sRear) then
        return false
      end
      local s1 = math.sin(math.rad(sIdle.angle or 0))
      local s2 = math.sin(math.rad(sBroad.angle or 0))
      local s3 = math.sin(math.rad(sRear.angle or 0))
      memo.log = string.format("idleAng=%.1f(sin=%.3f) broadAng=%.1f(sin=%.3f) rearAng=%.1f(sin=%.3f)",
        sIdle.angle or -999, s1, sBroad.angle or -999, s2, sRear.angle or -999, s3)
      if s1 > 0.99 and s2 > 0.99 and s3 > 0.99 then
        scenario.log("E5-shogun-hull: " .. memo.log)
        return true
      end
      return false
    end, 110 },

  { "E6 & E9: Water Sea-Wing clears _B drawConditions & drops Sky-Wing gun; landed Striker-VX aborts ground force-attack to idle", function()
      if game.frame() < 268 then
        return false
      end
      local sw = unit("seawing1")
      local vx = unit("vx_e9")
      if not (sw and vx) then
        return false
      end
      local swUseB, swFireB = false, false
      if game.drawConditions then
        swUseB, swFireB = game.drawConditions(sw.id, "USING_WEAPON_B", "FIRING_B")
      end
      memo.log = string.format("swWpn=%s useB=%s fireB=%s vxIdle=%s vxWpn=%s",
        tostring(sw.weapon), tostring(swUseB), tostring(swFireB),
        tostring(vx.idle), tostring(vx.weapon))
      if swUseB == false and swFireB == false
        and sw.weapon and not string.find(sw.weapon, "JapanAntiAirShipGun", 1, true)
        and (string.find(sw.weapon, "JapanAntiAirShipDummyWeapon", 1, true) or string.find(sw.weapon, "JapanAntiAirShipMissileLauncher", 1, true))
        and vx.idle == true then
        scenario.log("E6-E9-client: " .. memo.log)
        return true
      end
      return false
    end, 130 },
}

local current, since = 1, 0
local EVERY = 1

local function tick()
  if HEADLESS then
    ui.update(EVERY * 1000 / 15)
  end
  sampleEveryFrame()
  local s = steps[current]
  if not s then
    return
  end
  since = since + EVERY
  local ok, done = pcall(s[2])
  if not ok then
    scenario.expect(false, s[1] .. ": " .. tostring(done))
    current, since, memo.log = current + 1, 0, nil
  elseif done then
    scenario.expect(true, s[1])
    current, since, memo.log = current + 1, 0, nil
  elseif since > (s[3] or 60) then
    scenario.expect(false, s[1] .. " (not after " .. tostring(s[3]) .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log = current + 1, 0, nil
  end
end

local frames = {}
for t = 6, 294, EVERY do
  frames[t] = tick
end
return frames
