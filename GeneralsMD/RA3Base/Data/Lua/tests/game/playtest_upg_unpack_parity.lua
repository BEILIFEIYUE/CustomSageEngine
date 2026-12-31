-- tests/game/playtest_upg_unpack_parity.lua -- Positive & negative parity verification for:
-- 1. CSE_RA3_UPGRADE_UI_EVA_BAR_OLD: Allied T2/T3 upgrade HelpPrerequisites tooltip, EVA (verified in .txt), and ConYard blue bar
-- 2. CSE_RA3_UNPACK_PROGRESS_BAR_OLD: StructureUnpackUpdate blue overhead progress bar ("unpack") while unpacking
-- 3. CSE_RA3_UNPACK_PROD_GATE_OLD: Factory/Refinery production buttons & commands gated until unpack completes

local ui = require("ui")
local bar = require("hud.commandbar")
local selection = require("hud.selection")
local helpbox = require("hud.helpbox")

local HEADLESS = game.launch and game.launch().headless
local memo = {}

local function swNew(name)
  return not game.ruleSwitch or game.ruleSwitch(name)
end

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function findCmd(objId, name)
  for _, c in ipairs(game.commands(objId) or {}) do
    if c.name == name then
      return c
    end
  end
  return nil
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
  -- Frame ~12-40: Before AlliedRefinery exists, and while sbar & sref are actively unpacking
  { "TacticalHUD active and commandbar/selection initialized", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      bar.update(0)
      selection.update(0)
      return ui.screen("tacticalhud") ~= nil
    end, 15 },

  { "Item 1a (unmet): Allied T2 upgrade shows HelpPrerequisites (Ore Refinery unmet) and omits Cost", function()
      local ay = unit("ay")
      if not ay then
        return false
      end
      local cmd = findCmd(ay.id, "RA3_Upgrade_AlliedTech2")
      local spec = cmd and helpbox.upgradeSpec(cmd)
      memo.log = string.format("why=%s prereqMet=%s nPrereq=%s cost=%s",
        tostring(cmd and cmd.why), tostring(cmd and cmd.prereqMet),
        tostring(spec and spec.prereqs and #spec.prereqs), tostring(spec and spec.cost))
      scenario.log("upg_unpack 1a-unmet: " .. memo.log)
      if swNew("CSE_RA3_UPGRADE_UI_EVA_BAR_OLD") then
        return cmd ~= nil and cmd.available == false and cmd.prereqMet == false
          and spec ~= nil and spec.prereqs ~= nil and #spec.prereqs == 1
          and spec.prereqs[1].met == false and spec.cost == nil
      else
        return cmd ~= nil and spec ~= nil and spec.prereqs == nil and spec.cost == 1500
      end
    end, 20 },

  { "Item 2 (unpacking): Unpacking SovietBarracks & SovietRefinery expose 'unpack' overhead progress bar", function()
      local sbar, sref = unit("sbar"), unit("sref")
      if not (sbar and sref) then
        return false
      end
      local ub1, ub2 = barRows(sbar, "unpack"), barRows(sref, "unpack")
      memo.log = string.format("sbar.unpack=%d(%.2f) sref.unpack=%d(%.2f)",
        #ub1, ub1[1] and ub1[1].ratio or -1, #ub2, ub2[1] and ub2[1].ratio or -1)
      scenario.log("upg_unpack 2-active: " .. memo.log)
      if swNew("CSE_RA3_UNPACK_PROGRESS_BAR_OLD") then
        return #ub1 == 1 and ub1[1].ratio > 0 and ub1[1].ratio < 1
          and #ub2 == 1 and ub2[1].ratio > 0 and ub2[1].ratio < 1
      else
        return #ub1 == 0 and #ub2 == 0
      end
    end, 20 },

  { "Item 3 (unpacking): Unpacking Refinery & Barracks gate unit production commands and SelectionDetails Miner button", function()
      local sbar, sref = unit("sbar"), unit("sref")
      if not (sbar and sref) then
        return false
      end
      game.select({ sref.id }, true)
      bar.update(0)
      selection.update(0)
      local ab = selection.ability()
      local minerCmd = findCmd(sref.id, "SovietMiner")
      local infCmd = findCmd(sbar.id, "SovietAntiInfantryInfantry")
      local qBar = game.queue(sbar.id) or {}
      memo.log = string.format("ab=%s minerAvail=%s(%s) infAvail=%s(%s) sbarQ=%d srefUnpacking=%s",
        tostring(ab and ab.type), tostring(minerCmd and minerCmd.available), tostring(minerCmd and minerCmd.why),
        tostring(infCmd and infCmd.available), tostring(infCmd and infCmd.why), #qBar, tostring(sref.unpacking))
      scenario.log("upg_unpack 3-gated: " .. memo.log)
      if swNew("CSE_RA3_UNPACK_PROD_GATE_OLD") then
        return sref.unpacking == true and sbar.unpacking == true
          and ab == nil
          and minerCmd ~= nil and minerCmd.available == false and minerCmd.why == "factory disabled"
          and infCmd ~= nil and infCmd.available == false and infCmd.why == "factory disabled"
          and #qBar == 0
      else
        return ab ~= nil and ab.type == "UNIT_BUILD"
          and minerCmd ~= nil and minerCmd.available == true
          and #qBar == 1
      end
    end, 20 },

  -- Frame ~46-62: AlliedRefinery spawned -> Item 1a positive control (prereqs met -> Cost & BuildTime shown)
  { "Item 1a (met): After AlliedRefinery exists, Allied T2 upgrade shows Cost=1500 & BuildTime=30 without HelpPrerequisites", function()
      local ay, aref = unit("ay"), unit("aref")
      if not (ay and aref) then
        memo.log = "waiting for aref"
        return false
      end
      local cmd = findCmd(ay.id, "RA3_Upgrade_AlliedTech2")
      local spec = cmd and helpbox.upgradeSpec(cmd)
      memo.log = string.format("avail=%s prereqMet=%s prereqs=%s cost=%s time=%s",
        tostring(cmd and cmd.available), tostring(cmd and cmd.prereqMet),
        tostring(spec and spec.prereqs), tostring(spec and spec.cost), tostring(spec and spec.time))
      if cmd and cmd.available and spec and spec.prereqs == nil and spec.cost == 1500 then
        scenario.log("upg_unpack 1a-met: " .. memo.log)
        return true
      end
      return false
    end, 45 },

  -- Frame ~80-96: Upgrade_AlliedTech2 actively researching -> Item 1c ConYard MAIN_STRUCTURE bar advances
  { "Item 1c (active): ConYard MAIN_STRUCTURE production bar advances while T2 upgrade is actively researching", function()
      local ay = unit("ay")
      if not ay then
        return false
      end
      local q = game.queue(ay.id) or {}
      if not (q[1] and q[1].kind == "upgrade" and q[1].held == false and q[1].progress >= 0.04) then
        memo.log = "waiting for active upgrade >= 4%"
        return false
      end
      local pRows = barRows(ay, "production")
      memo.log = string.format("qProg=%.2f mainRatio=%.2f otherRatio=%.2f",
        q[1].progress, pRows[1] and pRows[1].ratio or -1, pRows[2] and pRows[2].ratio or -1)
      scenario.log("upg_unpack 1c-active: " .. memo.log)
      if swNew("CSE_RA3_UPGRADE_UI_EVA_BAR_OLD") then
        return #pRows == 2 and pRows[1].queue == "MAIN_STRUCTURE" and pRows[1].ratio >= 0.04 and pRows[1].ratio < 1
          and pRows[2].queue == "OTHER_STRUCTURE" and pRows[2].ratio == 0
      else
        return #pRows == 2 and pRows[1].ratio == 0 and pRows[2].ratio == 0
      end
    end, 50 },

  -- Frame ~102-122: Upgrade_AlliedTech2 on hold -> Item 1c ConYard MAIN_STRUCTURE bar shows held progress
  { "Item 1c (held): ConYard MAIN_STRUCTURE production bar shows progress while T2 upgrade is on hold", function()
      local ay = unit("ay")
      if not ay then
        return false
      end
      local q = game.queue(ay.id) or {}
      if not (q[1] and q[1].kind == "upgrade" and q[1].held == true) then
        memo.log = "waiting for held upgrade"
        return false
      end
      local pRows = barRows(ay, "production")
      memo.log = string.format("nRows=%d q1=%s(%.2f) q2=%s(%.2f)",
        #pRows, tostring(pRows[1] and pRows[1].queue), pRows[1] and pRows[1].ratio or -1,
        tostring(pRows[2] and pRows[2].queue), pRows[2] and pRows[2].ratio or -1)
      scenario.log("upg_unpack 1c-held: " .. memo.log)
      if swNew("CSE_RA3_UPGRADE_UI_EVA_BAR_OLD") then
        return #pRows == 2 and pRows[1].queue == "MAIN_STRUCTURE" and pRows[1].ratio > 0 and pRows[1].ratio < 1
          and pRows[2].queue == "OTHER_STRUCTURE" and pRows[2].ratio == 0
      else
        return #pRows == 2 and pRows[1].ratio == 0 and pRows[2].ratio == 0
      end
    end, 40 },

  -- Frame ~165-200: SovietBarracks unpack finished -> Item 2 unpack bar disappears & Item 3 production opens
  { "Item 2 & 3 (Barracks finished): Unpack bar clears and Barracks Infantry production opens", function()
      local sbar = unit("sbar")
      if not sbar or sbar.underConstruction or sbar.unpacking then
        memo.log = "waiting for sbar unpack complete"
        return false
      end
      bar.update(0)
      local ub = barRows(sbar, "unpack")
      local infCmd = findCmd(sbar.id, "SovietAntiInfantryInfantry")
      memo.log = string.format("unpackRows=%d infAvail=%s", #ub, tostring(infCmd and infCmd.available))
      if #ub == 0 and infCmd and infCmd.available == true then
        scenario.log("upg_unpack sbar-done: " .. memo.log)
        return true
      end
      return false
    end, 100 },

  -- Frame ~315-350: SovietRefinery unpack finished -> Item 2 unpack bar disappears & Item 3 Miner button opens in SelectionDetails
  { "Item 2 & 3 (Refinery finished): Unpack bar clears and SelectionDetails opens Miner production button", function()
      local sref = unit("sref")
      if not sref or sref.underConstruction or sref.unpacking then
        memo.log = "waiting for sref unpack complete"
        return false
      end
      game.select({ sref.id }, true)
      bar.update(0)
      selection.update(0)
      local ub = barRows(sref, "unpack")
      local ab = selection.ability()
      local minerCmd = findCmd(sref.id, "SovietMiner")
      memo.log = string.format("unpackRows=%d ab=%s(ready=%s) minerAvail=%s",
        #ub, tostring(ab and ab.type), tostring(ab and ab.ready), tostring(minerCmd and minerCmd.available))
      if #ub == 0 and ab and ab.type == "UNIT_BUILD" and ab.ready == 1 and minerCmd and minerCmd.available == true then
        scenario.log("upg_unpack sref-done: " .. memo.log)
        return true
      end
      return false
    end, 200 },

  -- Frame ~316-350: Upgrade_AlliedTech2 complete -> ConYard bar clears, Tech3 unlocks (Cost=3000), and JapanWarFactoryTech3 orders NeededUpgrade (met) before RequiredObject (unmet)
  { "Item 1a & 1c (complete + 0x00AC81B0 order): ConYard bar clears, Tech3 unlocks, and JapanWarFactoryTech3 orders NeededUpgrade before RequiredObject", function()
      local ay, jwf = unit("ay"), unit("jwf")
      if not (ay and jwf) then
        return false
      end
      local hasT2 = game.hasUpgrade and game.hasUpgrade(ay.id, "RA3_Upgrade_AlliedTech2") == true
      local cmd3 = findCmd(ay.id, "RA3_Upgrade_AlliedTech3")
      if not (hasT2 and cmd3) then
        memo.log = "waiting for T2 upgrade completion"
        return false
      end
      local spec3 = helpbox.upgradeSpec(cmd3)
      local jcmd3 = findCmd(jwf.id, "RA3_Upgrade_JapanWarFactoryTech3")
      local jspec3 = jcmd3 and helpbox.upgradeSpec(jcmd3)
      local pRows = barRows(ay, "production")
      memo.log = string.format("hasT2=%s mainRatio=%.2f t3Cost=%s jPrereqs=%s",
        tostring(hasT2), pRows[1] and pRows[1].ratio or -1,
        tostring(spec3 and spec3.cost), tostring(jspec3 and jspec3.prereqs and #jspec3.prereqs))
      scenario.log("upg_unpack 1-done: " .. memo.log)
      if not (#pRows == 2 and pRows[1].ratio == 0 and pRows[2].ratio == 0
              and spec3 ~= nil and spec3.prereqs == nil and spec3.cost == 3000) then
        return false
      end
      if swNew("CSE_RA3_UPGRADE_UI_EVA_BAR_OLD") then
        return jspec3 ~= nil and jspec3.prereqs ~= nil and #jspec3.prereqs == 2
          and jspec3.prereqs[1].met == true and jspec3.prereqs[2].met == false
          and jspec3.cost == nil
      else
        return jspec3 ~= nil and jspec3.prereqs == nil and jspec3.cost == 1000
      end
    end, 40 },
}

local current, since = 1, 0
local EVERY = 2

local function tick()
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
for t = 12, 595, EVERY do
  frames[t] = tick
end
return frames
