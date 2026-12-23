-- tests/game/allies_playtest20.lua -- Allied Playtest-20 (盟军问题2) retail 1.12 parity verification (A1..A20).
-- Driven by tools/ra3/scenarios/allies_playtest20_parity.txt.

local ui = require("ui")
local aim = require("hud.aim")
local bar = require("hud.commandbar")
local commandmodebar = require("hud.commandmodebar")
local helpbox = require("hud.helpbox")
local powers = require("hud.powers")
local radar = require("hud.radar")
local selection = require("hud.selection")
local techstore = require("hud.techstore")
local timers = require("hud.timers")

local HEADLESS = game.launch and game.launch().headless
local memo = {}

local function swNew(name)
  return not game.ruleSwitch or game.ruleSwitch(name)
end

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function selectedIs(id)
  local sel = game.selection and game.selection()
  return sel and #sel == 1 and sel[1] == id
end

local function clickClip(obj)
  if not obj or not obj.alive then
    return false
  end
  local x0, y0, x1, y1 = obj:bounds()
  if not x0 then
    return false
  end
  local x, y = (x0 + x1) / 2, (y0 + y1) / 2
  ui.input.move(x, y)
  ui.input.click(x, y)
  return true
end

local function findPower(substr)
  powers.update(500)
  for _, p in ipairs(powers.list() or {}) do
    if p.name and string.find(p.name, substr, 1, true) then
      return p
    end
  end
  return nil
end

local function hasProtocol(name)
  for _, pr in ipairs(game.protocols() or {}) do
    if pr.name == name then
      return pr.bought == true
    end
  end
  return false
end

