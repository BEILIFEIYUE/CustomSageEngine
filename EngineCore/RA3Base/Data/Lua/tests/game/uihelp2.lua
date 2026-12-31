-- tests/game/uihelp2.lua -- CustomSageEngine (E225 12-11, the third round's UI-1 "the help box": diag/e225; the playtest 12-09 issues 5,
-- 7, 9, 12, 16, 37, 38): the help box (hud/helpbox.lua) as the scenario tools/ra3/scenarios/ui_help2.txt sets it up (without
-- graphics; the window 1280 x 720; the mouse moved by ui.input.move as the player's would):
--   the production tab (selected: disabled) -> a panel box: CommandHelpTitle, CommandHelpDescription, NAME:ProductionStructureTab,
--   its hot key "(<key>)" (Q7), its top right at the bar's tabHelpSite; the support tab (enabled) the same;
--   the war factory's grey button (it needs a refinery) -> UnitTitle, HelpPrerequisites, ... (Q12) by the mouse alone (RA3Apt's
--   hoverDisabled, UI6-16);
--   an upgrade already had (the scenario gives it) -> UnitTitle, HelpAcquireHint (green, TOOLTIP:AlreadyPurchaseHeading), no cost (Q9);
--   the Peacekeeper's ability -> CommandHelpTitle at Toggle, the band 0xC15D00, the kind's line UNITABILITYCATEGORY:Toggle, the
--   ability's hot key (Q16-1); the attack dog's -> Instant, 0x0C8A18 (Q16-2);
--   the portrait -> the box by its bottom right at portraitHelpSite (Q5);
--   the sell button, the protocol store's button -> panel boxes (NAME:SellMode, NAME:OpenPlayerTechStore; the store's at the
--   experience panel's helpSite, bottom left);
--   with points to spend: the store button flashing (flashyThingy at "_on"), its arrows going round (38);
--   the store open: its own box (helpbox.dialog), a protocol's box at its row's helpSite (top left, Q37); closed: the HUD's again.
-- With CSE_RA3_APT_HOVER_DISABLED_OLD=1 (o: tests/game/uihelp2old.lua sets UIHELP2_OLD) a disabled thing gets no mouse, as before:
-- the steps on disabled things expect no box from the mouse, then hand the hover to the box (helpbox.enter) and check its blocks.

local ui = require("ui")
local helpbox = require("hud.helpbox")
local bar = require("hud.commandbar")
local selection = require("hud.selection")
local experience = require("hud.experience")
local techstore = require("hud.techstore")
local commandmodebar = require("hud.commandmodebar")

local HEADLESS = game.launch and game.launch().headless
local OLD = rawget(_G, "UIHELP2_OLD") == true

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
  if not obj or not obj.alive then
    return false
  end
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

