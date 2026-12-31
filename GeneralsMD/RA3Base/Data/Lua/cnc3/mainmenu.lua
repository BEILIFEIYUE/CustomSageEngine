-- cnc3/mainmenu.lua -- Unified Main Menu controller for Command & Conquer 3: Tiberium Wars ("cc3")
-- and Kane's Wrath ("kw").
--
-- Implements:
--   1. 4-step MainMenu APT unlock (MainMenu -> frame 20/_active, GlobeReveal -> 36, BgReveal -> 26, Menu -> 50)
--      plus dismissal of AlienReveal/WaitForClick/MaskClick click blockers and parking of DifficultyMenu &
--      ShowCreditsMovie.
--   2. Top-level accordion navigation with fresh SubMenu re-binding on every gotoAndStop("_over") expansion,
--      ghost Sub* suppression, and 2-frame looping text wrapper stabilization.
--   3. Full Kane's Wrath menu tree (with MetaGameNav / Global Conquest intentionally disabled & greyed out,
--      native DifficultyMenu modal for New Campaign, Continue, Select Mission, Load Campaign, Skirmish + Custom Map,
--      Multiplayer Network/Online, Replays, Profiles, Career Stats, Intel DB, Transmission Log, Options, Credits, Quit).
--   4. Full CC3 Tiberium Wars menu tree (Tutorial / Boot Camp, Campaign Continue/Load/GDI/Nod/Scrin, Skirmish,
--      Multiplayer Network/Online/Replays, Profiles/Stats/IntelDB/TransmissionLog, Options/Settings/Credits, Quit).
--   5. Rolling Credits overlay (ShowCreditsMovie + native credits.ini rendering / pooled label fallback, wheel scroll,
--      click or ESC to stop and return).
--   6. Deterministic test helpers: expandNav(navName), openCredits(), closeCredits(), openDifficulty(),
--      closeDifficulty(), refreshProfile().

local ui = require("ui")
local widgets = require("cnc3.widgets")
local shell = require("cnc3.shell")
local dialogs = require("cnc3.dialogs")

local controller = {}

local s = nil -- active screen state while mainmenu is shown

-- --- Localization & Text Helpers -------------------------------------------------------------------

local function rawLookup(key)
  if not key or key == "" then
    return nil
  end
  local clean = tostring(key):gsub("^%s+", ""):gsub("[%s\r\n]+$", "")
  if clean == "" then
    return nil
  end
  if clean:find(":", 1, true) then
    local k = clean:gsub("^%$", "")
    local v = ui.string(k)
    if v and v ~= "" then
      return (v:gsub("[\r\n]+$", ""))
    end
    return nil
  end
  local bare = clean:gsub("^%$", "")
  local cats = {
    "APT", "GUI", "VIDEO", "Difficulty", "MainMenu", "Button",
    "CONTROLBAR", "NAME", "INI", "IDB", "MissionName", "ToWName", "Map",
  }
  for _, cat in ipairs(cats) do
    local v = ui.string(cat .. ":" .. bare)
    if v and v ~= "" then
      return (v:gsub("[\r\n]+$", ""))
    end
  end
  return nil
end

local function resolveStr(candidates, fallback)
  if type(candidates) == "string" then
    local v = rawLookup(candidates)
    if v and v ~= "" then
      return v
    end
    return widgets.str(candidates, fallback)
  elseif type(candidates) == "table" then
    for _, key in ipairs(candidates) do
      local v = rawLookup(key)
      if v and v ~= "" then
        return v
      end
    end
    if candidates[1] then
      return widgets.str(candidates[1], fallback)
    end
  end
  return fallback or ""
end

local function stopLoopingWrappers(clip, maxDepth)
  if not clip or not clip.alive or clip.kind ~= "movieclip" then
    return
  end
  local depth = maxDepth or 4
  if depth <= 0 then
    return
  end
  if (clip.frames or 1) == 2 and clip.playing then
    clip:gotoAndStop(1)
  end
  for _, child in ipairs(clip:children()) do
    if child.kind == "movieclip" then
      stopLoopingWrappers(child, depth - 1)
    end
  end
end

local function setClipText(clip, text)
  if not clip or not clip.alive then
    return false
  end
  if clip.kind == "text" then
    clip.text = tostring(text or "")
    return true
  end
  stopLoopingWrappers(clip, 4)
  local tc = clip:child("Text")
  if tc then
    if tc.kind == "text" then
      tc.text = tostring(text or "")
      return true
    end
    stopLoopingWrappers(tc, 3)
    local tf = widgets.findText(tc, 3)
    if tf then
      tf.text = tostring(text or "")
      return true
    end
  end
  return widgets.setText(clip, tostring(text or ""), { maxDepth = 4 })
end

local function findDescendant(root, targetName, maxDepth)
  if not root or not root.alive or root.kind ~= "movieclip" then
    return nil
  end
  local direct = root:child(targetName)
  if direct then
    return direct
  end
  local limit = maxDepth or 4
  if limit <= 1 then
    return nil
  end
  for _, child in ipairs(root:children()) do
    if child.kind == "movieclip" then
      local found = findDescendant(child, targetName, limit - 1)
      if found then
        return found
      end
    end
  end
  return nil
end

local function findClipByParam(root, paramKey, paramVal, maxDepth)
  if not root or not root.alive or root.kind ~= "movieclip" then
    return nil
  end
  local limit = maxDepth or 4
  for _, child in ipairs(root:children()) do
    if child.kind == "movieclip" then
      local p = child:params()
      if p and p[paramKey] == paramVal then
        return child
      end
      if limit > 1 then
        local found = findClipByParam(child, paramKey, paramVal, limit - 1)
        if found then
          return found
        end
      end
    end
  end
  return nil
end

-- --- Campaign Helpers ------------------------------------------------------------------------------

local function campaignDisplayLabel(side, keys, fallback)
  local explicit = resolveStr(keys, nil)
  if explicit and explicit ~= "" then
    return explicit
  end
  if game.campaigns then
    local ok, list = pcall(game.campaigns)
    if ok and type(list) == "table" then
      for _, cf in ipairs(list) do
        if type(cf) == "table" and string.lower(tostring(cf.faction or "")) == string.lower(side) then
          if cf.displayName and cf.displayName ~= "" then
            return (tostring(cf.displayName):gsub("[\r\n]+$", ""))
          end
          if cf.displayNameKey and cf.displayNameKey ~= "" then
            local v = rawLookup(cf.displayNameKey)
            if v and v ~= "" then
              return v
            end
          end
        end
      end
    end
  end
  return fallback or side
end

local function kwNewCampaignLabel()
  -- In KW cnc3.csf, GUI:NODCampaignBttn was repurposed by EA to "NEW CAMPAIGN".
  -- Guard against base CC3 CSF where GUI:NODCampaignBttn is "NOD Campaign" / "NOD戰役".
  local v = rawLookup("GUI:NODCampaignBttn")
  if v and v ~= "" and not string.find(string.upper(v), "NOD", 1, true) then
    return v
  end
  return resolveStr({ "APT:NewCampaign", "GUI:NewCampaign" }, "New Campaign")
end

local function kwSelectMissionLabel()
  -- In KW cnc3.csf, GUI:GDICampaignBttn was repurposed by EA to "SELECT MISSION".
  -- Guard against base CC3 CSF where GUI:GDICampaignBttn is "GDI Campaign" / "GDI戰役".
  local v = rawLookup("GUI:GDICampaignBttn")
  if v and v ~= "" and not string.find(string.upper(v), "GDI", 1, true) then
    return v
  end
  return resolveStr({ "APT:SelectMission", "GUI:SelectMission", "APT:SelectMissionTitle" }, "Select Mission")
end

