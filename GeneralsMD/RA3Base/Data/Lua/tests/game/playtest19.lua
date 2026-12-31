-- tests/game/playtest19.lua -- Playtest-19 UI, input, multi-selection refinement, placement RMB drag, letterbox, and tech helpbox verification.
-- Driven by tools/ra3/scenarios/playtest19_parity.txt in both d (new retail) and o (*_OLD=1) modes.

local ui = require("ui")
local bar = require("hud.commandbar")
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

local function centerOf(obj)
  if not obj or not obj.alive then
    return nil
  end
  local x0, y0, x1, y1 = obj:bounds()
  if not x0 then
    return nil
  end
  return (x0 + x1) / 2, (y0 + y1) / 2
end

local function buttonText(b)
  local number = b and b:child("numberText")
  if not number or not number.visible then
    return nil
  end
  for _, c in ipairs(number:children()) do
    if c.kind == "text" then
      return c.text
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
    end, 20 },

  { "Issue #19: game.tutorial() exports letterbox presentation state outside tutorial", function()
      local tut = game.tutorial and game.tutorial()
      memo.log = string.format("active=%s letterbox=%s fadeAlpha=%s",
        tostring(tut and tut.active), tostring(tut and tut.letterbox), tostring(tut and tut.fadeAlpha))
      scenario.log("playtest19 #19: " .. memo.log)
      if swNew("CSE_RA3_UI_INPUT_CAM_LETTERBOX_OLD") then
        return tut ~= nil and tut.active == false and tut.letterbox == false and type(tut.fadeAlpha) == "number"
      else
        return tut ~= nil and tut.active == false and tut.letterbox == nil
      end
    end, 20 },

  { "Issue #21: Multi-unit selection auto-selects Page 0 grouped by unit type with count badges, RMB remove & LMB refine", function()
      local pk1, pk2, ship = unit("pk_veh"), unit("pk_inf"), unit("nav_ship")
      if not (pk1 and pk2 and ship) then
        memo.log = "waiting for units"
        return false
      end
      game.select({ pk1.id, pk2.id, ship.id }, true)
      bar.update(0)
      local btns, ids, counts = bar.chosen()
      local t1, t2 = buttonText(btns[1]), buttonText(btns[2])
      memo.log = string.format("tab=%s chosen=%d c1=%s(%s) c2=%s(%s)",
        tostring(bar.selected()), #btns, tostring(counts and counts[1]), tostring(t1), tostring(counts and counts[2]), tostring(t2))
      scenario.log("playtest19 #21: " .. memo.log)
      if not swNew("CSE_RA3_UI_SEL_CURSOR_OVERLAY_OLD") then
        local ok = (#game.selection() == 3 and #btns == 0)
        game.select({}, true)
        bar.update(0)
        return ok
      end
      if bar.selected() ~= 0 or #btns ~= 2 then
        game.select({}, true)
        bar.update(0)
        return false
      end
      local shipIdx = (counts[1] == 1 and counts[2] == 2) and 1 or ((counts[1] == 2 and counts[2] == 1) and 2 or nil)
      local pkIdx = shipIdx == 1 and 2 or 1
      if not shipIdx or buttonText(btns[shipIdx]) ~= "1" or buttonText(btns[pkIdx]) ~= "2" then
        game.select({}, true)
        bar.update(0)
        return false
      end
      local bx, by = centerOf(btns[shipIdx])
      if not bx then
        return false
      end
      -- Right-click Hydrofoil category (1x) -> removes it immediately in client UI + posts selection group
      ui.input.move(bx, by)
      ui.input.rightClick(bx, by)
      bar.update(0)
      local selAfterRmb = game.selection()
      -- Re-select all 3, then left-click Hydrofoil category -> refines selection to 1x Hydrofoil
      game.select({ pk1.id, pk2.id, ship.id }, true)
      bar.update(0)
      btns = bar.chosen()
      bx, by = centerOf(btns[shipIdx])
      if not bx then
        return false
      end
      ui.input.move(bx, by)
      ui.input.click(bx, by)
      bar.update(0)
      local selAfterLmb = game.selection()
      game.select({}, true)
      bar.update(0)
      memo.log = string.format("afterRmb=%d afterLmb=%d(%s)", #selAfterRmb, #selAfterLmb, tostring(selAfterLmb[1]))
      scenario.log("playtest19 #21 click: " .. memo.log)
      return #selAfterRmb == 2 and #selAfterLmb == 1 and selAfterLmb[1] == ship.id
    end, 20 },

  { "Issue #18: RMB drag during building placement preserves preview while short RMB click cancels", function()
      local cy = unit("cy_rot")
      if not cy then
        memo.log = "waiting for cy_rot"
        return false
      end
      bar.update(0)
      bar.place(cy.id, "AlliedPowerPlant")
      if not bar.placing() then
        memo.log = "bar.place did not start"
        return false
      end
      ui.input.move(500, 300)
      ui.input.rightPress(500, 300)
      ui.input.move(580, 340)
      ui.input.rightRelease(580, 340)
      local afterDrag = bar.placing() ~= nil
      local afterShortClick = nil
      if afterDrag then
        ui.input.rightPress(580, 340)
        ui.input.rightRelease(580, 340)
        afterShortClick = bar.placing() ~= nil
      end
      bar.cancelPlacing()
      memo.log = string.format("afterDrag=%s afterShortClick=%s", tostring(afterDrag), tostring(afterShortClick))
      scenario.log("playtest19 #18: " .. memo.log)
      if swNew("CSE_RA3_UI_INPUT_CAM_LETTERBOX_OLD") then
        return afterDrag == true and afterShortClick == false
      else
        return afterDrag == false
      end
    end, 20 },

  { "User-#1: helpbox.objectSpec checks producer OBJECT tech clearance upgrades for locked Allied units", function()
      local wfFar, wfCorner = unit("wf_far"), unit("wf_corner")
      if not (wfFar and wfCorner) then
        memo.log = "waiting for war factories"
        return false
      end
      local specLocked = helpbox.objectSpec("AlliedAntiStructureVehicle", { build = true, producer = wfFar.id })
      memo.log = string.format("lockedPrereqs=%s lockedCost=%s",
        tostring(specLocked and specLocked.prereqs and #specLocked.prereqs),
        tostring(specLocked and specLocked.cost))
      scenario.log("playtest19 User-#1: " .. memo.log)
      if swNew("CSE_RA3_TECH_ROTATED_RANGE_LINES_OLD") then
        return specLocked ~= nil and specLocked.prereqs ~= nil and #specLocked.prereqs >= 1
          and specLocked.prereqs[1].met == false
      else
        return specLocked ~= nil and specLocked.prereqs == nil
      end
    end, 20 },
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
for t = 40, 140, EVERY do
  frames[t] = tick
end
return frames
