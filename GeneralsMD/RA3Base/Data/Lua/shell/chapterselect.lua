-- shell/chapterselect.lua -- CustomSageEngine: Campaign Chapter Select (fes_m_chapterSelect + mouse_chapterSelectComponent),
-- controller of "fes_m_chapterselect".
--
-- Screen structure & behaviour (matching fes_m_chapterSelect):
--   - ScreenTitleBarSymbol ($MISSION_CHOOSER / $HEADERCHAPTERSELECT)
--   - "chapterSelectPanel" (mouse_chapterSelectComponent):
--       "radioButton_soviets", "radioButton_allies", "radioButton_japan" (ChapterSelectRadioButtonContentClip)
--       "missionList" (9 visible chapters, alternating row backgrounds)
--   - "mapPreview" (MapPreviewComponent, 100 x 100 scaled 1.45x): selected mission's official map preview TGA
--   - "button_Back" ($BACK -> main menu; ESC too)
--   - "button_Play" ($PLAY -> mission briefing for selected faction & chapter, with intro movie)
--
-- For scripts (tests): chapterselect.state(), chapterselect.ui(), chapterselect.selectFaction(side),
-- chapterselect.selectMission(index), chapterselect.play(), chapterselect.back().

local ui = require("ui")
local button = require("cafe.button")
local listbox = require("cafe.listbox")
local radio = require("cafe.radio")

local chapterselect = {}

local FACTION_SPECS = {
  { side = "Soviet", holder = "radioButton_soviets", flag = "flag_soviet", label = "$APT:SOVIETSSHORTNAME" },
  { side = "Allies", holder = "radioButton_allies", flag = "flag_allies", label = "$APT:ALLIESSHORTNAME" },
  { side = "Japan", holder = "radioButton_japan", flag = "flag_japan", label = "$APT:JAPANSHORTNAME" },
  { side = "Yuriko", holder = "radioButton_yuriko", flag = "flag_yuriko", label = "$APT:YURIKOSHORTNAME" },
}

local DIFFICULTIES = {
  { id = "easy", holder = "radioButton_easy", label = "$EASYDIFFICULTY" },
  { id = "medium", holder = "radioButton_medium", label = "$MEDIUMDIFFICULTY" },
  { id = "hard", holder = "radioButton_hard", label = "$HARDDIFFICULTY" },
}

local LIST_ENTRIES = 9
local ENTRY_HEIGHT = 22.5
local LIST_PADDING = 0
local LIST_WIDTH = 434
local LIST_FONT = 16

local s = nil

local function pureUprising()
  return game.uprisingMode and game.uprisingMode() == "pure"
end

local function normalizeSide(raw)
  local low = tostring(raw or ""):lower()
  if low:find("yuriko", 1, true) then
    return "Yuriko"
  elseif low:find("allies", 1, true) or low:find("allied", 1, true) then
    return "Allies"
  elseif low:find("japan", 1, true) or low:find("empire", 1, true) or low:find("rising", 1, true) then
    return "Japan"
  end
  return "Soviet"
end

local function campaignOf(side)
  if not s then
    return nil
  end
  for _, cf in ipairs(s.campaigns) do
    if cf.faction == side then
      return cf
    end
  end
  return nil
end