local function canContinueKW()
  local st = (game.campaignState and game.campaignState()) or {}
  if st.hasContinue == true then
    return true
  end
  if (tonumber(st.nodUnlocked) or 1) > 1 then
    return true
  end
  if type(st.completedMedals) == "table" and next(st.completedMedals) ~= nil then
    return true
  end
  if type(st.playedMissions) == "table" and next(st.playedMissions) ~= nil then
    return true
  end
  return false
end

local function continueKWCampaign()
  local st = (game.campaignState and game.campaignState()) or {}
  if st.uiActive == true then
    -- Retail Campaign.apt FROM_CONTINUE_CAMPAIGN (0x36e0): selects next unfinished Nod mission and plays its IntroMovie before launching
    shell.go("campaign", {
      faction = "NOD",
      startMode = "continue_campaign",
      instant = true,
    })
    return
  end
  local mission = tonumber(st.nodMission) or tonumber(st.mission) or 1
  if mission < 1 then
    mission = 1
  end
  local diff = (type(st.difficulty) == "string" and st.difficulty ~= "") and st.difficulty or "medium"
  if game.startCampaignMission then
    game.startCampaignMission("NOD", mission, diff)
  end
end

local function canContinueCC3()
  local st = (game.campaignState and game.campaignState()) or {}
  if st.hasContinue == true then
    return true
  end
  if (tonumber(st.gdiUnlocked) or 1) > 1
     or (tonumber(st.nodUnlocked) or 1) > 1
     or (tonumber(st.alienUnlocked) or 1) > 1 then
    return true
  end
  return false
end

local function continueCC3Campaign()
  local st = (game.campaignState and game.campaignState()) or {}
  local rawFac = tostring(st.faction or "")
  local fl = string.lower(rawFac)
  local fac
  if fl == "nod" then
    fac = "NOD"
  elseif fl == "alien" or fl == "scrin" then
    fac = "Alien"
  elseif fl == "gdi" then
    fac = "GDI"
  else
    if (tonumber(st.nodUnlocked) or 1) > 1 then
      fac = "NOD"
    elseif (tonumber(st.alienUnlocked) or 1) > 1 then
      fac = "Alien"
    else
      fac = "GDI"
    end
  end

  local sideMission = (fac == "NOD" and tonumber(st.nodMission))
    or (fac == "Alien" and tonumber(st.alienMission))
    or tonumber(st.gdiMission)
  local mission = tonumber(st.mission)
  if not mission or mission < 1 or (fl ~= "gdi" and fl ~= "nod" and fl ~= "alien" and fl ~= "scrin") then
    mission = sideMission or 1
  end
  if mission < 1 then
    mission = 1
  end
  local diff = (type(st.difficulty) == "string" and st.difficulty ~= "") and st.difficulty or "medium"
  if game.startCampaignMission then
    game.startCampaignMission(fac, mission, diff)
  end
end

local function startNewKWCampaign(diff)
  controller.closeDifficulty()
  local chosen = diff or "medium"
  local st = (game.campaignState and game.campaignState()) or {}
  if st.uiActive == true then
    -- Retail Campaign.apt FROM_START_CAMPAIGN (0x36e0): starts Campaign Mission 1 at chosen difficulty via IntroMovie ("1_1" -> 1_0 + 1_1)
    if game.setCampaignState then
      game.setCampaignState({
        faction = "NOD",
        mission = 1,
        difficulty = chosen,
        hasContinue = true,
      })
    end
    shell.go("campaign", {
      faction = "NOD",
      mission = 1,
      difficulty = chosen,
      startMode = "start_campaign",
      instant = true,
    })
    return
  end
  if game.setCampaignState then
    game.setCampaignState({
      faction = "NOD",
      mission = 1,
      difficulty = chosen,
      hasContinue = true,
    })
  end
  if game.startCampaignMission then
    game.startCampaignMission("NOD", 1, chosen)
  end
end

-- --- Quit Confirmation -----------------------------------------------------------------------------

local function openQuitConfirm()
  local msg = resolveStr({
    "APT:ExitGameConfirm",
    "GUI:ExitGameConfirm",
    "APT:AreYouSureYouWantToExitMessage",
    "GUI:AreYouSureYouWantToExitMessage",
    "GUI:QuitPopupMessage",
  }, "Are you sure you want to exit?")
  local title = resolveStr({
    "GUI:QuitPopupTitle",
    "APT:ExitGame",
    "APT:Quit",
  }, "Quit")
  dialogs.confirm({
    title = title,
    message = msg,
    yesLabel = "$Yes",
    noLabel = "$No",
    onYes = function()
      ui.quit()
    end,
  })
end

-- --- Profile & Version Display ---------------------------------------------------------------------

local function formatProfileBadge(profileName)
  local pName = (profileName and profileName ~= "") and tostring(profileName) or "Commander"
  local tmpl = rawLookup("APT:CommanderProfileName")
  if tmpl and tmpl ~= "" and tmpl:find("%%", 1, false) then
    local formatted = tmpl:gsub("%%[lsh]*s", function()
      return pName
    end)
    return formatted
  end
  local prefix = resolveStr({ "APT:Profiles", "GUI:Profile" }, "Profile")
  return prefix .. ": " .. pName
end

local function buildHudBadges(screen, mainMenu)
  if not screen or not screen.alive then
    return
  end
  local th = widgets.theme()

  -- Check for any native profile / version text fields on MainMenu first
  if mainMenu and mainMenu.alive then
    s.nativeProfileTf = mainMenu:child("ProfileText") or mainMenu:child("CommanderName") or mainMenu:child("ProfileName")
    s.nativeVersionTf = mainMenu:child("VersionText") or mainMenu:child("VersionNum") or mainMenu:child("Version")
  end

  local hud = widgets.container(screen, "mainmenu_hud_badges", 0, 0, 18200)
  if not hud then
    return
  end
  s.hudContainer = hud

  -- Subtle top-left active profile badge (clear of top-right C&C3 / KW logo; clickable to open Profile Manager)
  local badgeX, badgeY, badgeW, badgeH = 24, 16, 268, 28
  widgets.rect(hud, badgeX, badgeY, badgeW, badgeH, th.bg, 0.72, 1, "profile_bg")
  widgets.rect(hud, badgeX, badgeY, 3, badgeH, th.accent, 0.95, 2, "profile_accent")
  widgets.drawBorder(hud, badgeX, badgeY, badgeW, badgeH, th.borderDim, 1)

  s.profileLabel = widgets.label(hud, "", badgeX + 10, badgeY, {
    size = 13,
    width = badgeW - 16,
    boxHeight = badgeH,
    color = th.textBright,
    maxChars = 42,
    depth = 3,
    name = "profile_lbl",
  })

  local profileHit = widgets.rect(hud, badgeX, badgeY, badgeW, badgeH, 0x000000, 0.001, 4, "profile_hit")
  if profileHit then
    profileHit:on("enter", function()
      if s and s.profileLabel then
        s.profileLabel.setColor(th.gold)
      end
    end)
    profileHit:on("leave", function()
      if s and s.profileLabel then
        s.profileLabel.setColor(th.textBright)
      end
    end)
    profileHit:on("click", function()
      if s and not s.creditsOpen and not s.difficultyOpen then
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        shell.openProfiles(function()
          controller.refreshProfile()
        end)
      end
    end)
  end

  -- Subtle bottom-right game version label
  s.versionLabel = widgets.label(hud, "", 858, 740, {
    size = 12,
    color = th.textDim,
    maxChars = 28,
    depth = 5,
    name = "version_lbl",
  })
end

