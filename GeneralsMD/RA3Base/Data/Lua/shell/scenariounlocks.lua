-- shell/scenariounlocks.lua -- CustomSageEngine: Uprising Commander's Challenge Tech Tree / Armament Unlocks
-- (fes_m_scenarioUnlocks), controller of "fes_m_scenariounlocks".
--
-- Screen structure & behaviour (matching fes_m_scenarioUnlocks):
--   - ScreenTitleBarSymbol ($APT:SCENARIO_UNLOCKS_HEADER)
--   - 3 Faction Flag Tabs ("factionRadioButtonController"):
--       "sovietFlagRadioButton" -> shows "sovietSelectionFrame" (26 units)
--       "alliedFlagRadioButton" -> shows "alliedSelectionFrame" (26 units)
--       "japanFlagRadioButton"  -> shows "japanSelectionFrame"  (23 units)
--   - 33 Unit Grid Slots ("unitRadioButton0" .. "unitRadioButton32" under "unitRadioButtonController"):
--       Populated with chosen faction's UnlockableUnits ("contentClip.renderImage"), full color if unlocked,
--       dimmed if still locked; excess slots hidden.
--   - Unit detail readout:
--       "tfUnitName"                  ($APT:UNLOCKED_UNIT_NAME)
--       "tfScenarioUnlockType"        ($APT:UNLOCKED_UNIT_TYPE)
--       "tfScenarioUnlockFrom"        ($APT:UNLOCKED_UNIT_SCENARIO)
--       "tfUnlockableUnitDescription" (multiline unit description)
--   - Two modes:
--       * "default"    : hides "newUnitPrompt" & "newUnitHighlight", "btnExit" labeled $BACK -> returns to caller
--       * "new_unlock" : animates "newUnitPrompt" & "newUnitHighlight" on newly unlocked unit, "btnExit" labeled
--                        $CONTINUE -> proceeds to "scenariocomplete" (on milestone) or "scenariomap"
--
-- For scripts (tests): scenariounlocks.state(), scenariounlocks.ui(), scenariounlocks.selectFaction(side),
-- scenariounlocks.selectSlot(index), scenariounlocks.exit().

local ui = require("ui")
local button = require("cafe.button")
local radio = require("cafe.radio")

local scenariounlocks = {}

local FACTION_TABS = {
  { side = "Soviet", holder = "sovietFlagRadioButton", frame = "sovietSelectionFrame" },
  { side = "Allies", holder = "alliedFlagRadioButton", frame = "alliedSelectionFrame" },
  { side = "Japan", holder = "japanFlagRadioButton", frame = "japanSelectionFrame" },
}

local MAX_SLOTS = 33

local s = nil

local function fetchText(key)
  local clean = tostring(key or ""):gsub("^%$", "")
  return ui.string(clean) or ui.string("APT:" .. clean) or clean
end

local function normalizeSide(raw)
  local low = tostring(raw or ""):lower()
  if low:find("allies", 1, true) or low:find("allied", 1, true) then
    return "Allies"
  elseif low:find("japan", 1, true) or low:find("empire", 1, true) or low:find("rising", 1, true) then
    return "Japan"
  end
  return "Soviet"
end

