-- shell/scenariopostgame.lua -- CustomSageEngine: Uprising Commander's Challenge Post-Game Results
-- (fes_m_scenarioPostGame), controller of "fes_m_scenariopostgame".
--
-- Screen structure & behaviour (matching fes_m_scenarioPostGame):
--   - ScreenTitleBarSymbol ($APT:SCENARIO_POST_GAME_HEADER)
--   - "mapNameTF" & "mapNameShadowTF": completed challenge localized title
--   - 7 animated result rows ("statItem0" .. "statItem6"):
--       0: $APT:SCENARIO_COMPLETION_TIME
--       1: $APT:SCENARIO_PAR_TIME
--       2: $APT:SCENARIO_TIME_BONUS
--       3: $APT:SCENARIO_DIFFICULTY_BONUS
--       4: $APT:SCENARIO_EFFICIENCY
--       5: $APT:SCENARIO_TOTAL_BONUS
--       6: $APT:SCENARIO_EMERGENCY_FUND_TOTAL
--   - "btnContinue" ($CONTINUE): proceeds to "scenariounlocks" (mode = "new_unlock") when a new tech unit was
--     unlocked, else "scenariocomplete" (when mainline / 100% milestone reached), else "scenariomap".
--
-- For scripts (tests): scenariopostgame.state(), scenariopostgame.ui(), scenariopostgame.continueFlow().

local ui = require("ui")
local button = require("cafe.button")

local scenariopostgame = {}

local s = nil

local function fetchText(key)
  local clean = tostring(key or ""):gsub("^%$", "")
  return ui.string(clean) or ui.string("APT:" .. clean) or clean
end

local function formatMoney(amount)
  local n = math.max(0, math.floor(tonumber(amount) or 0))
  local str = tostring(n)
  while true do
    local k
    str, k = str:gsub("^(-?%d+)(%d%d%d)", "%1,%2")
    if k == 0 then
      break
    end
  end
  return "$" .. str
end

function scenariopostgame.continueFlow()
  if not s then
    return false
  end
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  local pg = s.postGame or {}
  if pg.unlockedNewUnit and pg.unlockedUnitObject and pg.unlockedUnitObject ~= "" and shell.has("scenariounlocks") then
    return shell.go("scenariounlocks", {
      mode = "new_unlock",
      faction = pg.unlockedUnitFaction or pg.faction or "Soviet",
      unit = pg.unlockedUnitObject,
      scenario = pg.uiName,
      from = "scenariomap",
    })
  end
  if (pg.justCompletedAll or pg.justCompletedMainline) and shell.has("scenariocomplete") then
    return shell.go("scenariocomplete", {
      allComplete = pg.justCompletedAll == true,
    })
  end
  return shell.go("scenariomap", {
    scenario = pg.uiName,
  })
end

function scenariopostgame.onShow(screen, args)
  args = args or {}
  local shell = require("shell.shell")
  shell.title(screen)

  local progress = (game.scenarioState and game.scenarioState()) or {}
  local pg = args.postGame or progress.lastPostGame or {}

  local titleStr = pg.title
  if not titleStr or titleStr == "" then
    local cat = (game.scenarioCatalog and game.scenarioCatalog()) or { scenarios = {} }
    local sc1 = cat.scenarios and cat.scenarios[1]
    titleStr = (sc1 and sc1.title) or "Scenario_01"
  end

  local mapTF = screen:child("mapNameTF")
  local mapShadowTF = screen:child("mapNameShadowTF")
  if mapTF and mapTF.kind == "text" then
    mapTF.text = tostring(titleStr) .. "&Outline"
  end
  if mapShadowTF and mapShadowTF.kind == "text" then
    mapShadowTF.text = tostring(titleStr)
  end

  local effPct = math.max(1, math.floor((tonumber(pg.efficiency) or 1) * 100 + 0.5))
  local rows = {
    { label = fetchText("APT:SCENARIO_COMPLETION_TIME"), value = pg.completionFormatted or "00:00" },
    { label = fetchText("APT:SCENARIO_PAR_TIME"), value = pg.parFormatted or "00:00" },
    { label = fetchText("APT:SCENARIO_TIME_BONUS"), value = formatMoney(pg.parBonus or 0) },
    { label = fetchText("APT:SCENARIO_DIFFICULTY_BONUS"), value = formatMoney(pg.difficultyBonus or 0) },
    { label = fetchText("APT:SCENARIO_EFFICIENCY"), value = string.format("%d%%", effPct) },
    { label = fetchText("APT:SCENARIO_TOTAL_BONUS"), value = formatMoney(pg.totalBonus or 0) },
    { label = fetchText("APT:SCENARIO_EMERGENCY_FUND_TOTAL"), value = formatMoney(pg.emergencyFund or progress.emergencyFund or 0) },
  }

  local statClips = {}
  for i = 0, 6 do
    local item = screen:child("statItem" .. tostring(i))
    statClips[i + 1] = item
    if item then
      local r = rows[i + 1]
      item:gotoAndPlay("_animate")
      local tfL = item:find("labelMC.tfLabel")
      local tfV = item:find("valueMC.tfValue")
      if tfL and tfL.kind == "text" then
        tfL.text = r.label .. "&Outline"
      end
      if tfV and tfV.kind == "text" then
        tfV.text = r.value .. "&Outline"
      end
      item:on("frame", function()
        local l = item:find("labelMC.tfLabel")
        local v = item:find("valueMC.tfValue")
        if l and l.kind == "text" then
          l.text = r.label .. "&Outline"
        end
        if v and v.kind == "text" then
          v.text = r.value .. "&Outline"
        end
      end)
    end
  end

  s = {
    screen = screen,
    postGame = pg,
    rows = rows,
    statClips = statClips,
    continueBtn = button.make(screen:child("btnContinue"), "$CONTINUE", scenariopostgame.continueFlow),
  }

  ui.sound("GuiScenarioSummary")
  game.music("StatsWinTrack")
end

function scenariopostgame.onKey(screen, key, down, repeated)
  if (key == "ENTER" or key == "NUMPADENTER" or key == "ESC") and down and not repeated then
    scenariopostgame.continueFlow()
    return true
  end
  return false
end

function scenariopostgame.onHide(screen)
  s = nil
end

function scenariopostgame.state()
  return s and {
    uiName = s.postGame and s.postGame.uiName or nil,
    title = s.postGame and s.postGame.title or nil,
    underPar = s.postGame and s.postGame.underPar == true or false,
    unlockedNewUnit = s.postGame and s.postGame.unlockedNewUnit == true or false,
    unlockedUnitObject = s.postGame and s.postGame.unlockedUnitObject or nil,
    totalBonus = s.postGame and s.postGame.totalBonus or 0,
    emergencyFund = s.postGame and s.postGame.emergencyFund or 0,
    rowCount = #(s.rows or {}),
  }
end

function scenariopostgame.ui()
  return s and {
    screen = s.screen,
    statClips = s.statClips,
    continueBtn = s.continueBtn,
  }
end

return scenariopostgame
