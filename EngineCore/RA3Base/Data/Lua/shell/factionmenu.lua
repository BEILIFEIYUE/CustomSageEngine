-- shell/factionmenu.lua -- CustomSageEngine: New Campaign Faction Select (fes_m_factionMenu), controller of
-- "fes_m_factionmenu".
--
-- Screen structure & behaviour (matching fes_m_factionMenu.5):
--   - ScreenTitleBarSymbol ($FACTION_SELECT_SCREEN_TITLE)
--   - Three faction cards (radio buttons under "factionButtonController"):
--       "sovietFaction"   -> Soviet (default), description $SOVIET_FACTION_DESCRIPTION
--       "alliesFaction"   -> Allies,           description $ALLIES_FACTION_DESCRIPTION
--       "japaneseFaction" -> Japan (Empire),   description $JAPANESE_FACTION_DESCRIPTION
--   - "factionDescriptionTF" (outlined) and "factionDescriptionShadowTF"
--   - "backButton" ($Back -> main menu; ESC too)
--   - "playButton" ($Continue -> starts chapter 1 of chosen faction in mission briefing, with intro movie)
--
-- For scripts (tests): factionmenu.state(), factionmenu.ui(), factionmenu.selectFaction(side),
-- factionmenu.play(), factionmenu.back().

local ui = require("ui")
local button = require("cafe.button")
local radio = require("cafe.radio")

local factionmenu = {}

local FACTION_SPECS = {
  { side = "Soviet", holders = { "sovietFaction" }, descKey = "SOVIET_FACTION_DESCRIPTION" },
  { side = "Allies", holders = { "alliesFaction" }, descKey = "ALLIES_FACTION_DESCRIPTION" },
  { side = "Japan", holders = { "japaneseFaction", "japanFaction" }, descKey = "JAPANESE_FACTION_DESCRIPTION" },
  { side = "Yuriko", holders = { "yurikoFaction" }, descKey = "YURIKO_FACTION_DESCRIPTION" },
}

local RAU_HIDDEN_OVERLAYS = {
  "sovietCompleteFrame", "alliesCompleteFrame", "japanCompleteFrame", "yurikoCompleteFrame",
  "alliesLocked", "japanLocked", "yurikoLocked",
  "revealAnimation", "completeAnimationAnchor",
}

local s = nil

local function pureUprising()
  return game.uprisingMode and game.uprisingMode() == "pure"
end

local function fetchText(key)
  local clean = (key or ""):gsub("^%$", "")
  return ui.string(clean) or ui.string("APT:" .. clean) or clean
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

local function applyFaction(side)
  if not s or #s.factions == 0 then
    return false
  end
  local wanted = normalizeSide(side)
  local chosen = s.factions[1]
  local idx = 1
  for i, f in ipairs(s.factions) do
    if f.side == wanted then
      chosen = f
      idx = i
      break
    end
  end
  s.faction = chosen.side
  s.selectedIndex = idx
  if s.group and s.radios[idx] and s.group:checked() ~= s.radios[idx] then
    s.group:check(s.radios[idx])
  end
  local desc = fetchText(chosen.descKey):gsub("^%s+", "")
  while desc:sub(1, 3) == "\227\128\128" do
    desc = desc:sub(4):gsub("^%s+", "")
  end
  s.description = desc
  if s.descTF and s.descTF.kind == "text" then
    s.descTF.text = desc .. "&Outline"
  end
  if s.descShadowTF and s.descShadowTF.kind == "text" then
    s.descShadowTF.text = desc
  end
  return true
end

function factionmenu.back()
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  return shell.go((s and s.from) or "main")
end

function factionmenu.play()
  if not s then
    return false
  end
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  if game.setCampaignState then
    game.setCampaignState({
      faction = s.faction,
      mission = 1,
      hasContinue = true,
    })
  end
  local targetScreen = pureUprising() and "objectivesbriefing" or "missionbriefing"
  return shell.go(targetScreen, {
    faction = s.faction,
    mission = 1,
    playIntro = true,
    from = "factionmenu",
  })
end

function factionmenu.selectFaction(side)
  return applyFaction(side)
end

function factionmenu.onShow(screen, args)
  args = args or {}
  local shell = require("shell.shell")
  shell.title(screen)

  for _, clipName in ipairs(RAU_HIDDEN_OVERLAYS) do
    local ov = screen:child(clipName)
    if ov then
      ov.visible = false
    end
  end

  s = {
    screen = screen,
    from = args.from or "main",
    faction = "Soviet",
    selectedIndex = 1,
    description = "",
    factions = {},
    radios = {},
    buttons = {},
    descTF = screen:child("factionDescriptionTF"),
    descShadowTF = screen:child("factionDescriptionShadowTF"),
  }

  s.group = radio.group(function(_, picked)
    for i, r in ipairs(s.radios) do
      if r == picked and s.factions[i] then
        applyFaction(s.factions[i].side)
        break
      end
    end
  end)

  for _, spec in ipairs(FACTION_SPECS) do
    local holder = nil
    for _, hName in ipairs(spec.holders) do
      holder = screen:child(hName)
      if holder then
        break
      end
    end
    if holder then
      local idx = #s.factions + 1
      s.factions[idx] = { side = spec.side, holder = holder.name, descKey = spec.descKey }
      s.radios[idx] = s.group:add(holder)
    end
  end

  s.buttons.back = button.make(screen:child("backButton"), "$Back", factionmenu.back)
  s.buttons.play = button.make(screen:child("playButton"), "$Continue", factionmenu.play)

  applyFaction(args.faction or "Soviet")
  game.music("MenuTrack")
end

function factionmenu.onKey(screen, key, down, repeated)
  if key == "ESC" then
    if down and not repeated then
      factionmenu.back()
    end
    return true
  elseif key == "ENTER" or key == "NUMPADENTER" then
    if down and not repeated then
      factionmenu.play()
    end
    return true
  end
  return false
end

function factionmenu.onHide(screen)
  s = nil
end

function factionmenu.state()
  return s and {
    faction = s.faction,
    selectedIndex = s.selectedIndex,
    description = s.description,
  }
end

function factionmenu.ui()
  return s and {
    screen = s.screen,
    radios = s.radios,
    back = s.buttons.back,
    play = s.buttons.play,
    descTF = s.descTF,
  }
end

return factionmenu