local function applyMission(index)
  if not s then
    return false
  end
  local cf = campaignOf(s.faction)
  local missions = (cf and cf.missions) or {}
  if #missions == 0 then
    s.mission = 0
    if s.preview and s.preview.alive then
      s.preview.image = nil
    end
    if s.buttons.play then
      s.buttons.play:enable(false)
    end
    return false
  end
  local idx = math.max(1, math.min(tonumber(index) or 1, #missions))
  s.mission = idx
  if s.list and s.list:selected() ~= idx then
    s.list:select(idx)
  end
  local mv = missions[idx]
  if s.preview and s.preview.alive then
    s.preview.image = (mv and mv.mapPreview ~= "" and mv.mapPreview) or nil
  end
  if s.buttons.play then
    s.buttons.play:enable(true)
  end
  return true
end

local function applyFaction(side, preferredMission)
  if not s or #s.factions == 0 then
    return false
  end
  local wanted = normalizeSide(side)
  local tabIdx = 1
  for i, f in ipairs(s.factions) do
    if f.side == wanted then
      tabIdx = i
      break
    end
  end
  s.faction = s.factions[tabIdx].side
  if s.factionGroup and s.factionRadios[tabIdx] and s.factionGroup:checked() ~= s.factionRadios[tabIdx] then
    s.factionGroup:check(s.factionRadios[tabIdx])
  end

  local cf = campaignOf(s.faction)
  local missions = (cf and cf.missions) or {}
  local rows = {}
  for i, m in ipairs(missions) do
    local label = tostring(m.displayName or m.shortDisplayName or m.id or tostring(i))
    label = label:gsub("^%s+", "")
    while label:sub(1, 3) == "\227\128\128" do
      label = label:sub(4):gsub("^%s+", "")
    end
    rows[i] = label
  end
  if s.list then
    s.list:setColumn(1, rows)
    s.list:refresh()
  end

  local targetMission = preferredMission
  if not targetMission and s.savedProgress then
    if s.faction == "Allies" then
      targetMission = s.savedProgress.alliesMission
    elseif s.faction == "Japan" then
      targetMission = s.savedProgress.japanMission
    elseif s.faction == "Yuriko" then
      targetMission = s.savedProgress.yurikoMission
    else
      targetMission = s.savedProgress.sovietMission
    end
  end
  applyMission(targetMission or 1)
  return true
end

local function applyDifficulty(diff)
  if not s then
    return false
  end
  local low = tostring(diff or "medium"):lower()
  if low ~= "easy" and low ~= "hard" then
    low = "medium"
  end
  s.difficulty = low
  if s.diffGroup then
    for i, d in ipairs(DIFFICULTIES) do
      if d.id == low and s.diffRadios[i] and s.diffGroup:checked() ~= s.diffRadios[i] then
        s.diffGroup:check(s.diffRadios[i])
      end
    end
  end
  return true
end

function chapterselect.back()
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  return shell.go((s and s.from) or "main")
end

function chapterselect.play()
  if not s or s.mission < 1 then
    return false
  end
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  if game.setCampaignState then
    game.setCampaignState({
      faction = s.faction,
      mission = s.mission,
      difficulty = s.difficulty,
      hasContinue = true,
    })
  end
  local targetScreen = pureUprising() and "objectivesbriefing" or "missionbriefing"
  return shell.go(targetScreen, {
    faction = s.faction,
    mission = s.mission,
    difficulty = s.difficulty,
    playIntro = true,
    from = "chapterselect",
  })
end

function chapterselect.selectFaction(side)
  return applyFaction(side)
end

function chapterselect.selectMission(index)
  return applyMission(index)
end

function chapterselect.selectDifficulty(diff)
  return applyDifficulty(diff)
end

function chapterselect.onShow(screen, args)
  args = args or {}
  local shell = require("shell.shell")
  shell.title(screen)

  local campaigns = (game.campaigns and game.campaigns()) or {}
  local progress = (game.campaignState and game.campaignState()) or {}
  local panel = screen:child("chapterSelectPanel") or screen

  s = {
    screen = screen,
    panel = panel,
    from = args.from or "main",
    campaigns = campaigns,
    savedProgress = progress,
    faction = "Soviet",
    mission = 1,
    difficulty = progress.difficulty or "medium",
    factions = {},
    factionRadios = {},
    diffRadios = {},
    buttons = {},
    preview = screen:child("mapPreview"),
  }

  s.factionGroup = radio.group(function(_, picked)
    for i, r in ipairs(s.factionRadios) do
      if r == picked and s.factions[i] then
        applyFaction(s.factions[i].side, 1)
        break
      end
    end
  end)

  for _, f in ipairs(FACTION_SPECS) do
    local flagClip = panel:child(f.flag)
    if flagClip and flagClip.gotoAndStop then
      flagClip:gotoAndStop("_unlocked")
    end
    local holder = panel:child(f.holder)
    if holder then
      local idx = #s.factions + 1
      s.factions[idx] = f
      s.factionRadios[idx] = s.factionGroup:add(holder, {
        content = "std_mouseradiobutton:ChapterSelectRadioButtonContentClip",
        label = f.label,
      })
    end
  end

  local hasDiffRadios = false
  for _, d in ipairs(DIFFICULTIES) do
    if panel:child(d.holder) then
      hasDiffRadios = true
      break
    end
  end
  if hasDiffRadios then
    s.diffGroup = radio.group(function(_, picked)
      for i, r in ipairs(s.diffRadios) do
        if r == picked then
          applyDifficulty(DIFFICULTIES[i].id)
          break
        end
      end
    end)
    for i, d in ipairs(DIFFICULTIES) do
      local holder = panel:child(d.holder)
      if holder then
        s.diffRadios[i] = s.diffGroup:add(holder, { label = d.label })
      end
    end
  end

  local listClip = panel:child("missionList")
  local lp = (listClip and listClip:params()) or {}
  local isFourTab = (#s.factions >= 4)
  local listW = isFourTab and math.max(588, tonumber(lp.m_renderWidth) or 0) or LIST_WIDTH
  local paramEntries = tonumber(lp.m_numEntries) or 0
  local listEntries = isFourTab and 4 or ((paramEntries >= 4 and paramEntries) or LIST_ENTRIES)
  local entryH = isFourTab and 24 or ENTRY_HEIGHT
  s.list = listClip and listbox.new(listClip, {
    columns = { { width = listW, left = 0, right = 0, fontSize = LIST_FONT } },
    width = isFourTab and listW or nil,
    entryHeight = entryH,
    entries = listEntries,
    padding = LIST_PADDING,
    margin = tonumber(lp.m_backgroundMargin) or 3,
    background = lp.m_BgVisible ~= "false",
    alternate = lp.m_alternateBackgroundColors ~= "false"
                and { tonumber(lp.m_backgroundColor1) or 0x280607, tonumber(lp.m_backgroundColor2) or 0 } or nil,
    onSelect = function(_, index)
      applyMission(index)
    end,
  })

  s.buttons.back = button.make(screen:child("button_Back"), "$BACK", chapterselect.back)
  s.buttons.play = button.make(screen:child("button_Play"), "$PLAY", chapterselect.play)

  applyDifficulty(args.difficulty or progress.difficulty or "medium")
  applyFaction(args.faction or progress.faction or "Soviet", args.mission or progress.mission)
  game.music("MenuTrack")
end

function chapterselect.onKey(screen, key, down, repeated)
  if key == "ESC" then
    if down and not repeated then
      chapterselect.back()
    end
    return true
  elseif key == "ENTER" or key == "NUMPADENTER" then
    if down and not repeated then
      chapterselect.play()
    end
    return true
  end
  return false
end

function chapterselect.onHide(screen)
  s = nil
end

function chapterselect.state()
  local cf = s and campaignOf(s.faction)
  local mv = cf and cf.missions and cf.missions[s.mission]
  return s and {
    faction = s.faction,
    mission = s.mission,
    missionId = mv and mv.id or nil,
    missionTitle = mv and mv.displayName or nil,
    mapPreview = mv and mv.mapPreview or nil,
    missionCount = (cf and cf.missions and #cf.missions) or 0,
    difficulty = s.difficulty,
  }
end

function chapterselect.ui()
  return s and {
    screen = s.screen,
    panel = s.panel,
    factionRadios = s.factionRadios,
    diffRadios = s.diffRadios,
    list = s.list,
    preview = s.preview,
    back = s.buttons.back,
    play = s.buttons.play,
  }
end

return chapterselect