local steps = {
  { "TacticalHUD active", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      return ui.screen("tacticalhud") ~= nil
    end, 20 },

  { "A5, A14, A19 & A8: Spectrum Tower 1x1 snap, message font scale, Refinery unrotated ghost rally, HelpBox energy & full-width cost bg", function()
      -- A5: AlliedBaseDefenseAdvanced snaps to exact same 1x1 cell center as AlliedBaseDefense
      local tTur = game.template("AlliedBaseDefense")
      local tSpec = game.template("AlliedBaseDefenseAdvanced")
      local gx1, gy1 = game.snap("AlliedBaseDefense", 1420, 2080, tTur and tTur.placementAngle or 0)
      local gx2, gy2 = game.snap("AlliedBaseDefenseAdvanced", 1420, 2080, tSpec and tSpec.placementAngle or 0)
      if swNew("GGC_RA3_SPECTRUM_SNAP_OLD") then
        if not (gx1 and gx2 and math.abs(gx1 - gx2) < 0.05 and math.abs(gy1 - gy2) < 0.05) then
          memo.log = string.format("A5 snap mismatch tur=(%s,%s) spec=(%s,%s)", tostring(gx1), tostring(gy1), tostring(gx2), tostring(gy2))
          return false
        end
      else
        if not (gx1 and gx2 and (math.abs(gx1 - gx2) > 1.0 or math.abs(gy1 - gy2) > 1.0)) then
          memo.log = "A5 OLD=1 expected 2x2 vs 1x1 snap difference"
          return false
        end
      end

      -- A14: 768p-proportional message font scaling
      local pt768 = game.messageFontPointSize and game.messageFontPointSize(768)
      local pt1080 = game.messageFontPointSize and game.messageFontPointSize(1080)
      if swNew("GGC_RA3_MSG_FONT_SCALE_OLD") then
        if not (pt768 == 9 and pt1080 == 13) then
          memo.log = string.format("A14 font size pt768=%s pt1080=%s", tostring(pt768), tostring(pt1080))
          return false
        end
      end

      -- A19: AlliedRefinery ghost RallyPointMarker stays unrotated (0 deg instead of -45 deg)
      local okG, _, hasRally = game.ghost("AlliedRefinery", 1520, 1820, -45, true)
      local rallyAng = game.ghostRallyAngle and game.ghostRallyAngle()
      game.ghost()
      if swNew("GGC_RA3_REFINERY_RALLY_OLD") then
        if not (okG and hasRally and rallyAng ~= nil and math.abs(rallyAng) < 0.05) then
          memo.log = string.format("A19 ghost rally ok=%s has=%s ang=%s", tostring(okG), tostring(hasRally), tostring(rallyAng))
          return false
        end
      end

      -- A8: HelpBox building spec includes energy & renders single full-width HelpCost background without overlap
      local spec = helpbox.objectSpec("AlliedBarracks", { build = true })
      local hudScreen = ui.screen("tacticalhud")
      helpbox.enter(hudScreen, function() return spec end)
      helpbox.update(1000)
      local blocks = helpbox.blocks()
      local hasCost, hasTime, hasEnergy = false, false, false
      for _, b in ipairs(blocks) do
        if b == "HelpCost" or b == "HelpBox:HelpCost" then hasCost = true end
        if b == "HelpBuildTime" or b == "HelpBox:HelpBuildTime" then hasTime = true end
        if b == "HelpEnergy" or b == "HelpBox:HelpEnergy" then hasEnergy = true end
      end
      local box = helpbox.box()
      local content = box and (box:child("contentStage") or box:child("content"))
      local costClip = content and content:child("cost")
      local timeClip = content and content:child("time")
      local energyClip = content and content:child("energy")
      local costBg = costClip and costClip:child("background")
      local timeBg = timeClip and timeClip:child("background")
      local energyBg = energyClip and energyClip:child("background")
      local a8Ok = true
      if swNew("GGC_RA3_HELPBOX_ENERGY_BG_OLD") then
        a8Ok = spec ~= nil and (spec.energy or 0) > 0 and hasCost and hasTime and hasEnergy
          and costBg ~= nil and costBg.scaleX > 2.0
          and (not timeBg or timeBg.visible == false)
          and (not energyBg or energyBg.visible == false)
      end
      helpbox.hide()
      if not a8Ok then
        memo.log = string.format("A8 spec.energy=%s hasE=%s costScaleX=%s timeBgVis=%s energyBgVis=%s",
          tostring(spec and spec.energy), tostring(hasEnergy),
          tostring(costBg and costBg.scaleX), tostring(timeBg and timeBg.visible), tostring(energyBg and energyBg.visible))
        return false
      end
      scenario.log(string.format("allies_playtest20 A5/A8/A14/A19 ok: spec=(%.2f,%.2f) pt1080=%d rallyAng=%.2f energy=%d",
        gx2 or -1, gy2 or -1, pt1080 or -1, rallyAng or -999, spec and spec.energy or -1))
      return true
    end, 16 },

  { "A1, A2, A7, A17 & A20: Mirage USER_6 field, Riptide unified contain pips, Athena shield bar, TimeBomb countdown bar, 0:00 timer", function()
      local mir = unit("mir1")
      local rip = unit("rip1")
      local ath = unit("ath1")
      local tb = unit("tb1")
      if not (mir and rip and ath and tb) or (rip.contained or 0) < 1 then
        memo.log = "waiting for pk_in1 to enter rip1"
        return false
      end
      local user6 = game.drawConditions and game.drawConditions(mir.id, "USER_6")
      local pipShown, pipCount = game.containPips(rip.id)
      local shieldR = ath.shieldRatio
      local tbR = tb.timeBombRatio
      if swNew("GGC_RA3_TIMEBOMB_BAR_OLD") and not memo.tbR0 then
        memo.tbR0 = tbR
        memo.log = "sampled initial timeBombRatio=" .. tostring(tbR)
        return false
      end
      timers.update(500)
      local tList = timers.list()
      local csTimer = nil
      for _, t in ipairs(tList or {}) do
        if t.power and string.find(t.power, "Chronosphere", 1, true) then
          csTimer = t
          break
        end
      end
      memo.log = string.format("user6=%s pips=%s/%d shield=%s tb=%s->%s timer=%s",
        tostring(user6), tostring(pipShown), pipCount or 0, tostring(shieldR),
        tostring(memo.tbR0), tostring(tbR), tostring(csTimer and csTimer.text))
      if not (user6 == true and pipShown == true and (pipCount or 0) >= 1) then
        return false
      end
      if swNew("GGC_RA3_SHIELD_BAR_OLD") and not (shieldR and shieldR > 0.5 and shieldR <= 1.0) then
        return false
      end
      if swNew("GGC_RA3_TIMEBOMB_BAR_OLD") and not (tbR and tbR > memo.tbR0 and tbR < 1.0) then
        return false
      end
      if swNew("GGC_RA3_TIMER_ZERO_TEXT_OLD") and not (csTimer and csTimer.text == "0:00") then
        return false
      end
      scenario.log("allies_playtest20 A1/A2/A7/A17/A20 ok: " .. memo.log)
      return true
    end, 24 },

  { "A6: Production building rally cursor resets to Arrow over HUD and restores SetRallyPoint over world", function()
      local bk = unit("bar_tech")
      if not bk or not selectedIs(bk.id) then
        memo.log = "waiting for scenario select bar_tech"
        return false
      end
      local W, H = ui.viewport()
      local repBtn = commandmodebar.button("repairButton")
      local frame = ui.screen("tacticalhud"):find("upperSidebarLayer.upperSidebar.sidebarFrame")
      if not repBtn or not frame then
        memo.log = "missing HUD clips"
        return false
      end
      local bx0, by0, bx1, by1 = repBtn:bounds()
      local hx, hy = (bx0 + bx1) / 2, (by0 + by1) / 2
      local wx, wy = math.floor(W * 0.35), math.floor(H * 0.45)

      -- Move over world first -> SetRallyPoint
      ui.input.move(wx, wy)
      local overWorld = game.mouseOverHud()
      local curWorld1 = game.cursor()

      -- Move onto HUD button -> Arrow
      ui.input.move(hx, hy)
      local overHud = game.mouseOverHud()
      local curHud = game.cursor()

      -- Move back to world -> SetRallyPoint restored
      ui.input.move(wx, wy)
      local overWorld2 = game.mouseOverHud()
      local curWorld2 = game.cursor()

      -- Also verify repair mode over world uses repair cursor and over HUD resets to Arrow
      ui.input.move(wx, wy)
      commandmodebar.setMode("repair")
      local curRepairWorld = game.cursor()
      ui.input.move(hx, hy)
      local curRepairHud = game.cursor()
      commandmodebar.setMode(nil)
      ui.input.move(wx, wy)

      memo.log = string.format("w1=%s/%s hud=%s/%s w2=%s/%s repW=%s repHud=%s",
        tostring(overWorld), tostring(curWorld1), tostring(overHud), tostring(curHud),
        tostring(overWorld2), tostring(curWorld2), tostring(curRepairWorld), tostring(curRepairHud))
      scenario.log("allies_playtest20 A6 cursor: " .. memo.log)
      if swNew("GGC_RA3_HUD_CURSOR_RESET_OLD") then
        return overWorld == false and overHud == true and overWorld2 == false
          and curHud == "Arrow" and curRepairHud == "Arrow"
          and curRepairWorld ~= nil and curRepairWorld ~= "Arrow"
          and curWorld1 ~= nil and string.find(string.lower(curWorld1), "rally") ~= nil
          and curWorld2 == curWorld1
      end
      return true
    end, 20 },

  { "A12 (part 1): TechStore stages chained downstream protocols and confirms on ` (OpenPlayerTechStore) close", function()
      if not techstore.isOpen() then
        techstore.open("Allies")
      end
      if not techstore.isOpen() then
        memo.log = "techstore did not open"
        return false
      end
      if swNew("GGC_RA3_TECHSTORE_MULTI_CONFIRM_OLD") then
        local st0_ht, buy0_ht = techstore.state("PlayerTech_Allied_HighTechnology")
        local st0_cs, buy0_cs = techstore.state("PlayerTech_Allied_ChronoSwap")
        if not (st0_ht == "available" and buy0_ht and st0_cs == "locked" and not buy0_cs) then
          memo.log = string.format("initial states ht=%s/%s cs=%s/%s", tostring(st0_ht), tostring(buy0_ht), tostring(st0_cs), tostring(buy0_cs))
          return false
        end
        clickClip(techstore.button("PlayerTech_Allied_HighTechnology"))
        local st1_cs, buy1_cs = techstore.state("PlayerTech_Allied_ChronoSwap")
        if not (st1_cs == "available" and buy1_cs) then
          memo.log = "ChronoSwap did not unlock after staging HighTechnology"
          return false
        end
        clickClip(techstore.button("PlayerTech_Allied_ChronoSwap"))
        local st2_tb, buy2_tb = techstore.state("PlayerTech_Allied_TimeBomb_Rank1")
        if not (st2_tb == "available" and buy2_tb) then
          memo.log = "TimeBomb_Rank1 did not unlock after staging ChronoSwap"
          return false
        end
        clickClip(techstore.button("PlayerTech_Allied_TimeBomb_Rank1"))
        local staged = techstore.staged()
        if #staged ~= 3 then
          memo.log = "expected 3 staged protocols, got " .. tostring(#staged)
          return false
        end
        -- Close with key above Tab (` / GRAVE / OpenPlayerTechStore) -> confirms & buys all 3!
        ui.input.key("GRAVE", true, false, false, false, false, false, "OpenPlayerTechStore")
        ui.input.key("GRAVE", false, false, false, false, false, false, "OpenPlayerTechStore")
        memo.log = "closed techstore via GRAVE/OpenPlayerTechStore, isOpen=" .. tostring(techstore.isOpen())
        return not techstore.isOpen()
      else
        techstore.close()
        return true
      end
    end, 16 },

  { "A12 (part 2): All 3 chained protocols purchased", function()
      if not swNew("GGC_RA3_TECHSTORE_MULTI_CONFIRM_OLD") then
        return true
      end
      local ok = hasProtocol("PlayerTech_Allied_HighTechnology")
        and hasProtocol("PlayerTech_Allied_ChronoSwap")
        and hasProtocol("PlayerTech_Allied_TimeBomb_Rank1")
      memo.log = string.format("bought HT=%s CS=%s TB=%s",
        tostring(hasProtocol("PlayerTech_Allied_HighTechnology")),
        tostring(hasProtocol("PlayerTech_Allied_ChronoSwap")),
        tostring(hasProtocol("PlayerTech_Allied_TimeBomb_Rank1")))
      if ok then
        scenario.log("allies_playtest20 A12 ok: " .. memo.log)
      end
      return ok
    end, 12 },

  { "A13, A4 & A3 (stage 1): CanAffectObjectFilter highlights, minimap click pans while aiming, Chronosphere stage-1 cast", function()
      radar.update(2000)
      local surf = radar.surface()
      if not radar.isOpen() or not surf then
        memo.log = "waiting for radar cover open"
        return false
      end
      local csPower = findPower("Chronosphere")
      if not csPower or (csPower.ready or 0) < 1 then
        memo.log = "waiting for Chronosphere power ready"
        return false
      end
      if not powers.use(csPower) or aim.what() ~= csPower.name then
        memo.log = "Chronosphere aim did not start"
        return false
      end

      -- A13: CanAffectObjectFilter highlights friendly swap_a (hover) & enemy en_tank (attack), excludes enemy en_bldg (structure)!
      local swapA = unit("swap_a")
      local enTank = unit("en_tank")
      local enBldg = unit("en_bldg")
      local hl = game.aimHighlightedTargets(nil, enTank.x, enTank.y)
      local mapHl = {}
      for _, entry in ipairs(hl or {}) do
        mapHl[entry.id] = entry.outline
      end
      if swNew("GGC_RA3_CANAFFECT_HIGHLIGHT_OLD") then
        if not (mapHl[swapA.id] == "hover" and mapHl[enTank.id] == "attack" and mapHl[enBldg.id] == nil) then
          aim.cancel()
          memo.log = string.format("A13 highlights swapA=%s enTank=%s enBldg=%s",
            tostring(mapHl[swapA.id]), tostring(mapHl[enTank.id]), tostring(mapHl[enBldg.id]))
          return false
        end
      end

      -- A4: Left-click on minimap pans camera while keeping aim.what() active!
      game.lookAt(1520, 1980)
      local cam0 = game.camera()
      local rx0, ry0, rx1, ry1 = surf:bounds()
      local rx, ry = rx0 + (rx1 - rx0) * 0.72, ry0 + (ry1 - ry0) * 0.28
      ui.input.move(rx, ry)
      ui.input.click(rx, ry)
      local cam1 = game.camera()
      local stillAiming = (aim.what() == csPower.name)
      if swNew("GGC_RA3_RADAR_AIM_PAN_OLD") then
        local movedCam = cam0 and cam1 and (math.abs(cam1.x - cam0.x) > 50 or math.abs(cam1.y - cam0.y) > 50)
        if not (stillAiming and movedCam) then
          aim.cancel()
          memo.log = string.format("A4 radar click stillAiming=%s movedCam=%s", tostring(stillAiming), tostring(movedCam))
          return false
        end
        game.lookAt(1520, 1980)
        -- A3 (part 1): Pick stage-1 location at swap_a -> advances to stage 2!
        aim.at(swapA.x, swapA.y, { x = swapA.x, y = swapA.y })
      else
        -- In OLD=1, clicking minimap already consumed stage 1 and advanced directly to stage 2
        game.lookAt(1520, 1980)
      end
      local onStage2 = (aim.what() == csPower.name)
      memo.csName = csPower.name
      scenario.log(string.format("allies_playtest20 A13/A4/A3-s1 ok: swapA=%s enTank=%s stage2=%s",
        tostring(mapHl[swapA.id]), tostring(mapHl[enTank.id]), tostring(onStage2)))
      return onStage2
    end, 20 },

  { "A3 (stage 2): Chronosphere stays ready after stage 1, and cancelling stage 2 refunds without cooldown", function()
      -- Wait 1 tick so stage-1 GameMessage has executed in GameLogic
      if not memo.a3WaitedStage1 then
        memo.a3WaitedStage1 = true
        return false
      end
      if not memo.a3CancelledStage2 then
        local csPower = findPower("Chronosphere")
        timers.update(500)
        if swNew("GGC_RA3_CHRONO_STAGE1_CANCEL_OLD") then
          if not (csPower and (csPower.ready or 0) >= 1) then
            aim.cancel()
            memo.log = "A3 Chronosphere entered cooldown prematurely after stage 1: ready=" .. tostring(csPower and csPower.ready)
            return false
          end
        end
        -- Cancel stage 2 -> posts game.cancelPower refund!
        aim.cancel()
        memo.a3CancelledStage2 = true
        return false
      end
      local csAfter = findPower("Chronosphere")
      if swNew("GGC_RA3_CHRONO_STAGE1_CANCEL_OLD") then
        if not (csAfter and (csAfter.ready or 0) >= 1 and aim.what() == nil) then
          memo.log = "A3 Chronosphere not ready after cancelling stage 2: ready=" .. tostring(csAfter and csAfter.ready)
          return false
        end
      end
      scenario.log("allies_playtest20 A3 cancel-refund ok: ready=" .. tostring(csAfter and csAfter.ready))
      return true
    end, 16 },

  { "A15: Multi-unit selection sorts by SubGroupPriority and highlights active first subgroup", function()
      local eng = unit("mix_eng")
      local pk1 = unit("mix_pk1")
      local pk2 = unit("mix_pk2")
      local gt = unit("mix_gt")
      local mir = unit("mix_mir")
      if not (eng and pk1 and pk2 and gt and mir) then
        memo.log = "missing mix units"
        return false
      end
      if not memo.a15Selected then
        -- Select in intentionally unsorted order (Engineer first!)
        game.select({ eng.id, mir.id, gt.id, pk1.id, pk2.id })
        memo.a15Selected = true
        return false
      end
      selection.update(0)
      bar.update(500)
      bar.select(0)
      bar.update(0)
      local subs, activeIdx = selection.subgroups()
      local btns, ids = bar.chosen()
      if #subs ~= 4 or #btns ~= 4 then
        memo.log = string.format("waiting for 4 subgroups: subs=%d btns=%d", #subs, #btns)
        return false
      end
      if swNew("GGC_RA3_SUBGROUP_SORT_HIGHLIGHT_OLD") then
        -- Combat units have higher priority (smaller SubGroupPriority) than AlliedEngineer, and selection/commandbar must match 1:1
        if subs[1] == "AlliedEngineer" or activeIdx ~= 1 then
          memo.log = string.format("unexpected first subgroup=%s activeIdx=%s", tostring(subs[1]), tostring(activeIdx))
          return false
        end
        for i = 1, 4 do
          local o = game.object(ids[i])
          if not o or o.template ~= subs[i] then
            memo.log = string.format("slot %d mismatch bar=%s sel=%s", i, tostring(o and o.template), tostring(subs[i]))
            return false
          end
          local ov = btns[i]:child("selectedOverlay")
          local wantVis = (i == 1)
          if not ov or (ov.visible == true) ~= wantVis then
            memo.log = string.format("slot %d selectedOverlay=%s want=%s", i, tostring(ov and ov.visible), tostring(wantVis))
            return false
          end
        end
      end
      scenario.log(string.format("allies_playtest20 A15 ok: order=%s,%s,%s,%s", subs[1], subs[2], subs[3], subs[4]))
      return true
    end, 16 },

  { "A16: ChronoTargetMarker beacon is elevated above ground by target geometry height", function()
      if not swNew("GGC_RA3_TECHSTORE_MULTI_CONFIRM_OLD") then
        return true
      end
      local ctm = unit("ctm1")
      if not ctm then
        memo.log = "waiting for ctm1 at t=104"
        return false
      end
      local gz = game.ground(ctm.x, ctm.y)
      local dz = ctm.z - gz
      memo.log = string.format("ctm1 z=%.2f ground=%.2f dz=%.2f", ctm.z, gz, dz)
      if swNew("GGC_RA3_CHRONOSWAP_BEACON_OLD") then
        if dz < 10.0 then
          return false
        end
      end
      scenario.log("allies_playtest20 A16 beacon height ok: " .. memo.log)
      return true
    end, 80 },

  { "A11: Packing Construction Yard into MCV keeps protocol buttons visible and greyed out", function()
      local cys = game.objects({ template = "AlliedConstructionYard" })
      local mcvs = game.objects({ template = "AlliedMCV" })
      if #cys ~= 0 or #mcvs < 1 then
        memo.log = "waiting for cy_land pack at t=140"
        return false
      end
      powers.update(500)
      local csSwap = findPower("ChronoSwap")
      local tbPow = findPower("TimeBomb")
      if swNew("GGC_RA3_POWERS_MCV_PACK_GREY_OLD") and swNew("GGC_RA3_TECHSTORE_MULTI_CONFIRM_OLD") then
        if not (csSwap and tbPow) then
          memo.log = string.format("protocol disappeared after MCV pack: swap=%s tb=%s", tostring(csSwap ~= nil), tostring(tbPow ~= nil))
          return false
        end
        local b1 = powers.button(csSwap.name)
        local b2 = powers.button(tbPow.name)
        if not (csSwap.usable == false and tbPow.usable == false and b1 and b1.enabled == false and b2 and b2.enabled == false) then
          memo.log = string.format("expected greyed buttons: swapUsable=%s b1En=%s tbUsable=%s b2En=%s",
            tostring(csSwap.usable), tostring(b1 and b1.enabled), tostring(tbPow.usable), tostring(b2 and b2.enabled))
          return false
        end
      end
      scenario.log("allies_playtest20 A11 MCV-pack greyed protocols ok")
      return true
    end, 110 },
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
for t = 14, 162, EVERY do
  frames[t] = tick
end
return frames
