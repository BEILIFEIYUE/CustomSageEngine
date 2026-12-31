-- tests/game/playtest6.lua -- Playtest-6 retail parity (the miner's ore at the refinery, the power meter's tooltip, the help box's
-- text heights) across d (retail) and o (*_OLD=1) modes. Driven by tools/ra3/scenarios/playtest6_parity.txt.

local ui = require("ui")
local helpbox = require("hud.helpbox")

local HEADLESS = game.launch and game.launch().headless
local memo = {}

local function swNew(name)
  return not game.ruleSwitch or game.ruleSwitch(name)
end

local function centre(obj)
  local x0, y0, x1, y1 = obj:bounds()
  return x0 and (x0 + x1) / 2, x0 and (y0 + y1) / 2
end

local function findMiner()
  local ref = scenario.unit("ar")
  local r = ref and game.object(ref)
  if not r then
    return nil
  end
  for _, id in ipairs(game.objects { template = "AlliedMiner", owner = game.localPlayer(), x = r.x, y = r.y, radius = 400 }) do
    return id
  end
  return nil
end

local steps = {
  { "TacticalHUD shown at 1920 x 1080 with its help box", function()
      ui.viewport(1920, 1080)
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      return helpbox.box() ~= nil
    end, 60 },

  { "Issue #6: a text block's height is its field's textHeight (movie units), not divided by the window's scale again", function()
      local k = math.min(1920 / 1365, 1080 / 768)
      local h = helpbox.blockHeight(40, k)
      memo.log = string.format("k=%.4f height(40)=%s typography=%s", k, tostring(h), tostring(helpbox.typographyOn()))
      scenario.log("playtest6 #6: " .. memo.log)
      if swNew("CSE_RA3_HELPBOX_HEIGHT_LEADING_OLD") then
        return h == 40 and helpbox.typographyOn() == true
      end
      return h == math.ceil(40 / k) and helpbox.typographyOn() == false
    end, 10 },

  { "Issue #5: the power meter's numbers right of the labels' colons (HelpEnergyMeter laid out by its texts' widths)", function()
      local hud = ui.screen("tacticalhud")
      local meter = hud and hud:find("upperSidebarLayer.upperSidebar.energyMeter")
      local button = meter and meter:find("powerBar.button")
      if not button then
        memo.log = "no meter button"
        return false
      end
      if not memo.entered then
        memo.entered = true
        helpbox.enter(button, helpbox.meterSpec)
      end
      local spec = helpbox.shown()
      if not spec or spec.kind ~= "meter" then
        memo.log = "no meter box"
        return false
      end
      local box = helpbox.box()
      local label = box:find("contentStage.meter.productionLabelField")
      local label2 = box:find("contentStage.meter.consumptionLabelField")
      local value = box:find("contentStage.meter.productionValueField")
      local back = box:find("contentStage.meter.background")
      if not (label and label2 and value) then
        memo.log = "no meter fields"
        return false
      end
      -- the text's right edges (align 1): a label's x + 96, a number's x + 45
      local labelRight, valueRight = label.x + 96, value.x + 45
      local bx0, _, bx1 = box:bounds()
      memo.log = string.format("labelX=%.1f label2X=%.1f valueX=%.1f labelRight=%.1f valueRight=%.1f gap=%.1f back=%s",
        label.x, label2.x, value.x, labelRight, valueRight, valueRight - labelRight, tostring(back and back.visible))
      scenario.log("playtest6 #5: " .. memo.log)
      helpbox.hide()
      if swNew("CSE_RA3_HELPBOX_METER_LAYOUT_OLD") then
        return label.x == label2.x and valueRight - labelRight >= 6 + 7 and (back == nil or back.visible == false)
      end
      return value.x == 57 and label.x == 4
    end, 30 },

  { "Issue #1: the miner's ore drawn by its load (MONEY_STORED_AMOUNT_1..4 together) and gone at the refinery's DockAction (DOCKING_ACTIVE)", function()
      local miner = findMiner()
      if not miner then
        memo.log = "waiting for the refinery's miner"
        return false
      end
      local dock, a1, a2, a3, a4, carrying = game.drawConditions(miner, "DOCKING_ACTIVE", "MONEY_STORED_AMOUNT_1",
        "MONEY_STORED_AMOUNT_2", "MONEY_STORED_AMOUNT_3", "MONEY_STORED_AMOUNT_4", "CARRYING")
      if a1 and a2 then
        memo.cumulative = true
      end
      if a4 and a1 then
        memo.full = true
      end
      if carrying then
        memo.carrying = true
      end
      if dock then
        memo.dock = true
        if a1 then
          memo.oreAtDock = true
        end
      end
      local f = game.frame()
      memo.log = string.format("f=%d cumulative=%s full=%s carrying=%s dock=%s", f, tostring(memo.cumulative),
        tostring(memo.full), tostring(memo.carrying), tostring(memo.dock))
      if f < 430 then
        return false
      end
      scenario.log("playtest6 #1: " .. memo.log)
      if swNew("CSE_RA3_MINER_DOCK_ORE_DRAW_OLD") then
        return memo.cumulative == true and memo.full == true and memo.carrying == true and memo.dock == true
      end
      -- (=1: no DOCKING_ACTIVE of the miner's own; with CSE_RA3_QUEUEDOCK_BONES_OLD=1 too, Generals' DockUpdate sets it, as at HEAD)
      return memo.cumulative ~= true and (memo.dock ~= true or not swNew("CSE_RA3_QUEUEDOCK_BONES_OLD"))
    end, 440 },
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
for t = 10, 470, EVERY do
  frames[t] = tick
end
return frames
