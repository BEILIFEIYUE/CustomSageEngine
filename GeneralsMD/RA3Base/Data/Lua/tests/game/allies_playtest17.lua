-- tests/game/allies_playtest17.lua -- Allied Playtest-17 UI, placement, footprint, stop, pips/icons, and min-range cursor verification.
-- Driven by tools/ra3/scenarios/allies_playtest17_parity.txt in both d (new retail) and o (*_OLD=1) modes.

local ui = require("ui")
local aim = require("hud.aim")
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

local function isInvalidCursor(c)
  return c == "GenericInvalid" or c == "RA3_Invalid" or c == "RA3Invalid"
end

local function selectedIs(id)
  local sel = game.selection and game.selection()
  return sel and #sel == 1 and sel[1] == id
end

local function clickButton(obj)
  if not obj or not obj.alive then
    return false
  end
  local x0, y0, x1, y1 = obj:bounds()
  local x, y = (x0 + x1) / 2, (y0 + y1) / 2
  ui.input.move(x, y)
  local h = ui.hover()
  while h and h.id ~= obj.id do
    h = h.parent
  end
  if not h then
    return false
  end
  ui.input.click(x, y)
  return true
end

local steps = {
  { "TacticalHUD active and commandbar initialized", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      return ui.screen("tacticalhud") ~= nil
    end, 30 },

  { "Issue #1: 1-click BuildTime=0 AlliedWallPiece enters placement mode immediately (vs 2 clicks in o mode)", function()
      local cy = unit("cy_land")
      if not cy or not selectedIs(cy.id) then
        memo.log = "waiting for scenario select cy_land"
        return false
      end
      bar.update(0)
      bar.select(2) -- SideBarOtherStructurePage
      bar.update(0)
      local btn = bar.button("AlliedWallPiece")
      if not btn or not btn.enabled then
        memo.log = "waiting for AlliedWallPiece button enabled"
        return false
      end
      if not clickButton(btn) then
        memo.log = "waiting for AlliedWallPiece button hoverable"
        return false
      end
      local p = bar.placing()
      memo.log = string.format("after 1 click: placing=%s wall=%s", tostring(p and p.name), tostring(p and p.wall))
      scenario.log("allies_playtest17 #1: " .. memo.log)
      if swNew("GGC_RA3_INSTANT_BUILD_PLACE_OLD") then
        local ok = (p ~= nil and p.name == "AlliedWallPiece")
        if swNew("GGC_RA3_WALL_BUILDER_CONNECT_OLD") then
          ok = ok and (p.wall == nil)
        end
        bar.cancelPlacing()
        game.cancelBuild(cy.id, "AlliedWallPiece")
        return ok
      else
        local ok = (p == nil)
        game.cancelBuild(cy.id, "AlliedWallPiece")
        return ok
      end
    end, 40 },

  { "Issue #2: 1x1 AlliedBaseDefense & AlliedWallPiece snap to single cell centers", function()
      local tTur = game.template("AlliedBaseDefense")
      local tWall = game.template("AlliedWallPiece")
      local gx1, gy1 = game.snap("AlliedBaseDefense", 1420, 2080, tTur and tTur.placementAngle or 0)
      local gx2, gy2 = game.snap("AlliedWallPiece", 1420, 2080, tWall and tWall.placementAngle or 0)
      memo.log = string.format("tur=(%.2f,%.2f) wall=(%.2f,%.2f)", gx1 or -1, gy1 or -1, gx2 or -1, gy2 or -1)
      scenario.log("allies_playtest17 #2 snap: " .. memo.log)
      if swNew("GGC_RA3_FOOTPRINT_EXIT_GRID_OLD") then
        return gx1 ~= nil and gx2 ~= nil and math.abs(gx1 - gx2) < 0.05 and math.abs(gy1 - gy2) < 0.05
      else
        return gx1 ~= nil and gx2 ~= nil
      end
    end, 30 },

  { "Issue #3, #5, #6 & #12: AlliedBaseDefense stances + range ring & infantry UnitTypeIcon", function()
      local tur = unit("tur1")
      local tn = unit("tn_bldg")
      local pk = unit("pk_w1")
      if not tur or not tn or not pk or not selectedIs(tur.id) then
        memo.log = "waiting for scenario select tur1"
        return false
      end
      selection.update(0)
      local oTur = game.object(tur.id)
      local oTn = game.object(tn.id)
      local oPk = game.object(pk.id)
      local st = oTur and oTur.stances
      local circles = game.rangeCircles and game.rangeCircles() or {}
      memo.log = string.format("tur stances HP=%s HF=%s G=%s A=%s circles=%d tnIcon=%s pkIcon=%s",
        tostring(st and st.HOLD_POSITION), tostring(st and st.HOLD_FIRE),
        tostring(st and st.GUARD), tostring(st and st.AGGRESSIVE),
        #circles, tostring(oTn and oTn.unitTypeIconImage), tostring(oPk and oPk.unitTypeIconImage))
      scenario.log("allies_playtest17 #3/#5/#6/#12: " .. memo.log)
      if swNew("GGC_RA3_DEFENSE_STOP_CLEAR_OLD") then
        if not (st and st.HOLD_POSITION == true and st.HOLD_FIRE == true and not st.GUARD and not st.AGGRESSIVE) then
          return false
        end
      end
      if swNew("GGC_RA3_OVERLAY_PIPS_TYPEICON_OLD") then
        if not (oTn and oTn.unitTypeIconImage and oTn.unitTypeIconImage ~= "") then
          return false
        end
        if not (oPk and oPk.unitTypeIconImage and oPk.unitTypeIconImage ~= "") then
          return false
        end
      end
      return true
    end, 40 },

  { "Issue #8: Aircraft Carrier EMP missile ground min-range 200 cursor is GenericInvalid & blocks close ground clicks", function()
      local car = unit("carrier1")
      local esh = unit("enemy_ship")
      if not car or not esh or not selectedIs(car.id) then
        memo.log = "waiting for scenario select carrier1"
        return false
      end
      selection.update(0)
      local abs = game.abilities(car.id)
      local emp = nil
      for _, a in ipairs(abs or {}) do
        if a.power and string.find(a.power, "EMPCruiseMissle") then
          emp = a
          break
        end
      end
      if not emp or (emp.ready or 0) < 1 then
        memo.log = "waiting for EMP missile ready"
        return false
      end
      selection.key("F", true, false, false, false, "UnitAbilityButtonSlot1")
      selection.key("F", false, false, false, false, "UnitAbilityButtonSlot1")
      if not aim.what() then
        memo.log = "aim did not start"
        return false
      end
      local nearX, nearY = car.x + 100, car.y
      local farX, farY = car.x + 340, car.y
      local curNearGround = game.aimPointer(nil, nearX, nearY)
      local curFarGround = game.aimPointer(nil, farX, farY)
      local curNearUnit = game.aimPointer(esh.id, esh.x, esh.y)
      local locNearOk = game.powerLocationValid and game.powerLocationValid(car.id, emp.power, nearX, nearY)
      local locFarOk = game.powerLocationValid and game.powerLocationValid(car.id, emp.power, farX, farY)
      memo.log = string.format("nearG=%s farG=%s nearU=%s locNear=%s locFar=%s",
        tostring(curNearGround), tostring(curFarGround), tostring(curNearUnit), tostring(locNearOk), tostring(locFarOk))
      scenario.log("allies_playtest17 #8 EMP cursor: " .. memo.log)
      if swNew("GGC_RA3_SP_MIN_RANGE_CURSOR_OLD") then
        aim.at(nearX, nearY, { x = nearX, y = nearY })
        local stillAiming = (aim.what() == emp.power)
        aim.cancel()
        return isInvalidCursor(curNearGround)
          and (curFarGround ~= nil and not isInvalidCursor(curFarGround))
          and (curNearUnit ~= nil and not isInvalidCursor(curNearUnit))
          and locNearOk == false and locFarOk == true and stillAiming
      else
        aim.cancel()
        return curNearGround ~= nil and not isInvalidCursor(curNearGround)
      end
    end, 40 },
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
for t = 12, 130, EVERY do
  frames[t] = tick
end
return frames