local function updateUnitDetails(slotIdx)
  if not s then
    return false
  end
  local list = s.unitsBySide[s.faction] or {}
  if #list == 0 then
    return false
  end
  local idx = math.max(1, math.min(tonumber(slotIdx) or 1, #list))
  s.selectedSlot = idx
  local u = list[idx]
  s.selectedUnit = u

  if s.unitGroup and s.slotRadios[idx] and s.unitGroup:checked() ~= s.slotRadios[idx] then
    s.unitGroup:check(s.slotRadios[idx])
  end

  local isUnlocked = (s.unlockedSet[u.objectName] == true)
  local tfName = s.screen:child("tfUnitName")
  local tfType = s.screen:child("tfScenarioUnlockType")
  local tfFrom = s.screen:child("tfScenarioUnlockFrom")
  local tfDesc = s.screen:child("tfUnlockableUnitDescription")

  if tfName and tfName.kind == "text" then
    tfName.text = tostring(u.title or u.objectName) .. "&Outline"
  end
  if tfType and tfType.kind == "text" then
    local tStr = (u.typeDescription and u.typeDescription ~= "" and u.typeDescription) or fetchText("APT:SCENARIO_NONE")
    tfType.text = tStr .. "&Outline"
  end
  if tfFrom and tfFrom.kind == "text" then
    local fromStr = fetchText("APT:SCENARIO_NONE")
    if u.unlockedByTitle and u.unlockedByTitle ~= "" then
      fromStr = u.unlockedByTitle
    end
    tfFrom.text = fromStr .. "&Outline"
  end
  if tfDesc and tfDesc.kind == "text" then
    local dStr = (u.description and u.description ~= "" and u.description) or ""
    if not isUnlocked and u.unlockedByTitle and u.unlockedByTitle ~= "" and dStr == "" then
      dStr = u.unlockedByTitle
    end
    tfDesc.text = dStr .. "&Outline"
  end
  return true
end

local function applyFaction(side, preferredUnitObject)
  if not s then
    return false
  end
  local wanted = normalizeSide(side)
  local tabIdx = 1
  for i, f in ipairs(FACTION_TABS) do
    if f.side == wanted then
      tabIdx = i
      break
    end
  end
  s.faction = FACTION_TABS[tabIdx].side

  if s.factionGroup and s.factionRadios[tabIdx] and s.factionGroup:checked() ~= s.factionRadios[tabIdx] then
    s.factionGroup:check(s.factionRadios[tabIdx])
  end
  for i, f in ipairs(FACTION_TABS) do
    local frm = s.selectionFrames[i]
    if frm and frm.alive then
      frm.visible = (i == tabIdx)
    end
  end

  local list = s.unitsBySide[s.faction] or {}
  local targetSlot = 1
  for slot = 1, MAX_SLOTS do
    local holder = s.slotHolders[slot]
    local rb = s.slotRadios[slot]
    local u = list[slot]
    if holder and holder.alive then
      if u then
        holder.visible = true
        if rb then
          rb:enable(true)
          local ri = rb.content and rb.content:child("renderImage")
          if ri then
            ri.imageFits = true
            ri.image = (u.image ~= "" and u.image) or nil
            local isUnlocked = (s.unlockedSet[u.objectName] == true)
            ri.color = isUnlocked and 0xFFFFFF or 0x4A4A4A
            ri.alpha = isUnlocked and 1.0 or 0.62
          end
        end
        if preferredUnitObject and u.objectName == preferredUnitObject then
          targetSlot = slot
        end
      else
        holder.visible = false
      end
    end
  end

  if s.newUnitHighlight and s.newUnitHighlight.alive then
    if s.mode == "new_unlock" and s.faction == s.newUnlockFaction and s.newUnlockUnit then
      local hiHolder = s.slotHolders[targetSlot]
      local u = list[targetSlot]
      if hiHolder and u and u.objectName == s.newUnlockUnit then
        s.newUnitHighlight.x, s.newUnitHighlight.y = hiHolder.x, hiHolder.y
        s.newUnitHighlight.visible = true
        local hri = s.newUnitHighlight:child("renderImage")
        if hri then
          hri.imageFits = true
          hri.image = (u.image ~= "" and u.image) or nil
        end
        s.newUnitHighlight:gotoAndPlay("_animate")
      else
        s.newUnitHighlight.visible = false
      end
    else
      s.newUnitHighlight.visible = false
    end
  end

  updateUnitDetails(targetSlot)
  return true
end

function scenariounlocks.selectFaction(side)
  if s and s.promptVisible and s.newUnitPrompt and s.newUnitPrompt.alive then
    s.promptVisible = false
    s.newUnitPrompt.visible = false
  end
  return applyFaction(side)
end

function scenariounlocks.selectSlot(index)
  if s and s.promptVisible and s.newUnitPrompt and s.newUnitPrompt.alive then
    s.promptVisible = false
    s.newUnitPrompt.visible = false
  end
  return updateUnitDetails(index)
end

function scenariounlocks.exit()
  if not s then
    return false
  end
  if s.promptVisible and s.newUnitPrompt and s.newUnitPrompt.alive then
    s.promptVisible = false
    s.newUnitPrompt.visible = false
  end
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  if s.mode == "new_unlock" then
    local pg = (s.progress and s.progress.lastPostGame) or {}
    if (pg.justCompletedAll or pg.justCompletedMainline) and shell.has("scenariocomplete") then
      return shell.go("scenariocomplete", {
        allComplete = pg.justCompletedAll == true,
      })
    end
    return shell.go("scenariomap", {
      scenario = s.returnScenario,
    })
  end
  return shell.go(s.from or "scenariomap", {
    scenario = s.returnScenario,
  })
end

function scenariounlocks.onShow(screen, args)
  args = args or {}
  local shell = require("shell.shell")
  shell.title(screen)

  local guard = screen:child("screenInputGuard")
  if guard then
    guard.visible = false
    guard.enabled = false
  end

  local catalog = (game.scenarioCatalog and game.scenarioCatalog()) or { units = {} }
  local progress = (game.scenarioState and game.scenarioState()) or { unlockedUnits = {} }
  local unlockedSet = {}
  for _, name in ipairs(progress.unlockedUnits or {}) do
    unlockedSet[name] = true
  end

  local unitsBySide = { Soviet = {}, Allies = {}, Japan = {} }
  for _, u in ipairs(catalog.units or {}) do
    local side = normalizeSide(u.faction)
    unitsBySide[side][#unitsBySide[side] + 1] = u
  end

  local mode = (args.mode == "new_unlock") and "new_unlock" or "default"
  local initSide = normalizeSide(args.faction or progress.preferredFaction or "Soviet")

  s = {
    screen = screen,
    mode = mode,
    from = args.from or "scenariomap",
    returnScenario = args.scenario or progress.selectedUiName,
    newUnlockFaction = args.faction and normalizeSide(args.faction) or initSide,
    newUnlockUnit = args.unit or nil,
    catalog = catalog,
    progress = progress,
    unlockedSet = unlockedSet,
    unitsBySide = unitsBySide,
    faction = initSide,
    selectedSlot = 1,
    selectedUnit = nil,
    promptVisible = false,
    factionRadios = {},
    selectionFrames = {},
    slotHolders = {},
    slotRadios = {},
    newUnitPrompt = screen:child("newUnitPrompt"),
    newUnitHighlight = screen:child("newUnitHighlight"),
  }

  s.factionGroup = radio.group(function(_, picked)
    for i, r in ipairs(s.factionRadios) do
      if r == picked then
        scenariounlocks.selectFaction(FACTION_TABS[i].side)
        break
      end
    end
  end)
  for i, f in ipairs(FACTION_TABS) do
    s.selectionFrames[i] = screen:child(f.frame)
    local holder = screen:child(f.holder)
    if holder then
      s.factionRadios[i] = s.factionGroup:add(holder)
    end
  end

  s.unitGroup = radio.group(function(_, picked)
    for slot = 1, MAX_SLOTS do
      if s.slotRadios[slot] == picked then
        scenariounlocks.selectSlot(slot)
        break
      end
    end
  end)
  for slot = 1, MAX_SLOTS do
    local holder = screen:child("unitRadioButton" .. tostring(slot - 1))
    s.slotHolders[slot] = holder
    if holder then
      s.slotRadios[slot] = s.unitGroup:add(holder)
    end
  end

  if s.newUnitPrompt then
    if mode == "new_unlock" then
      s.promptVisible = true
      s.newUnitPrompt.visible = true
      s.newUnitPrompt:gotoAndPlay("_animate")
      ui.sound("GuiScenarioUnlockMessageWipe")
    else
      s.newUnitPrompt.visible = false
    end
  end
  if s.newUnitHighlight and mode ~= "new_unlock" then
    s.newUnitHighlight.visible = false
  end

  local exitLabel = (mode == "new_unlock") and "$CONTINUE" or "$BACK"
  s.exitBtn = button.make(screen:child("btnExit"), exitLabel, scenariounlocks.exit)

  applyFaction(initSide, s.newUnlockUnit)
  game.music("ChallengeMapTrack")
end

function scenariounlocks.onKey(screen, key, down, repeated)
  if key == "ESC" or key == "ENTER" or key == "NUMPADENTER" then
    if down and not repeated then
      if s and s.promptVisible and s.newUnitPrompt and s.newUnitPrompt.alive then
        s.promptVisible = false
        s.newUnitPrompt.visible = false
        return true
      end
      ui.sound("Gui_GlobalShell_BackButton")
      scenariounlocks.exit()
    end
    return true
  end
  return false
end

function scenariounlocks.onHide(screen)
  s = nil
end

function scenariounlocks.state()
  local list = s and s.unitsBySide[s.faction] or {}
  local unlockedInFaction = 0
  if s then
    for _, u in ipairs(list) do
      if s.unlockedSet[u.objectName] then
        unlockedInFaction = unlockedInFaction + 1
      end
    end
  end
  return s and {
    mode = s.mode,
    faction = s.faction,
    unitCount = #list,
    unlockedInFaction = unlockedInFaction,
    totalUnlocked = #(s.progress.unlockedUnits or {}),
    selectedSlot = s.selectedSlot,
    selectedUnitObject = s.selectedUnit and s.selectedUnit.objectName or nil,
    selectedUnitTitle = s.selectedUnit and s.selectedUnit.title or nil,
    selectedUnitUnlocked = s.selectedUnit and (s.unlockedSet[s.selectedUnit.objectName] == true) or false,
    promptVisible = s.promptVisible,
  }
end

function scenariounlocks.ui()
  return s and {
    screen = s.screen,
    factionRadios = s.factionRadios,
    slotRadios = s.slotRadios,
    newUnitPrompt = s.newUnitPrompt,
    newUnitHighlight = s.newUnitHighlight,
    exitBtn = s.exitBtn,
  }
end

return scenariounlocks