-- the block object of the box (its n-th: helpbox's "b<n>")
local function blockObject(n)
  local box = helpbox.box()
  local content = box and box:child("contentStage")
  return content and content:child("b" .. n)
end

local function atDepth(obj, depth)
  for _, c in ipairs(obj and obj:children() or {}) do
    if c.depth == depth then
      return c
    end
  end
  return nil
end

-- a step on a disabled thing: the mouse onto it; new: its box; old: none after `wait` ticks, then the hover handed to the box
local function disabledHover(key, obj, provider, wait)
  local slot = "hover_" .. key
  if not memo[slot] then
    memo[slot] = { since = 0 }
    helpbox.hide()   -- (the last step's box: old, a disabled thing handed over gets no leave)
    onTo(obj)
  end
  local m = memo[slot]
  m.since = m.since + 1
  if OLD and not m.handed then
    if helpbox.shown() ~= nil then
      memo.log = "old: a box from the mouse on a disabled thing"
      return false
    end
    if m.since < (wait or 10) then
      return false
    end
    m.handed = true
    scenario.log("ui_help2 (old): no box from the mouse on " .. key .. " (as before); the hover handed to the box")
    helpbox.enter(obj, provider)
  end
  return true
end

local function boxBottomRightAt(anchor)
  local box = helpbox.box()
  local x0, y0, x1, y1
  if box then
    x0, y0, x1, y1 = box:bounds()
  end
  scenario.log(string.format("ui_help2: the box %s %s .. %s %s, the anchor %s %s (%s %s)", tostring(x0), tostring(y0), tostring(x1),
    tostring(y1), tostring(anchor and anchor.x), tostring(anchor and anchor.y), tostring(anchor and anchor.horz),
    tostring(anchor and anchor.vert)))
  return x1 ~= nil and anchor ~= nil and math.abs(x1 - anchor.x) <= 3 and math.abs(y1 - anchor.y) <= 3
end

local steps = {
  { "the interface shown (1280 x 720 without graphics), the help box in its layer", function()
      if HEADLESS then
        ui.viewport(1280, 720)   -- (with graphics: the window's own, e.g. the pictures' 1920 x 1080)
      end
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      return helpbox.box() ~= nil and bar.tab(1) ~= nil
    end, 600 },
  { "the production tab (selected, disabled): its panel box with its hot key (Q7)", function()
      local tab = bar.tab(1)
      if not disabledHover("tab1", tab, function() return bar.tabHelp(1) end) then
        return false
      end
      if not shownIs("command", { "CommandHelpTitle", "CommandHelpDescription" }) then
        return false
      end
      local spec = helpbox.shown()
      scenario.log(string.format("ui_help2: tab 1: %s / %s, hot key %s, anchor %s %s", tostring(spec.title), tostring(spec.description),
        tostring(spec.hotKey), tostring(spec.anchor and spec.anchor.horz), tostring(spec.anchor and spec.anchor.vert)))
      return spec.title == ui.string("NAME:ProductionStructureTab") and spec.hotKey ~= nil and spec.hotKey:match("^%(.+%)$") ~= nil
             and spec.anchor ~= nil and spec.anchor.horz == "right" and spec.anchor.vert == "top"
    end, 120 },
  { "the support tab (enabled): its panel box", function()
      if not memo.tab2 then
        off()
        memo.tab2 = onTo(bar.tab(2))
      end
      local spec = helpbox.shown()
      memo.log = "shown " .. tostring(spec and spec.title)
      return spec ~= nil and spec.title == ui.string("NAME:SupportStructureTab")
    end, 90 },
  { "the war factory's grey button (it needs a refinery): what it needs (Q12)", function()
      if not memo.page1 then
        off()
        memo.page1 = bar.select(1)
      end
      local b = bar.button("AlliedWarFactory")
      if not b then
        memo.log = "no war factory button"
        return false
      end
      if not memo.wfDisabled then
        memo.wfDisabled = true
        scenario.log("ui_help2: the war factory's button enabled " .. tostring(b.enabled) .. ", hoverDisabled " .. tostring(b.hoverDisabled))
      end
      if not disabledHover("wf", b, function() return bar.help("AlliedWarFactory") end) then
        return false
      end
      return shownIs("object", { "UnitTitle", "HelpPrerequisites", "HelpUnitTypeDescription", "UnitDescription" })
    end, 120 },
  { "an upgrade already had: 'already purchased' in green, no cost (Q9)", function()
      local b, cmd = bar.findButton(function(c)
        return c.kind == "upgrade" and c.why == "already had"
      end)
      if not b then
        memo.log = "no upgrade already had on the page"
        return false
      end
      if not memo.upg then
        off()
        memo.upg, memo.upgName = true, cmd.name
      end
      if not disabledHover("upg", b, function() return bar.help(memo.upgName) end) then
        return false
      end
      if not shownIs("object", { "UnitTitle", "HelpAcquireHint", "UnitDescription" }) and
         not shownIs("object", { "UnitTitle", "HelpAcquireHint", "HelpUnitTypeDescription", "UnitDescription" }) then
        return false
      end
      local spec = helpbox.shown()
      local hint = blockObject(2)
      local field = hint and hint:find("text.field")
      scenario.log(string.format("ui_help2: %s: %s, acquired %s, colour %s, cost %s", tostring(memo.upgName), tostring(spec.acquiredText),
        tostring(spec.acquired), tostring(field and field.textColor), tostring(spec.cost)))
      return spec.acquired == true and spec.cost == nil and spec.acquiredText == ui.string("TOOLTIP:AlreadyPurchaseHeading")
    end, 600 },
  { "the Peacekeeper's ability: Toggle, its band 0xC15D00, its kind's line, its hot key (Q16-1)", function()
      local a = selection.ability()
      local button = selection.abilityButton()
      if not a or not button or not a.toggle then
        memo.log = "ability " .. tostring(a and a.type) .. " toggle " .. tostring(a and a.toggle)
        return false
      end
      if not memo.pk then
        off()
        memo.pk = onTo(button)
      end
      if not shownIs("command", { "CommandHelpTitle", "HelpUnitTypeDescription", "CommandHelpDescription" }) and
         not shownIs("command", { "CommandHelpTitle", "CommandHelpDescription" }) then
        return false
      end
      local spec = helpbox.shown()
      local band = blockObject(1) and blockObject(1):child("background")
      local last = blockObject(#helpbox.blocks())
      local line = last and atDepth(last, 3)
      local lineField = line and line:child("field")
      scenario.log(string.format("ui_help2: Peacekeeper: %s, kind %s, band %s, line %s, hot key %s", tostring(spec.title),
        tostring(spec.category), tostring(band and band.color), tostring(lineField and lineField.text), tostring(spec.hotKey)))
      return spec.category == "Toggle" and band ~= nil and band.color == 0xC15D00 and lineField ~= nil and
             lineField.text == ui.string("UNITABILITYCATEGORY:Toggle") and spec.hotKey ~= nil and
             spec.hotKey == helpbox.hotKeyText("UnitAbilityButtonSlot1")
    end, 900 },
  { "the attack dog's ability: Instant, its band 0x0C8A18 (Q16-2)", function()
      local a = selection.ability()
      local button = selection.abilityButton()
      if not a or not button or a.toggle or a.target then
        memo.log = "ability " .. tostring(a and a.type)
        return false
      end
      if not memo.dog then
        off()
        memo.dog = onTo(button)
      end
      local spec = helpbox.shown()
      local band = blockObject(1) and blockObject(1):child("background")
      memo.log = "kind " .. tostring(spec and spec.category) .. " band " .. tostring(band and band.color)
      return spec ~= nil and spec.category == "Instant" and band ~= nil and band.color == 0x0C8A18
    end, 900 },
  { "the portrait: the box by its bottom right at portraitHelpSite (Q5)", function()
      local hud = ui.screen("tacticalhud")
      local portrait = hud and hud:find("main.lowerSidebar.selectionDetails.portrait")
      if not portrait then
        memo.log = "no portrait"
        return false
      end
      if not memo.portrait then
        off()
        memo.portrait = onTo(portrait)
      end
      if not shownIs("object", { "UnitTitle", "HelpUnitTypeDescription", "UnitDescription" }) then
        return false
      end
      local spec = helpbox.shown()
      return spec.anchor ~= nil and spec.anchor.horz == "right" and spec.anchor.vert == "bottom" and boxBottomRightAt(spec.anchor)
    end, 120 },
  { "the sell button: its panel box with its hot key", function()
      local b = commandmodebar.button("sellButton")
      if not b then
        memo.log = "no sell button"
        return false
      end
      if not memo.sell then
        off()
        memo.sell = onTo(b)
      end
      local spec = helpbox.shown()
      memo.log = "shown " .. tostring(spec and spec.title) .. " " .. tostring(spec and spec.hotKey)
      return spec ~= nil and spec.title == ui.string("NAME:SellMode") and spec.hotKey ~= nil
    end, 90 },
  { "points to spend: the store button flashing, its arrows going round (38)", function()
      local store = experience.storeButton()
      local flash = store and store:child("flashyThingy")
      local stage = store and store.parent
      local ugly = stage and stage:child("ugly")
      -- ("_on" is its frame 6; it plays round 6 .. 26: its label is read only on that frame; the arrows: seen at any time, tick())
      memo.log = "flash frame " .. tostring(flash and flash.frame) .. " playing " .. tostring(flash and flash.playing) ..
                 " arrows " .. tostring(ugly and ugly.visible) .. " seen " .. tostring(memo.sawArrows)
      return flash ~= nil and (flash.frame or 0) >= 6 and flash.playing == true and memo.sawArrows == true
    end, 900 },
  { "the protocol store's button: its panel box at the experience panel's helpSite (bottom left)", function()
      local store = experience.storeButton()
      if not store then
        memo.log = "no store button"
        return false
      end
      if not memo.storeButton then
        off()
        memo.storeButton = onTo(store)
      end
      local spec = helpbox.shown()
      memo.log = "shown " .. tostring(spec and spec.title)
      return spec ~= nil and spec.title == ui.string("NAME:OpenPlayerTechStore") and spec.anchor ~= nil and
             spec.anchor.horz == "left" and spec.anchor.vert == "bottom"
    end, 90 },
  { "the store open: its own box; a protocol's box at its row's helpSite (Q37)", function()
      if not memo.storeOpen then
        off()
        memo.storeOpen = techstore.open("Allies")
        memo.storeTicks = 0
      end
      if not techstore.isOpen() or not helpbox.dialog() then
        memo.log = "open " .. tostring(techstore.isOpen()) .. " dialog " .. tostring(helpbox.dialog())
        return false
      end
      -- (its dialog is hidden for its first frames, then fades in: the mouse moved once it is there)
      memo.storeTicks = memo.storeTicks + 1
      if memo.storeTicks < 10 then
        return false
      end
      local rows = game.protocolStore("Allies")
      local name = rows[1] and rows[1][3]
      local b = name and techstore.button(name)
      if not b then
        memo.log = "no protocol button"
        return false
      end
      if not memo.protocol then
        memo.protocol = onTo(b)
      end
      if not shownIs("command", { "CommandHelpTitle", "HelpUnitTypeDescription", "CommandHelpDescription" }) and
         not shownIs("command", { "CommandHelpTitle", "CommandHelpDescription" }) then
        return false
      end
      local spec = helpbox.shown()
      scenario.log(string.format("ui_help2: the store: %s, kind %s, anchor %s %s", tostring(spec.title), tostring(spec.category),
        tostring(spec.anchor and spec.anchor.horz), tostring(spec.anchor and spec.anchor.vert)))
      return spec.category == "None" and spec.anchor ~= nil and spec.anchor.horz == "left" and spec.anchor.vert == "top"
    end, 300 },
  { "the store closed: the HUD's box again; the mouse off: none", function()
      if not memo.storeClosed then
        off()
        techstore.close()
        memo.storeClosed = true
      end
      return not techstore.isOpen() and not helpbox.dialog() and helpbox.box() ~= nil and helpbox.shown() == nil
    end, 60 },
}

local current, since = 1, 0
local EVERY = 3

local function tick(t)
  if HEADLESS then
    ui.update(EVERY * 1000 / 15)
  end
  -- (38) the store button's arrows seen at any time (they start by themselves in a game and when the button starts flashing)
  local store = experience.storeButton()
  local ugly = store and store.parent and store.parent:child("ugly")
  if ugly and ugly.visible then
    memo.sawArrows = true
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
    if not HEADLESS and game.snapshot then
      game.snapshot(string.format("help2_%02d", current))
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
for t = 30, 4470, EVERY do
  frames[t] = tick
end
return frames