local function updateProfileAndVersion()
  if not s then
    return false
  end
  local prof = (game.currentProfile and game.currentProfile()) or ""
  local ver = (game.version and game.version()) or ""

  local profText = formatProfileBadge(prof)
  local verStr = tostring(ver or "")
  if verStr ~= "" and not verStr:match("^[vV]") then
    local vTmpl = rawLookup("APT:Version")
    if vTmpl and vTmpl:find("%%", 1, false) then
      verStr = vTmpl:gsub("%%[lsh]*s", function()
        return verStr
      end)
    else
      verStr = "v" .. verStr
    end
  end

  if s.nativeProfileTf and s.nativeProfileTf.alive then
    setClipText(s.nativeProfileTf, profText)
  end
  if s.nativeVersionTf and s.nativeVersionTf.alive then
    setClipText(s.nativeVersionTf, verStr)
  end
  if s.profileLabel then
    s.profileLabel.setText(profText)
  end
  if s.versionLabel then
    s.versionLabel.setText(verStr)
  end
  return true
end

-- --- Accordion Navigation & Fresh SubMenu Re-binding -----------------------------------------------

local function syncTopNavVisual(entry)
  local clip = entry and entry.clip
  if not clip or not clip.alive then
    return
  end

  if entry.disabled then
    clip:gotoAndStop("_up")
    local sel = clip:child("SelectedUpState")
    local up = clip:child("UpState")
    if sel then
      sel.visible = false
    end
    if up then
      up.visible = true
    end
    clip.alpha = 0.42
    clip.enabled = false
    local hit = clip:child("Bttn")
    if hit then
      hit.enabled = false
    end
    setClipText(clip, entry.labelText)
    return
  end

  clip.alpha = 1.0
  clip.enabled = true
  local hit = clip:child("Bttn")
  if hit then
    hit.enabled = true
    hit.visible = true
  end

  local sel = clip:child("SelectedUpState")
  local up = clip:child("UpState")
  local highlighted = entry.expanded or entry.over
  if sel and up then
    sel.visible = highlighted and true or false
    up.visible = not highlighted
  elseif up then
    up.visible = true
  end
  setClipText(clip, entry.labelText)
end

local function bindSubMenuSlot(subClip, itemDef)
  if not subClip or not subClip.alive then
    return nil
  end
  local enabled = true
  if itemDef.isEnabled then
    enabled = itemDef.isEnabled() and true or false
  elseif itemDef.enabled ~= nil then
    enabled = itemDef.enabled and true or false
  end

  -- Hide DisabledBttn / Disabledbttn helper art when enabled so it does not bleed behind UpState
  local disA = subClip:child("DisabledBttn")
  local disB = subClip:child("Disabledbttn")
  if disA then
    disA.visible = not enabled
    disA.enabled = false
  end
  if disB then
    disB.visible = not enabled
    disB.enabled = false
  end

  local labelText = itemDef.labelFn and itemDef.labelFn() or resolveStr(itemDef.label, itemDef.fallback)
  local btnHandle = widgets.button(subClip, labelText, function()
    if itemDef.onClick then
      itemDef.onClick()
    end
  end, {
    enabled = enabled,
    visible = true,
  })

  local hit = subClip:child("Bttn")
  if hit then
    hit.enabled = enabled
    hit.visible = enabled
  end
  return btnHandle
end

local function mountSubMenuForEntry(entry)
  local nav = entry and entry.clip
  if not nav or not nav.alive then
    return false
  end

  -- Jump to "_over" (frame 11), where Flash/APT mounts a fresh SubMenu instance!
  nav:gotoAndStop("_over")
  entry.expanded = true
  syncTopNavVisual(entry)

  local subMenu = nav:child("SubMenu")
  if not subMenu or not subMenu.alive then
    return false
  end
  subMenu.visible = true
  subMenu.alpha = 1.0

  local activeSlots = {}
  for _, itemDef in ipairs(entry.items or {}) do
    activeSlots[itemDef.slot] = itemDef
  end

  -- Suppress any unused/ghost Sub* children first (e.g. KW SinglePlayerNav.SubMenu.Sub3)
  for _, child in ipairs(subMenu:children()) do
    local nm = child.name or ""
    if nm:match("^Sub%d+$") and not activeSlots[nm] then
      child.visible = false
      child.enabled = false
      local b = child:child("Bttn")
      if b then
        b.visible = false
        b.enabled = false
      end
    elseif nm == "MouseLeaveBttn" then
      child.visible = false
      child.enabled = false
    end
  end

  entry.subHandles = {}
  for _, itemDef in ipairs(entry.items or {}) do
    local subClip = subMenu:child(itemDef.slot)
    if subClip then
      entry.subHandles[itemDef.slot] = bindSubMenuSlot(subClip, itemDef)
    end
  end
  return true
end

local function collapseEntry(entry)
  if not entry or not entry.clip or not entry.clip.alive then
    return
  end
  entry.expanded = false
  entry.subHandles = nil
  entry.clip:gotoAndStop("_up")
  syncTopNavVisual(entry)
end

