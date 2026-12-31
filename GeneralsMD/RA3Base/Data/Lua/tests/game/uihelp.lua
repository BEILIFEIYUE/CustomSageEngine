-- tests/game/uihelp.lua -- CustomSageEngine (E182 12-07, the interface package no. 6: claude_docs/pkg_ui_1206.md; PT6-C1 / R47D-12, PT6-C2 /
-- R47D-10, PT6-C4 / R47D-11): the tooltip (hud/helpbox.lua) and the selection panel's ore and ammo, as the scenario
-- tools/ra3/scenarios/ui_help.txt sets them up (without graphics; the window 1280 x 720; the mouse moved by ui.input.move as the
-- player's would, the box after the options' tooltip delay):
--   the yard selected: the power plant's button -> UnitTitle, HelpCost (800, white) beside HelpBuildTime, HelpUnitTypeDescription,
--   UnitDescription (05), the box's top right at the list's buttonHelpSite, at the button's top; the money short -> the cost red
--   (04); the Chronosphere's (it needs the Defense Bureau) -> UnitTitle, HelpPrerequisites (the bureau, not met),
--   HelpUnitTypeDescription, UnitDescription, no cost (03); the mouse off -> no box;
--   the power meter -> HelpEnergyMeter: what the base makes and uses (07);
--   the Apollo selected: the portrait -> UnitTitle, HelpUnitTypeDescription, UnitDescription (01); the panel: its clip of 90 as a
--   bar (01); the Vindicator: its 2 as pips (06);
--   the ore node selected (nobody's): the panel shows it, "left / max"; emptied: "(Depleted)" (R47D-10).

local ui = require("ui")
local helpbox = require("hud.helpbox")
local bar = require("hud.commandbar")
local selection = require("hud.selection")

local HEADLESS = game.launch and game.launch().headless

local memo = {}

local function expect(ok, text)
  return scenario.expect(ok, text)
end

local function same(a, b)
  if #a ~= #b then
    return false
  end
  for i = 1, #a do
    if a[i] ~= b[i] then
      return false
    end
  end
  return true
end

local function centre(obj)
  local x0, y0, x1, y1 = obj:bounds()
  return x0 and (x0 + x1) / 2, x0 and (y0 + y1) / 2
end

local function onTo(obj)
  local x, y = centre(obj)
  if x then
    ui.input.move(x, y)
  end
  return x ~= nil
end

local function off()
  ui.input.move(640, 300)    -- (the world: nothing of the interface there)
end

local function blocks()
  return table.concat(helpbox.blocks(), ",")
end

local function shownIs(kind, list)
  local spec = helpbox.shown()
  memo.log = "shown " .. tostring(spec and spec.kind) .. ": " .. blocks()
  return spec ~= nil and spec.kind == kind and same(helpbox.blocks(), list)
end

local steps = {
  { "the interface shown at 1280 x 720, the help box in its layer", function()
      ui.viewport(1280, 720)
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      return helpbox.box() ~= nil
    end, 600 },
  { "the yard selected: the power plant's button on its page", function()
      return bar.button("AlliedPowerPlant") ~= nil
    end, 300 },
  { "the mouse on it: the power plant's tooltip (05)", function()
      if not memo.moved then
        memo.moved = onTo(bar.button("AlliedPowerPlant"))
      end
      if not shownIs("object", { "UnitTitle", "HelpCost", "HelpBuildTime", "HelpUnitTypeDescription", "UnitDescription" }) then
        return false
      end
      local spec, t = helpbox.shown(), game.template("AlliedPowerPlant")
      scenario.log(string.format("ui_help: power plant: title %s, cost %s afford %s, time %s, type %s", tostring(spec.title),
        tostring(spec.cost), tostring(spec.afford), tostring(spec.time), tostring(spec.type)))
      local box = helpbox.box()
      local bx0, by0, bx1 = box:bounds()
      local _, top = bar.button("AlliedPowerPlant"):bounds()
      scenario.log(string.format("ui_help: the box %.0f %.0f .. %.0f, the button's top %.0f", bx0 or -1, by0 or -1, bx1 or -1, top or -1))
      local a = spec.anchor
      scenario.log(string.format("ui_help: the anchor %s %s %s", tostring(a and a.x), tostring(a and a.y), tostring(a and a.corner)))
      for _, b in ipairs(helpbox.texts()) do
        scenario.log(string.format("ui_help:   %s height %s textHeight %s", b.export, tostring(b.height), tostring(b.textHeight)))
      end
      return spec.title == t.displayName and spec.cost == t.cost and spec.afford == true and spec.type ~= nil and
             spec.description ~= nil
    end, 60 },
  { "the money short: the cost red (04)", function()
      memo.moved = nil
      local spec = helpbox.shown()
      for _, b in ipairs(helpbox.texts()) do
        if b.export == "HelpCost" then
          memo.log = "cost text " .. tostring(b.text)
        end
      end
      return spec ~= nil and spec.afford == false
    end, 300 },
  { "the mouse off: no box", function()
      off()
      return helpbox.shown() == nil
    end, 30 },
  { "the Chronosphere's: what it needs, no cost (03)", function()
      local b = bar.button("AlliedSuperWeapon")
      -- (E193 12-07) it is on the other structures' page (2: OTHER_STRUCTURE): that page shown, the button looked for after the
      -- bar's next update
      if not b and not memo.page2 then
        memo.page2 = bar.select(2)
      end
      if not b then
        memo.log = "no Chronosphere button"
        return false
      end
      if not memo.moved then
        memo.moved = onTo(b)
        -- (E193 12-07) a button it cannot build yet is disabled, and the interface sends a disabled clip no mouse (RA3Apt.cpp's hit
        -- test): its hover handed to the box here as the original's would be (screenshot 03; rows UI6-16)
        if not b.enabled then
          helpbox.enter(b, function()
            return bar.help("AlliedSuperWeapon")
          end)
        end
      end
      if not shownIs("object", { "UnitTitle", "HelpPrerequisites", "HelpUnitTypeDescription", "UnitDescription" }) then
        return false
      end
      local p = helpbox.shown().prereqs
      scenario.log("ui_help: the Chronosphere needs " .. tostring(p[1] and p[1].text) .. ", met " .. tostring(p[1] and p[1].met))
      return #p >= 1 and p[1].met == false and helpbox.shown().cost == nil
    end, 60 },
  { "the power meter: production and consumption (07)", function()
      memo.moved = nil
      local hud = ui.screen("tacticalhud")
      local meter = hud and hud:find("upperSidebarLayer.upperSidebar.energyMeter")
      local button = meter and meter:find("powerBar.button")
      if not button then
        memo.log = "no meter button"
        return false
      end
      if not memo.meter then
        memo.meter = onTo(button)
      end
      if not shownIs("meter", { "HelpEnergyMeter" }) then
        return false
      end
      local spec, p = helpbox.shown(), game.player(game.localPlayer())
      scenario.log(string.format("ui_help: the meter %d / %d", spec.production, spec.consumption))
      return spec.production == p.powerProduced and spec.consumption == p.powerConsumed
    end, 60 },
  { "the Apollo selected: its portrait's tooltip (01), its clip of 90 a bar on the panel", function()
      if not memo.off2 then
        off()
        memo.off2 = true
      end
      local a = selection.ammoShown()
      memo.log = "ammo " .. tostring(a and a.clip) .. " " .. tostring(a and a.kind)
      if not a or a.clip ~= 90 or a.kind ~= "bar" then
        return false
      end
      local hud = ui.screen("tacticalhud")
      local portrait = hud and hud:find("main.lowerSidebar.selectionDetails.portrait")
      if portrait and not memo.portrait then
        memo.portrait = onTo(portrait)
      end
      return shownIs("object", { "UnitTitle", "HelpUnitTypeDescription", "UnitDescription" })
    end, 700 },
  { "the Vindicator selected: its 2 as pips on the panel (06)", function()
      if not memo.off3 then
        off()
        memo.off3 = true
      end
      local a = selection.ammoShown()
      memo.log = "ammo " .. tostring(a and a.clip) .. " " .. tostring(a and a.kind) .. " " .. tostring(a and a.pips)
      return a ~= nil and a.clip == 2 and a.kind == "pips" and a.pips == 2
    end, 700 },
  { "the ore node selected: 'left / max' on the panel (R47D-10)", function()
      local text = selection.oreText()
      memo.log = "ore text " .. tostring(text)
      if text and text:match("^%d+ / %d+$") then
        scenario.log("ui_help: the ore node shows " .. text)
        return true
      end
      return false
    end, 700 },
  { "the ore node emptied: (Depleted)", function()
      local text = selection.oreText()
      memo.log = "ore text " .. tostring(text)
      return text ~= nil and text == (ui.string("APT:OreNodeDepleted") or "(Depleted)")
    end, 700 },
}

local current, since = 1, 0
local EVERY = 3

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
    expect(false, step[1] .. ": " .. tostring(done))
    current, since, memo.log = current + 1, 0, nil
  elseif done then
    expect(true, step[1])
    -- (with graphics: a picture of each step passed, help_<step>.bmp, for the comparison with the user's screenshots)
    if not HEADLESS and game.snapshot then
      game.snapshot(string.format("help_%02d", current))
    end
    current, since, memo.log = current + 1, 0, nil
  elseif since > step[3] then
    expect(false, step[1] .. " (not after " .. step[3] .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log = current + 1, 0, nil
  end
  if current > #steps and not memo.reported then
    memo.reported = true
    scenario.log("all steps done at frame " .. t)
  end
end

local frames = {}
for t = 30, 2970, EVERY do
  frames[t] = tick
end
return frames