local function buildMenuSchema()
  if widgets.isKW() then
    -- Kane's Wrath exact Menu.Bttns clip hierarchy (verified in sub5_kw_mainmenu.txt):
    --   CampaignNav (Sub0, Sub3, Sub4, Sub1), SinglePlayerNav [Skirmish] (Sub0, Sub2, Sub1; ghost Sub3 hidden),
    --   MetaGameNav [Global Conquest - disabled], MultiplayerNav (Sub0, Sub1, Sub2),
    --   ProfilesNav (Sub0..Sub3), OptionsNav (Sub0, Sub1), QuitMainMenu.
    return {
      {
        name = "CampaignNav",
        aliases = { "campaign", "campaignnav" },
        label = { "APT:Campaign", "GUI:Campaign" },
        fallback = "Campaign",
        items = {
          {
            slot = "Sub0", -- y = -23.0 (New Campaign -> DifficultyMenu)
            labelFn = kwNewCampaignLabel,
            onClick = function()
              controller.openDifficulty()
            end,
          },
          {
            slot = "Sub3", -- y = 26.3 (Continue Campaign)
            label = { "APT:ContinueCampaign", "GUI:ContinueCampaign" },
            fallback = "Continue",
            isEnabled = canContinueKW,
            onClick = continueKWCampaign,
          },
          {
            slot = "Sub4", -- y = 75.6 (Load Campaign)
            label = { "APT:LoadCampaign", "APT:LoadGame" },
            fallback = "Load Campaign",
            onClick = function()
              shell.go("saveload", { mode = "load", tab = "campaign" })
            end,
          },
          {
            slot = "Sub1", -- y = 123.9 (Select Mission)
            labelFn = kwSelectMissionLabel,
            onClick = function()
              shell.go("campaign", { faction = "NOD" })
            end,
          },
        },
      },
      {
        name = "SinglePlayerNav",
        aliases = { "skirmish", "skirmishnav", "singleplayernav" },
        label = { "APT:Skirmish", "GUI:SkirmishNoCaps" },
        fallback = "Skirmish",
        items = {
          {
            slot = "Sub0", -- y = 12.0 (New Skirmish)
            label = { "APT:NewSkirmish", "APT:Skirmish" },
            fallback = "New Skirmish",
            onClick = function()
              shell.go("skirmish")
            end,
          },
          {
            slot = "Sub2", -- y = 57.55 (Load Skirmish)
            label = { "APT:LoadSkirmish", "APT:LoadGame", "GUI:LoadGame" },
            fallback = "Load Skirmish",
            onClick = function()
              shell.go("saveload", { mode = "load", tab = "skirmish" })
            end,
          },
          {
            slot = "Sub1", -- y = 108.15 (Custom Map)
            label = { "APT:CustomMap", "GUI:LobbyCustomMap" },
            fallback = "Custom Maps",
            onClick = function()
              shell.go("custommap")
            end,
          },
        },
      },
      {
        name = "MetaGameNav",
        aliases = { "metagame", "metagamenav", "globalconquest" },
        label = { "APT:MetaGame", "APT:GlobalConquest", "APT:Metagame" },
        fallback = "Global Conquest",
        disabled = not (game.kwMeta and game.kwMeta.isAvailable and game.kwMeta.isAvailable()),
        items = {
          {
            slot = "Sub0", -- y = 11.5 (MainMenu.apt char 166: $Tutorial -> Act 1 Global Conquest Tutorial)
            label = { "APT:Tutorial", "APT:MetaGameTutorial" },
            fallback = "Tutorial",
            onClick = function()
              if game.kwMeta and game.kwMeta.startActMap then
                game.kwMeta.startActMap(1)
              end
            end,
          },
          {
            slot = "Sub1", -- y = 63.8 (MainMenu.apt char 166: $APT:NewGlobalConquest -> 0x00464AAA tutorial warning)
            label = { "APT:NewGlobalConquest", "APT:NewMetaGame", "APT:GlobalConquest" },
            fallback = "New Global Conquest",
            onClick = function()
              if game.kwMeta and game.kwMeta.tutorialSeen and not game.kwMeta.tutorialSeen() then
                game.kwMeta.setTutorialSeen(true)
                dialogs.confirm({
                  title = resolveStr({ "APT:MetagameTutorialWarningTitle", "APT:Warning" }, "Warning"),
                  message = resolveStr({ "APT:MetagameTutorialWarning" }, "You have not yet completed the Global Conquest Tutorial. Would you like to continue anyway?"),
                  onYes = function()
                    shell.go("kw_metagame", { actMode = 0 })
                  end,
                })
              else
                shell.go("kw_metagame", { actMode = 0 })
              end
            end,
          },
          {
            slot = "Sub3", -- y = 110.6 (MainMenu.apt char 166: $APT:LoadMetagame)
            label = { "APT:LoadMetagame", "APT:LoadMetaGame", "APT:LoadGame" },
            fallback = "Load Global Conquest",
            onClick = function()
              shell.go("kw_metagame", { openLoad = true })
            end,
          },
          {
            slot = "Sub2", -- y = 157.2 (MainMenu.apt char 166: $APT:StrikeForce)
            label = { "APT:StrikeForce", "APT:StrikeForceScreenTitle" },
            fallback = "Strike Forces",
            onClick = function()
              shell.go("kw_strikeforce")
            end,
          },
        },
      },
      {
        name = "MultiplayerNav",
        aliases = { "multiplayer", "multiplayernav" },
        label = { "APT:Multiplayer", "GUI:Multiplayer" },
        fallback = "Multiplayer",
        items = {
          {
            slot = "Sub0", -- y = 14.0 (Network / LAN)
            label = { "APT:Network", "GUI:Network" },
            fallback = "Network",
            onClick = function()
              shell.go("lanlobby")
            end,
          },
          {
            slot = "Sub1", -- y = 60.0 (Online - offline notice)
            label = { "APT:Online", "GUI:Online" },
            fallback = "Online",
            onClick = function()
              dialogs.alert("$Online", "EA Online / GameSpy services are offline. Use Network (LAN) for multiplayer.")
            end,
          },
          {
            slot = "Sub2", -- y = 109.2 (Replays)
            label = { "APT:Replays", "MainMenu:Replays" },
            fallback = "Replays",
            onClick = function()
              shell.go("saveload", { mode = "replays" })
            end,
          },
        },
      },
      {
        name = "ProfilesNav",
        aliases = { "profiles", "profilesnav", "archives", "archivesnav" },
        label = { "APT:Profiles" },
        fallback = "Profiles",
        items = {
          {
            slot = "Sub0", -- y = 11.0 (Manage Profiles)
            label = { "APT:ManageProfile", "APT:Profiles" },
            fallback = "Profiles",
            onClick = function()
              shell.openProfiles(function()
                controller.refreshProfile()
              end)
            end,
          },
          {
            slot = "Sub1", -- y = 60.0 (Profile Stats)
            label = { "APT:Stats", "APT:ProfileStats", "GUI:Stats" },
            fallback = "Career Stats",
            onClick = function()
              shell.go("profilestats")
            end,
          },
          {
            slot = "Sub2", -- y = 109.0 (Intel Database)
            label = { "APT:IntelDB" },
            fallback = "Intel Database",
            onClick = function()
              shell.go("inteldatabase")
            end,
          },
          {
            slot = "Sub3", -- y = 158.4 (Transmission Log)
            label = { "VIDEO:TransmissionLog", "APT:TransmissionLog" },
            fallback = "Transmission Log",
            onClick = function()
              shell.go("transmissionlog")
            end,
          },
        },
      },
      {
        name = "OptionsNav",
        aliases = { "options", "optionsnav", "settings", "settingsnav" },
        label = { "APT:Options", "MainMenu:Options" },
        fallback = "Options",
        items = {
          {
            slot = "Sub0", -- y = 12.0 (Settings)
            label = { "APT:Settings", "MainMenu:Settings" },
            fallback = "Settings",
            onClick = function()
              shell.go("options")
            end,
          },
          {
            slot = "Sub1", -- y = 60.5 (Credits)
            label = { "APT:Credits", "GUI:Credits" },
            fallback = "Credits",
            onClick = function()
              controller.openCredits()
            end,
          },
        },
      },
      {
        name = "QuitMainMenu",
        aliases = { "quit", "exit", "exitbutton", "quitmainmenu" },
        directButton = true,
        label = { "APT:Quit", "APT:Exit", "GUI:Exit" },
        fallback = "Quit",
        onClick = openQuitConfirm,
      },
    }
  end

  -- CC3: Tiberium Wars exact Menu.Bttns clip hierarchy (verified in sub5_cc3_mainmenu.txt):
  --   TutorialNav (direct), CampaignNav (Sub0..Sub4), SkirmishNav (Sub0, Sub1),
  --   MultiplayerNav (Sub0..Sub2), ProfilesNav (Sub0..Sub3), OptionsNav (Sub0, Sub1), QuitMainMenu.
  return {
    {
      name = "TutorialNav",
      aliases = { "tutorial", "tutorialnav", "bootcamp" },
      directButton = true,
      parkFrame = "_up",
      label = { "APT:Tutorial" },
      fallback = "Boot Camp",
      onClick = function()
        controller.expandNav(nil)
        if game.startCampaignMission then
          game.startCampaignMission("Tutorial", 1, "medium")
        end
      end,
    },
    {
      name = "CampaignNav",
      aliases = { "campaign", "campaignnav", "singleplayer", "singleplayernav" },
      label = { "APT:Campaign", "GUI:Campaign" },
      fallback = "Campaign",
      items = {
        {
          slot = "Sub0", -- y = -23.0 (Continue Campaign)
          label = { "APT:ContinueCampaign", "GUI:ContinueCampaign" },
          fallback = "Continue",
          isEnabled = canContinueCC3,
          onClick = continueCC3Campaign,
        },
        {
          slot = "Sub1", -- y = 25.0 (Load Campaign)
          label = { "APT:LoadCampaign", "APT:LoadGame", "GUI:LoadGame" },
          fallback = "Load Campaign",
          onClick = function()
            shell.go("saveload", { mode = "load", tab = "campaign" })
          end,
        },
        {
          slot = "Sub2", -- y = 73.0 (GDI Campaign)
          labelFn = function()
            return campaignDisplayLabel("GDI", { "GUI:GDICampaignBttn", "APT:GDICampaign" }, "GDI Campaign")
          end,
          onClick = function()
            shell.go("campaign", { faction = "GDI" })
          end,
        },
        {
          slot = "Sub3", -- y = 121.0 (Nod Campaign)
          labelFn = function()
            return campaignDisplayLabel("NOD", { "GUI:NODCampaignBttn", "APT:NodCampaign" }, "Nod Campaign")
          end,
          onClick = function()
            shell.go("campaign", { faction = "NOD" })
          end,
        },
        {
          slot = "Sub4", -- y = 169.0 (Scrin / Alien Campaign)
          labelFn = function()
            return campaignDisplayLabel("Alien", { "GUI:AlienCampaignBttn", "APT:AlienCampaign" }, "Scrin Campaign")
          end,
          onClick = function()
            shell.go("campaign", { faction = "Alien" })
          end,
        },
      },
    },
    {
      name = "SkirmishNav",
      aliases = { "skirmish", "skirmishnav" },
      label = { "APT:Skirmish" },
      fallback = "Skirmish",
      items = {
        {
          slot = "Sub0", -- y = 12.0 (New Skirmish)
          label = { "APT:NewSkirmish", "APT:Skirmish" },
          fallback = "New Skirmish",
          onClick = function()
            shell.go("skirmish")
          end,
        },
        {
          slot = "Sub1", -- y = 60.0 (Load Skirmish)
          label = { "APT:LoadSkirmish", "APT:LoadGame", "GUI:LoadGame" },
          fallback = "Load Skirmish",
          onClick = function()
            shell.go("saveload", { mode = "load", tab = "skirmish" })
          end,
        },
      },
    },
    {
      name = "MultiplayerNav",
      aliases = { "multiplayer", "multiplayernav" },
      label = { "APT:Multiplayer", "GUI:Multiplayer" },
      fallback = "Multiplayer",
      items = {
        {
          slot = "Sub0", -- y = 12.0 (Network / LAN)
          label = { "APT:Network", "GUI:Network" },
          fallback = "Network",
          onClick = function()
            shell.go("lanlobby")
          end,
        },
        {
          slot = "Sub1", -- y = 60.0 (Online - offline notice)
          label = { "APT:Online", "GUI:Online" },
          fallback = "Online",
          onClick = function()
            dialogs.alert("$Online", "EA Online / GameSpy services are offline. Use Network (LAN) for multiplayer.")
          end,
        },
        {
          slot = "Sub2", -- y = 108.0 (Replays)
          label = { "APT:Replays" },
          fallback = "Replays",
          onClick = function()
            shell.go("saveload", { mode = "replays" })
          end,
        },
      },
    },
    {
      name = "ProfilesNav",
      aliases = { "profiles", "profilesnav", "archives", "archivesnav" },
      label = { "APT:Profiles" },
      fallback = "Profiles",
      items = {
        {
          slot = "Sub0", -- y = 11.0 (Manage Profiles)
          label = { "APT:ManageProfile", "APT:Profiles" },
          fallback = "Profiles",
          onClick = function()
            shell.openProfiles(function()
              controller.refreshProfile()
            end)
          end,
        },
        {
          slot = "Sub1", -- y = 59.0 (Profile Stats)
          label = { "APT:Stats", "APT:ProfileStats", "GUI:Stats" },
          fallback = "Career Stats",
          onClick = function()
            shell.go("profilestats")
          end,
        },
        {
          slot = "Sub2", -- y = 107.0 (Intel Database)
          label = { "APT:IntelDB" },
          fallback = "Intel Database",
          onClick = function()
            shell.go("inteldatabase")
          end,
        },
        {
          slot = "Sub3", -- y = 155.4 (Transmission Log)
          label = { "VIDEO:TransmissionLog", "APT:TransmissionLog" },
          fallback = "Transmission Log",
          onClick = function()
            shell.go("transmissionlog")
          end,
        },
      },
    },
    {
      name = "OptionsNav",
      aliases = { "options", "optionsnav", "settings", "settingsnav" },
      label = { "APT:Options" },
      fallback = "Options",
      items = {
        {
          slot = "Sub0", -- y = 12.0 (Settings)
          label = { "APT:Settings" },
          fallback = "Settings",
          onClick = function()
            shell.go("options")
          end,
        },
        {
          slot = "Sub1", -- y = 60.0 (Credits)
          label = { "APT:Credits", "GUI:Credits" },
          fallback = "Credits",
          onClick = function()
            controller.openCredits()
          end,
        },
      },
    },
    {
      name = "QuitMainMenu",
      aliases = { "quit", "exit", "exitbutton", "quitmainmenu" },
      directButton = true,
      label = { "APT:Quit", "APT:Exit", "GUI:Exit" },
      fallback = "Quit",
      onClick = openQuitConfirm,
    },
  }
end

local function wireNavigation(bttns)
  if not bttns or not bttns.alive then
    return
  end

  -- Clicking outside the nav stack on MouseLeaveBttn collapses any open accordion submenu
  local leaveBtn = bttns:child("MouseLeaveBttn")
  if leaveBtn then
    leaveBtn.visible = true
    leaveBtn.enabled = true
    leaveBtn:on("click", function()
      if s and s.activeNav and not s.creditsOpen and not s.difficultyOpen then
        controller.expandNav(nil)
      end
    end)
  end

  s.navEntries = {}
  s.navByName = {}
  s.navAliases = {}

  local schema = buildMenuSchema()
  for _, def in ipairs(schema) do
    local clip = bttns:child(def.name)
    if clip and clip.alive then
      local labelText = resolveStr(def.label, def.fallback)
      if def.directButton then
        if def.parkFrame then
          clip:gotoAndStop(def.parkFrame)
        end
        local btnHandle = widgets.button(clip, labelText, function()
          if s and (s.creditsOpen or s.difficultyOpen) then
            return
          end
          if def.onClick then
            def.onClick()
          end
        end)
        local entry = {
          name = def.name,
          clip = clip,
          directButton = true,
          labelText = labelText,
          button = btnHandle,
          onClick = def.onClick,
        }
        s.navEntries[#s.navEntries + 1] = entry
        s.navByName[def.name] = entry
        for _, al in ipairs(def.aliases or {}) do
          s.navAliases[string.lower(al)] = entry
        end
      else
        local entry = {
          name = def.name,
          clip = clip,
          disabled = def.disabled == true,
          labelText = labelText,
          items = def.items or {},
          expanded = false,
          over = false,
        }
        clip:gotoAndStop("_up")
        syncTopNavVisual(entry)

        if not entry.disabled then
          local hit = clip:child("Bttn") or clip
          hit:on("enter", function()
            if not s or s.creditsOpen or s.difficultyOpen then
              return
            end
            entry.over = true
            widgets.playSound("Gui_ShellButtonHover", "GuiShellButtonHover")
            syncTopNavVisual(entry)
          end)
          hit:on("leave", function()
            entry.over = false
            syncTopNavVisual(entry)
          end)
          hit:on("click", function()
            if not s or s.creditsOpen or s.difficultyOpen then
              return
            end
            widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
            if s.activeNav == entry.name then
              controller.expandNav(nil)
            else
              controller.expandNav(entry.name)
            end
          end)
        end

        s.navEntries[#s.navEntries + 1] = entry
        s.navByName[def.name] = entry
        for _, al in ipairs(def.aliases or {}) do
          s.navAliases[string.lower(al)] = entry
        end
      end
    end
  end
end

-- --- KW DifficultyMenu Modal -----------------------------------------------------------------------

function controller.openDifficulty()
  if not s or not s.screen or not s.screen.alive then
    return false
  end
  if s.creditsOpen then
    controller.closeCredits()
  end
  controller.expandNav(nil)

  local diffMenu = s.mainMenu and s.mainMenu.alive and s.mainMenu:child("DifficultyMenu") or nil
  if diffMenu and diffMenu.alive then
    s.difficultyOpen = true
    diffMenu.visible = true
    diffMenu.alpha = 1.0
    diffMenu:gotoAndStop("_show")

    -- Settle any multi-frame backdrop child inside DifficultyMenu
    for _, child in ipairs(diffMenu:children()) do
      if child.kind == "movieclip" and (child.frames or 1) > 1 then
        child:gotoAndStop(child.frames)
      elseif child.kind == "button" then
        child.enabled = true
        child:on("click", function()
          controller.closeDifficulty()
        end)
      end
    end

    local titleTf = diffMenu:child("Text")
    if titleTf then
      setClipText(titleTf, resolveStr({ "APT:DifficultyTitle", "GUI:SelectDifficulty" }, "SELECT DIFFICULTY"))
    end

    local easyClip = findDescendant(diffMenu, "EasyDifficulty", 3)
    local medClip = findDescendant(diffMenu, "MediumDifficulty", 3)
    local hardClip = findDescendant(diffMenu, "HardDifficulty", 3)
    local cancelClip = findDescendant(diffMenu, "Cancel", 3)

    if easyClip then
      widgets.button(easyClip, resolveStr({ "APT:EasyDifficulty", "Difficulty:Easy", "GUI:Easy" }, "Easy"), function()
        startNewKWCampaign("easy")
      end)
    end
    if medClip then
      widgets.button(medClip, resolveStr({ "APT:MediumDifficulty", "GUI:MediumDifficulty", "GUI:Medium" }, "Medium"), function()
        startNewKWCampaign("medium")
      end)
    end
    if hardClip then
      widgets.button(hardClip, resolveStr({ "APT:HardDifficulty", "Difficulty:Hard", "GUI:Hard" }, "Hard"), function()
        startNewKWCampaign("hard")
      end)
    end
    if cancelClip then
      widgets.button(cancelClip, resolveStr({ "APT:Cancel", "GUI:Cancel" }, "Cancel"), function()
        controller.closeDifficulty()
      end)
    end
    return true
  end

  -- Clean fallback overlay if called on a manifest without native DifficultyMenu
  if s.fallbackDiffOverlay and s.fallbackDiffOverlay.alive then
    s.fallbackDiffOverlay:remove()
  end
  local th = widgets.theme()
  local ov = widgets.container(s.screen, "fallback_difficulty_modal", 0, 0, 19200)
  if not ov then
    return false
  end
  s.fallbackDiffOverlay = ov
  s.difficultyOpen = true

  local dim = widgets.rect(ov, 0, 0, 1024, 768, 0x000000, 0.72, 1, "diff_dim")
  if dim then
    dim:on("click", function()
      controller.closeDifficulty()
    end)
  end
  local bx, by, bw, bh = 352, 210, 320, 310
  widgets.rect(ov, bx, by, bw, bh, th.popupBg, 0.96, 2, "diff_box")
  widgets.drawBorder(ov, bx, by, bw, bh, th.border, 1.5)
  widgets.label(ov, resolveStr({ "APT:DifficultyTitle", "GUI:SelectDifficulty" }, "SELECT DIFFICULTY"), bx + 24, by + 20, {
    size = 18,
    color = th.gold,
    depth = 3,
  })

  local rows = {
    { label = resolveStr({ "APT:EasyDifficulty", "GUI:Easy" }, "Easy"), diff = "easy", y = by + 70 },
    { label = resolveStr({ "APT:MediumDifficulty", "GUI:Medium" }, "Medium"), diff = "medium", y = by + 124 },
    { label = resolveStr({ "APT:HardDifficulty", "GUI:Hard" }, "Hard"), diff = "hard", y = by + 178 },
    { label = resolveStr({ "APT:Cancel", "GUI:Cancel" }, "Cancel"), diff = nil, y = by + 244 },
  }
  for idx, r in ipairs(rows) do
    local rBg = widgets.rect(ov, bx + 40, r.y, bw - 80, 40, th.bgAlt, 0.95, 10 + idx * 3)
    local rLbl = widgets.label(ov, r.label, bx + 40, r.y, {
      size = 15,
      align = "center",
      width = bw - 80,
      boxHeight = 40,
      color = th.textBright,
      depth = 11 + idx * 3,
    })
    local rHit = widgets.rect(ov, bx + 40, r.y, bw - 80, 40, 0x000000, 0.001, 12 + idx * 3)
    if rHit then
      rHit:on("enter", function()
        if rBg and rBg.alive then
          rBg.image = string.format("color:%06x", th.bgHover)
        end
        if rLbl then
          rLbl.setColor(th.gold)
        end
      end)
      rHit:on("leave", function()
        if rBg and rBg.alive then
          rBg.image = string.format("color:%06x", th.bgAlt)
        end
        if rLbl then
          rLbl.setColor(th.textBright)
        end
      end)
      rHit:on("click", function()
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        if r.diff then
          startNewKWCampaign(r.diff)
        else
          controller.closeDifficulty()
        end
      end)
    end
  end
  return true
end

function controller.closeDifficulty()
  if not s or not s.difficultyOpen then
    return false
  end
  s.difficultyOpen = false
  local diffMenu = s.mainMenu and s.mainMenu.alive and s.mainMenu:child("DifficultyMenu") or nil
  if diffMenu and diffMenu.alive then
    diffMenu:gotoAndStop("_hide")
    diffMenu.visible = false
  end
  if s.fallbackDiffOverlay and s.fallbackDiffOverlay.alive then
    s.fallbackDiffOverlay:remove()
  end
  s.fallbackDiffOverlay = nil
  return true
end

-- --- Rolling Credits Overlay (ShowCreditsMovie + credits.ini) --------------------------------------

local CREDITS_VIEW_H = 520
local CREDITS_POOL_ROWS = 28

local function refreshPooledCreditsLines()
  if not s or not s.creditsOpen or type(game.creditsLines) ~= "function" or not s.creditsRowPool then
    return
  end
  local ok, lines = pcall(game.creditsLines, CREDITS_VIEW_H)
  if not ok or type(lines) ~= "table" then
    return
  end
  local th = widgets.theme()
  for i = 1, #s.creditsRowPool do
    local row = s.creditsRowPool[i]
    local entry = lines[i]
    if entry then
      local txt = type(entry) == "table"
        and (entry.text or (entry.left and entry.right and (entry.left .. "   " .. entry.right)) or entry.left or "")
        or tostring(entry)
      local y = (type(entry) == "table" and tonumber(entry.y)) or ((i - 1) * 20)
      if row.clip and row.clip.alive then
        row.clip.y = y
      end
      if type(entry) == "table" and entry.color then
        row.setColor(entry.color & 0xFFFFFF)
      else
        row.setColor(th.textBright)
      end
      row.setText(txt)
      row.setVisible(txt ~= "")
    else
      row.setText("")
      row.setVisible(false)
    end
  end
end

function controller.openCredits()
  if not s or not s.screen or not s.screen.alive then
    return false
  end
  if s.creditsOpen then
    return true
  end
  if s.difficultyOpen then
    controller.closeDifficulty()
  end
  controller.expandNav(nil)

  s.creditsOpen = true
  if s.hudContainer and s.hudContainer.alive then
    s.hudContainer.visible = false
  end

  if game.startCredits then
    game.startCredits()
  end
  local cInfo = (game.credits and game.credits()) or nil
  s.prevCreditsOffset = cInfo and cInfo.offset or nil

  local useLinePool = (type(game.creditsLines) == "function")
  local creditsMovie = s.mainMenu and s.mainMenu.alive and s.mainMenu:child("ShowCreditsMovie") or nil
  local mountedNativeSurface = false

  if creditsMovie and creditsMovie.alive then
    creditsMovie.visible = true
    creditsMovie.alpha = 1.0
    -- Frame 18 (1-based) is the settled stop() frame of _CreditsMovie in both KW and CC3
    if not creditsMovie:gotoAndStop(18) then
      creditsMovie:gotoAndStop("_CreditsMovie")
    end

    for _, child in ipairs(creditsMovie:children()) do
      if child.kind == "button" then
        child.enabled = true
        child:on("click", function()
          controller.closeCredits()
        end)
      elseif child.kind == "movieclip" then
        local nm = child.name or ""
        if nm == "ExitCredits" then
          -- In KW, ExitCredits is scaled 17.2x33.7 as a black backdrop click-catcher;
          -- in CC3, ExitCredits is a normal 1x1 ShellButtons Small button at bottom-left.
          if math.abs(child.scaleX or 1) > 2.0 or math.abs(child.scaleY or 1) > 2.0 then
            local hit = child:child("Bttn") or child
            hit.enabled = true
            hit:on("click", function()
              controller.closeCredits()
            end)
          else
            widgets.button(child, resolveStr({ "APT:Exit", "APT:Back" }, "Exit"), function()
              controller.closeCredits()
            end)
          end
        elseif (child.frames or 1) >= 40 then
          -- Settle CC3 48-frame credits frame art or advance KW 580-frame Kane montage past initial wipe
          if (child.frames or 1) <= 60 then
            child:gotoAndStop(child.frames)
          else
            child:gotoAndPlay(45)
          end
        end
      end
    end

    local renderClip = findClipByParam(creditsMovie, "_type", "AptMainMenu::RenderCredits", 3)
    if renderClip and renderClip.alive then
      if useLinePool then
        renderClip.visible = false
      else
        renderClip.visible = true
        renderClip.imageFits = true
        renderClip.surface = "credits"
        s.nativeCreditsSurface = renderClip
        mountedNativeSurface = true
      end
    end
  end

  -- Build overlay container on screen for wheel scrolling, click-to-exit, and fallback/pooled rendering
  if s.creditsOverlay and s.creditsOverlay.alive then
    s.creditsOverlay:remove()
  end
  local th = widgets.theme()
  local ov = widgets.container(s.screen, "mainmenu_credits_overlay", 0, 0, 19400)
  s.creditsOverlay = ov

  if ov then
    if not mountedNativeSurface then
      widgets.rect(ov, 0, 0, 1024, 768, 0x050507, 0.90, 1, "credits_dark_bg")
      widgets.drawBorder(ov, 172, 86, 680, 580, th.borderDim, 1)
      if not useLinePool then
        local surf = widgets.rect(ov, 192, 104, 640, 544, nil, 1.0, 2, "credits_surface")
        if surf then
          surf.imageFits = false
          surf.surface = "credits"
          s.fallbackCreditsSurface = surf
        end
      end
    end

    if useLinePool then
      local poolBox = widgets.container(ov, "credits_line_pool", mountedNativeSurface and 84 or 212, 114, 5)
      s.creditsRowPool = {}
      if poolBox then
        for i = 1, CREDITS_POOL_ROWS do
          local lbl = widgets.label(poolBox, "", 0, (i - 1) * 20, {
            size = 14,
            color = th.textBright,
            depth = i,
            name = "cred_row_" .. tostring(i),
          })
          if lbl then
            lbl.setVisible(false)
            s.creditsRowPool[#s.creditsRowPool + 1] = lbl
          end
        end
      end
      refreshPooledCreditsLines()
    end

    -- Full-screen transparent catcher for wheel scrolling & click-anywhere-to-close
    local catcher = widgets.rect(ov, 0, 0, 1024, 768, 0x000000, 0.001, 20, "credits_input_catcher")
    if catcher then
      catcher:on("wheel", function(_, notches)
        if s and s.creditsOpen and game.scrollCredits then
          game.scrollCredits((notches > 0 and -1 or 1) * 36)
          local cur = game.credits and game.credits()
          if cur then
            s.prevCreditsOffset = cur.offset
          end
          refreshPooledCreditsLines()
        end
      end)
      catcher:on("click", function()
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        controller.closeCredits()
      end)
    end

    -- Subtle bottom-left exit badge when native CC3 ExitCredits button isn't visible (e.g. KW or fallback)
    if widgets.isKW() or not mountedNativeSurface then
      local exX, exY, exW, exH = 44, 704, 152, 32
      local exBg = widgets.rect(ov, exX, exY, exW, exH, th.bg, 0.84, 30, "credits_exit_bg")
      widgets.rect(ov, exX, exY, 3, exH, th.accent, 1.0, 31, "credits_exit_bar")
      widgets.drawBorder(ov, exX, exY, exW, exH, th.border, 1)
      local exLbl = widgets.label(ov, resolveStr({ "APT:Exit", "APT:Back" }, "Exit") .. " (ESC)", exX + 14, exY, {
        size = 13,
        width = exW - 18,
        boxHeight = exH,
        color = th.textBright,
        depth = 32,
      })
      local exHit = widgets.rect(ov, exX, exY, exW, exH, 0x000000, 0.001, 33, "credits_exit_hit")
      if exHit then
        exHit:on("enter", function()
          if exBg and exBg.alive then
            exBg.image = string.format("color:%06x", th.bgHover)
          end
          if exLbl then
            exLbl.setColor(th.gold)
          end
        end)
        exHit:on("leave", function()
          if exBg and exBg.alive then
            exBg.image = string.format("color:%06x", th.bg)
          end
          if exLbl then
            exLbl.setColor(th.textBright)
          end
        end)
        exHit:on("click", function()
          widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
          controller.closeCredits()
        end)
      end
    end
  end

  return true
end

function controller.closeCredits()
  if not s or not s.creditsOpen then
    return false
  end
  s.creditsOpen = false
  s.prevCreditsOffset = nil
  s.creditsRowPool = nil

  if game.stopCredits then
    game.stopCredits()
  end

  if s.nativeCreditsSurface and s.nativeCreditsSurface.alive then
    s.nativeCreditsSurface.surface = nil
  end
  s.nativeCreditsSurface = nil
  s.fallbackCreditsSurface = nil

  local creditsMovie = s.mainMenu and s.mainMenu.alive and s.mainMenu:child("ShowCreditsMovie") or nil
  if creditsMovie and creditsMovie.alive then
    creditsMovie:gotoAndStop("_hide")
    creditsMovie.visible = false
  end

  if s.creditsOverlay and s.creditsOverlay.alive then
    s.creditsOverlay:remove()
  end
  s.creditsOverlay = nil

  if s.hudContainer and s.hudContainer.alive then
    s.hudContainer.visible = true
  end
  return true
end

-- --- Public Test & Navigation Helpers --------------------------------------------------------------

function controller.expandNav(navName)
  if not s or not s.navEntries then
    return false
  end

  if navName == nil or navName == "" then
    for _, entry in ipairs(s.navEntries) do
      if not entry.directButton and entry.expanded then
        collapseEntry(entry)
      end
    end
    s.activeNav = nil
    return true
  end

  local target = s.navByName[navName] or s.navAliases[string.lower(tostring(navName))]
  if not target then
    return false
  end
  if target.disabled then
    return false
  end
  if target.directButton then
    for _, entry in ipairs(s.navEntries) do
      if not entry.directButton and entry.expanded then
        collapseEntry(entry)
      end
    end
    s.activeNav = nil
    return true
  end

  for _, entry in ipairs(s.navEntries) do
    if entry ~= target and not entry.directButton and entry.expanded then
      collapseEntry(entry)
    end
  end

  local ok = mountSubMenuForEntry(target)
  s.activeNav = ok and target.name or nil
  return ok
end

function controller.refreshProfile()
  if not s then
    return false
  end
  updateProfileAndVersion()
  -- Re-sync open submenu so Continue Campaign reflects the newly selected profile's progress
  if s.activeNav and s.navByName[s.activeNav] then
    mountSubMenuForEntry(s.navByName[s.activeNav])
  end
  return true
end

function controller.activeNav()
  return s and s.activeNav or nil
end

function controller.creditsOpen()
  return s ~= nil and s.creditsOpen == true
end

function controller.difficultyOpen()
  return s ~= nil and s.difficultyOpen == true
end

-- --- 4-Step MainMenu Unlock & Lifecycle ------------------------------------------------------------

local function unlockMainMenu(screen)
  -- Hide off-stage AptZombieClass debug clip so widescreen viewports never show magenta debug text
  for _, rootChild in ipairs(screen:children()) do
    if rootChild.name ~= "MainMenu" then
      rootChild.visible = false
      rootChild.enabled = false
    end
  end

  local mainMenu = screen:child("MainMenu")
  if not mainMenu or not mainMenu.alive then
    return nil
  end
  mainMenu.visible = true
  mainMenu.alpha = 1.0

  -- Step 1: Advance MainMenu through "_active" to settled frame 20
  mainMenu:gotoAndStop("_active")
  mainMenu:gotoAndStop(mainMenu.frames or 20)

  -- Hide 3D ShellEarth View3D authoring placeholder so the full-screen MainMenu background shows cleanly
  local globe = mainMenu:child("Globe")
  if globe and globe.alive then
    globe:gotoAndStop(1)
    globe.visible = false
  end

  -- Step 2: Settle GlobeReveal to final frame 36 (removes black curtain clips)
  local globeReveal = mainMenu:child("GlobeReveal")
  if globeReveal and globeReveal.alive then
    globeReveal:gotoAndStop(globeReveal.frames or 36)
  end

  -- Step 3: Settle BgReveal to final frame 26 (removes black curtain clip)
  local bgReveal = mainMenu:child("BgReveal")
  if bgReveal and bgReveal.alive then
    bgReveal:gotoAndStop(bgReveal.frames or 26)
  end

  -- Step 4: Settle Menu to frame 50 (CRITICAL: unmasks depth-1 scaleY=0.016->12.141 & removes intro click guard)
  local menu = mainMenu:child("Menu")
  if menu and menu.alive then
    menu:gotoAndStop(menu.frames or 50)
    for _, mc in ipairs(menu:children()) do
      if mc.kind == "movieclip" and mc:child("Logo") then
        mc:gotoAndStop(1)
      elseif mc.kind == "button" then
        mc.visible = false
        mc.enabled = false
      end
    end
  end

  -- Clean up auxiliary MainMenu layers, click blockers, and modal parks
  local bgMovieOn = false
  for _, child in ipairs(mainMenu:children()) do
    local nm = child.name or ""
    if child.kind == "button" then
      -- Top-left debug EscapeKeyPressed / ResetResolution button (d=1069 KW / d=1064 CC3)
      child.visible = false
      child.enabled = false
    elseif nm == "MovieLoop" then
      -- CC3 MainMenu background video (data\movies\mainmenu.vp6 mounted onto TiberimFieldMovie behind the satellite Earth cutout)
      child:gotoAndStop(1)
      local tibMovie = (not widgets.isKW()) and child:child("TiberimFieldMovie") or nil
      if tibMovie and tibMovie.alive and game.playMovie and game.playMovie("MainMenu") then
        child.visible = true
        tibMovie.visible = true
        tibMovie.surface = "movie"
        bgMovieOn = true
        if s then
          s.bgMovieClip = tibMovie
          s.bgMovieActive = true
        end
      else
        child.visible = false
      end
    elseif not widgets.isKW() and nm == "" and tonumber(child.depth) == 5 and bgMovieOn then
      -- Hide depth-5 solid black curtain above depth-1 MovieLoop so mainmenu.vp6 shines through depth-7 Earth cutout
      child.visible = false
    elseif nm == "WhiteStreaks" then
      child:gotoAndStop(1)
    elseif nm == "DifficultyMenu" then
      child:gotoAndStop("_hide")
      child.visible = false
    elseif nm == "ShowCreditsMovie" then
      child:gotoAndStop("_hide")
      child.visible = false
    elseif nm == "AlienReveal" or nm == "WaitForClick" or nm == "MaskClick" then
      child.visible = false
      child.enabled = false
    elseif child.kind == "movieclip" and (child:child("WaitForClick") or child:child("MaskClick")) then
      -- Unnamed AlienReveal intro click-blocker wrapper (d=1071 KW char#368 / d=1066 CC3 char#272)
      local wfc = child:child("WaitForClick")
      if wfc then
        wfc.visible = false
        wfc.enabled = false
      end
      local mc = child:child("MaskClick")
      if mc then
        mc.visible = false
        mc.enabled = false
      end
      child:gotoAndStop("_normal")
      child.visible = false
      child.enabled = false
    end
  end

  return mainMenu
end

function controller.onShow(screen)
  s = {
    screen = screen,
    mainMenu = nil,
    activeNav = nil,
    creditsOpen = false,
    difficultyOpen = false,
    navEntries = {},
    navByName = {},
    navAliases = {},
  }

  local mainMenu = unlockMainMenu(screen)
  s.mainMenu = mainMenu

  local menu = mainMenu and mainMenu:child("Menu") or nil
  local bttns = menu and menu:child("Bttns") or nil
  if bttns then
    wireNavigation(bttns)
  end

  buildHudBadges(screen, mainMenu)
  updateProfileAndVersion()
  shell.ensureMusic()
end

function controller.onUpdate(_, ms)
  if not s then
    return
  end
  if s.bgMovieActive and not s.creditsOpen and game.movie and game.playMovie then
    local mv = game.movie()
    if mv and mv.ended then
      game.playMovie("MainMenu")
    end
  end
  if not s.creditsOpen then
    return
  end
  local dtSec = (tonumber(ms) or 0) / 1000.0
  if type(game.creditsLines) == "function" then
    if dtSec > 0 and game.scrollCredits then
      game.scrollCredits(dtSec)
    end
    refreshPooledCreditsLines()
    return
  end

  -- Native RA3Profile::drawCredits scrolls automatically by wall-clock GetTickCount() during live rendering;
  -- if synthetic/headless ui.update(ms) steps time faster than wall-clock, advance scrollCredits here so
  -- deterministic snapshot tests observe the exact scroll progression.
  if dtSec > 0 and game.credits and game.scrollCredits then
    local c = game.credits()
    if c and c.active then
      local speed = tonumber(c.speed) or 60.0
      local expected = dtSec * speed
      local prev = s.prevCreditsOffset
      local actual = (prev ~= nil) and math.abs((tonumber(c.offset) or 0) - prev) or expected
      if prev ~= nil and actual < expected * 0.25 then
        local delta = expected - actual
        game.scrollCredits(c.scrollDown and -delta or delta)
        c = game.credits() or c
      end
      s.prevCreditsOffset = tonumber(c.offset) or prev
    end
  end
end

function controller.onKey(_, key, down)
  if not down or not s then
    return false
  end
  if key == "ESC" or key == "ESCAPE" then
    if s.creditsOpen then
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      controller.closeCredits()
      return true
    end
    if s.difficultyOpen then
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      controller.closeDifficulty()
      return true
    end
    if s.activeNav ~= nil then
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      controller.expandNav(nil)
      return true
    end
    openQuitConfirm()
    return true
  end
  return false
end

function controller.onHide()
  if s then
    if s.creditsOpen and game.stopCredits then
      game.stopCredits()
    end
    if s.nativeCreditsSurface and s.nativeCreditsSurface.alive then
      s.nativeCreditsSurface.surface = nil
    end
    if s.bgMovieClip and s.bgMovieClip.alive then
      s.bgMovieClip.surface = nil
    end
    if s.bgMovieActive and game.stopMovie then
      game.stopMovie()
    end
  end
  s = nil
end

return controller
