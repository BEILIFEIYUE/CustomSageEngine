-- cnc3/loadscreen.lua -- Unified C&C3: Tiberium Wars ("cc3") & Kane's Wrath ("kw") loading screen controller.
--
-- Handles all 3 APT loading manifests:
--   1. "loadscreen"         : Multiplayer / Skirmish 8-slot loading table (25-segment pip bars, faction icons & colors, map preview)
--   2. "loadscreenimage"    : Fullscreen artwork loading screen (title, BackgroundImage, 70-segment pip bar)
--   3. "loadscreencampaign" : Campaign mission loading screen (mission title, loadScreenText lore, loadScreenImage portrait,
--                             70-segment pip bar, flasher, and StartGame button)

local ui = require("ui")
local widgets = require("cnc3.widgets")

local loadscreen = {}

local s = nil

local DEBUG_STRINGS = {
  ["AptZombieClass"] = true,
  ["Campaign Stub"] = true,
}

local FACTION_LOGOS = {
  GDI          = { kw = "GDILogo",   cc3 = "MG_HUDLogo_LG_GDI.tga",   label = "$INI:FactionGDI",          fallback = "GDI" },
  SteelTalons  = { kw = "STLogo",    cc3 = "MG_HUDLogo_LG_GDI.tga",   label = "$INI:FactionSteelTalons",  fallback = "Steel Talons" },
  ZOCOM        = { kw = "ZocomLogo", cc3 = "MG_HUDLogo_LG_GDI.tga",   label = "$INI:FactionZOCOM",        fallback = "ZOCOM" },
  NOD          = { kw = "NodLogo",   cc3 = "MG_HUDLogo_LG_NOD.tga",   label = "$INI:FactionNOD",          fallback = "Nod" },
  Nod          = { kw = "NodLogo",   cc3 = "MG_HUDLogo_LG_NOD.tga",   label = "$INI:FactionNOD",          fallback = "Nod" },
  BlackHand    = { kw = "BHLogo",    cc3 = "MG_HUDLogo_LG_NOD.tga",   label = "$INI:FactionBlackHand",    fallback = "Black Hand" },
  MarkedOfKane = { kw = "MKLogo",    cc3 = "MG_HUDLogo_LG_NOD.tga",   label = "$INI:FactionMarkedOfKane", fallback = "Marked of Kane" },
  Alien        = { kw = "AlienLogo", cc3 = "MG_HUDLogo_LG_Scrin.tga", label = "$INI:FactionAlien",        fallback = "Scrin" },
  Reaper17     = { kw = "17Logo",    cc3 = "MG_HUDLogo_LG_Scrin.tga", label = "$INI:FactionReaper17",     fallback = "Reaper-17" },
  Traveler59   = { kw = "59Logo",    cc3 = "MG_HUDLogo_LG_Scrin.tga", label = "$INI:FactionTraveler59",   fallback = "Traveler-59" },
  Observer     = { kw = nil,         cc3 = nil,                       label = "$INI:FactionObserver",     fallback = "Observer" },
  Random       = { kw = nil,         cc3 = nil,                       label = "$GUI:Random",              fallback = "Random" },
}

local DEFAULT_COLORS = {
  0xFCE953, -- Gold
  0xD50000, -- Red
  0x2B2BB3, -- Blue
  0x00A744, -- Green
  0xFD7602, -- Orange
  0x04DAFA, -- SkyBlue
  0x8301FC, -- Purple
  0xFB7FD3, -- Pink
}

local function hideDebugClips(clip, depth)
  if not clip or not clip.alive or (depth or 0) > 5 then
    return
  end
  if clip.kind == "text" then
    local t = tostring(clip.text or ""):gsub("[\r\n]+$", "")
    if DEBUG_STRINGS[t] then
      clip.visible = false
    end
    return
  end
  if clip.kind == "movieclip" then
    for _, c in ipairs(clip:children()) do
      local tf = (c.kind == "text" and c) or (c.kind == "movieclip" and #c:children() == 1 and c:children()[1])
      if tf and tf.kind == "text" then
        local t = tostring(tf.text or ""):gsub("[\r\n]+$", "")
        if DEBUG_STRINGS[t] then
          c.visible = false
        end
      end
      hideDebugClips(c, (depth or 0) + 1)
    end
  end
end

local function findDescendant(clip, wantName, maxDepth)
  if not clip or not clip.alive or clip.kind ~= "movieclip" then
    return nil
  end
  local direct = clip:child(wantName)
  if direct then
    return direct
  end
  local limit = maxDepth or 5
  if limit <= 1 then
    return nil
  end
  local wantLower = string.lower(wantName)
  for _, c in ipairs(clip:children()) do
    if string.lower(c.name or "") == wantLower then
      return c
    end
    if c.kind == "movieclip" then
      local found = findDescendant(c, wantName, limit - 1)
      if found then
        return found
      end
    end
  end
  return nil
end

local function findSegmentedBar(parent, maxDepth)
  if not parent or not parent.alive or parent.kind ~= "movieclip" then
    return nil
  end
  if parent:child("ProgressFull") and parent:child("ProgressEmpty") then
    return parent
  end
  local limit = maxDepth or 4
  if limit <= 0 then
    return nil
  end
  for _, c in ipairs(parent:children()) do
    if c.kind == "movieclip" then
      local found = findSegmentedBar(c, limit - 1)
      if found then
        return found
      end
    end
  end
  return nil
end

local function buildSegmentedBar(barClip, numSegments, spacingX)
  if not barClip or not barClip.alive then
    return nil
  end
  local fullTpl = barClip:child("ProgressFull")
  local emptyTpl = barClip:child("ProgressEmpty")
  if not fullTpl or not emptyTpl then
    return nil
  end
  local baseX = emptyTpl.x or -352
  local stepX = spacingX or 11
  fullTpl.visible = false
  emptyTpl.visible = false

  local empties = {}
  local fulls = {}
  for seg = 1, numSegments do
    local e = emptyTpl:duplicate("ProgressEmpty_" .. tostring(seg), 100 + seg)
    if e then
      e.x = baseX + seg * stepX
      e.visible = true
      empties[seg] = e
    end
    local f = fullTpl:duplicate("ProgressFull_" .. tostring(seg), 300 + seg)
    if f then
      f.x = baseX + seg * stepX
      f.visible = false
      fulls[seg] = f
    end
  end

  local handle = {
    clip = barClip,
    count = numSegments,
    empties = empties,
    fulls = fulls,
    lastFilled = -1,
  }

  function handle:setPercent(pct)
    if not barClip.alive then
      return
    end
    local clamped = math.max(0, math.min(100, tonumber(pct) or 0))
    local filled = math.floor(numSegments * clamped / 100.0 + 0.5)
    if filled == self.lastFilled then
      return
    end
    self.lastFilled = filled
    for seg = 1, numSegments do
      local f = self.fulls[seg]
      if f and f.alive then
        f.visible = (seg <= filled)
      end
    end
  end

  return handle
end

local function canonicalSide(rawSide)
  local clean = tostring(rawSide or ""):gsub("^Faction", "")
  if clean == "" then
    return "GDI"
  end
  for k in pairs(FACTION_LOGOS) do
    if string.lower(k) == string.lower(clean) then
      return k
    end
  end
  if string.lower(clean) == "scrin" then
    return "Alien"
  end
  return clean
end

local function localizedFactionLabel(side, rawLabel)
  if rawLabel and rawLabel ~= "" and not rawLabel:find("^%$") and not rawLabel:find(":") then
    return rawLabel
  end
  if rawLabel and rawLabel ~= "" then
    local tr = widgets.str(rawLabel, nil)
    if tr and tr ~= "" then
      return tr
    end
  end
  local cside = canonicalSide(side)
  local meta = FACTION_LOGOS[cside]
  if meta then
    return widgets.str(meta.label, meta.fallback)
  end
  return tostring(rawLabel or side or "")
end

local function lookupCampaignMissionMeta(faction, missionIdx)
  local list = (game.campaigns and game.campaigns()) or {}
  if #list == 0 then
    return nil, nil
  end
  local chosenFaction = nil
  if faction and faction ~= "" then
    for _, cf in ipairs(list) do
      if string.lower(cf.faction or "") == string.lower(faction) then
        chosenFaction = cf
        break
      end
    end
  end
  if not chosenFaction then
    chosenFaction = list[1]
  end
  local missions = chosenFaction and chosenFaction.missions or {}
  local wantIdx = tonumber(missionIdx) or 1
  for _, m in ipairs(missions) do
    if tonumber(m.index) == wantIdx then
      return chosenFaction, m
    end
  end
  return chosenFaction, missions[1]
end

local function resolveImageSpec(raw)
  if not raw or raw == "" then
    return nil
  end
  local str = tostring(raw)
  if str:find("^file:") or str:find("^color:") then
    return str
  end
  if str:find("[/\\]") or str:lower():match("%.[td][gd][as]$") or str:lower():match("%.png$") or str:lower():match("%.jpg$") then
    if str:find("[/\\]") then
      return "file:" .. str
    end
  end
  return str
end

local function gatherLoadData()
  if not s then
    return {}
  end
  local args = s.args or {}
  local live = (game.loadInfo and game.loadInfo()) or nil
  local cm = (game.campaignMission and game.campaignMission()) or nil
  local cstate = (game.campaignState and game.campaignState()) or {}
  local kw = widgets.isKW()

  local out = {
    hasLive = live ~= nil,
    campaign = (args.campaign ~= nil and args.campaign)
      or (live and live.campaign)
      or (cm and (cm.active or cm.wasCampaign))
      or (s.mode == "campaign"),
    faction = args.faction or (live and live.faction) or (cm and cm.faction ~= "" and cm.faction) or cstate.faction or (kw and "NOD" or "GDI"),
    mission = tonumber(args.mission or (live and live.mission) or (cm and cm.mission and cm.mission > 0 and cm.mission) or cstate.mission) or 1,
    difficulty = args.difficulty or (live and live.difficulty) or (cm and cm.difficulty ~= "" and cm.difficulty) or cstate.difficulty or "medium",
    map = args.map or args.title or (live and live.map) or nil,
    preview = args.preview or (live and live.preview) or nil,
    image = args.loadScreenImage or args.image or (live and (live.loadScreenImage or live.image or live.commander)) or nil,
    text = args.loadScreenText or args.text or (live and (live.loadScreenText or live.summary)) or nil,
    players = args.players or (live and live.players) or nil,
    progress = tonumber(args.progress),
  }

  if s.mode == "campaign" or out.campaign then
    local cf, m = lookupCampaignMissionMeta(out.faction, out.mission)
    if cf and (not out.faction or out.faction == "") then
      out.faction = cf.faction
    end
    if m then
      if not out.map or out.map == "" then
        out.map = widgets.str(m.displayNameKey, m.displayName ~= "" and m.displayName or m.title)
      end
      if not out.text or out.text == "" then
        local lt = widgets.str(m.loadScreenTextKey, m.loadScreenText)
        if not lt or lt == "" then
          lt = widgets.str(m.briefingTextKey, m.briefingText)
        end
        if (not lt or lt == "") and m.objectives and #m.objectives > 0 then
          lt = table.concat(m.objectives, "\n")
        end
        out.text = lt
      end
      if not out.image or out.image == "" then
        out.image = (m.loadScreenImage and m.loadScreenImage ~= "" and m.loadScreenImage)
          or (m.overviewBackground and m.overviewBackground ~= "" and m.overviewBackground)
          or (m.mapPreview and m.mapPreview ~= "" and ("file:" .. m.mapPreview))
          or nil
      end
      if not out.preview and m.mapPreview and m.mapPreview ~= "" then
        out.preview = m.mapPreview
      end
    end
  end

  if (not out.map or out.map == "") or (not out.preview and s.mode == "mp") then
    local maps = (game.maps and game.maps()) or {}
    local firstMap = maps[1]
    if firstMap then
      if not out.map or out.map == "" then
        out.map = firstMap.title or firstMap.name or widgets.str("$Loading", "LOADING")
      end
      if not out.preview and firstMap.preview and firstMap.preview ~= "" then
        out.preview = firstMap.preview
      end
    elseif not out.map or out.map == "" then
      out.map = widgets.str("$Loading", "LOADING")
    end
  end

  if not out.players or #out.players == 0 then
    local profileName = (game.currentProfile and game.currentProfile()) or "Commander"
    if profileName == "" then
      profileName = "Commander"
    end
    local basePct = out.progress or (out.hasLive and 0 or 72)
    if kw then
      out.players = {
        { slot = 1, name = profileName, team = 1, side = "NOD", faction = localizedFactionLabel("NOD"), color = DEFAULT_COLORS[2], progress = basePct, human = true, ["local"] = true },
        { slot = 2, name = widgets.str("$GUI:HardAI", "Hard AI"), team = 2, side = "SteelTalons", faction = localizedFactionLabel("SteelTalons"), color = DEFAULT_COLORS[1], progress = math.min(100, basePct + 8), human = false },
      }
    else
      out.players = {
        { slot = 1, name = profileName, team = 1, side = "GDI", faction = localizedFactionLabel("GDI"), color = DEFAULT_COLORS[1], progress = basePct, human = true, ["local"] = true },
        { slot = 2, name = widgets.str("$GUI:HardAI", "Hard AI"), team = 2, side = "NOD", faction = localizedFactionLabel("NOD"), color = DEFAULT_COLORS[2], progress = math.min(100, basePct + 8), human = false },
      }
    end
  end

  if out.progress == nil then
    local sum, cnt = 0, 0
    for _, p in ipairs(out.players) do
      sum = sum + (tonumber(p.progress) or 0)
      cnt = cnt + 1
    end
    if cnt > 0 and (out.hasLive or args.players) then
      out.progress = math.floor(sum / cnt + 0.5)
    else
      out.progress = (s.mode == "campaign" and not out.hasLive) and 100 or 72
    end
  end

  return out
end

-- --- Mode 1: Multiplayer / Skirmish 8-player loadscreen --------------------------------------------

local function setupMpLoadScreen(screen)
  if (screen.frames or 1) >= 11 then
    screen:gotoAndStop(11)
  end
  hideDebugClips(screen, 0)

  local pageTitle = screen:child("pageTitle")
  local textAnim = screen:child("textAnim")
  local diffBanner = screen:child("Difficulty")
  if diffBanner then
    diffBanner.visible = false
  end

  if textAnim then
    local pHdr = findDescendant(textAnim, "Players", 4)
    local tHdr = findDescendant(textAnim, "Team", 4)
    local aHdr = findDescendant(textAnim, "Army", 4)
    local gHdr = findDescendant(textAnim, "Progress", 4)
    widgets.setText(pHdr, widgets.str("$GUI:PlayerName", "PLAYER"), { shadow = true })
    widgets.setText(tHdr, widgets.str("$GUI:TeamNumber", "TEAM"), { shadow = true })
    widgets.setText(aHdr, widgets.str("$GUI:ArmyName", "ARMY"), { shadow = true })
    widgets.setText(gHdr, widgets.str("$GUI:PlayerProgress", "PROGRESS"), { shadow = true })
  end

  -- Map preview frame in the open header band (y = 82..234, centered between pageTitle and column headers)
  local th = widgets.theme()
  local previewFrame = widgets.container(screen, "mpPreviewBox", 442, 84, 19000)
  local previewImg = nil
  local previewSub = nil
  if previewFrame then
    widgets.rect(previewFrame, -3, -3, 146, 146, th.bg, 0.92, 1)
    previewImg = widgets.rect(previewFrame, 0, 0, 140, 140, th.bgAlt, 1.0, 2, "mapPreview")
    widgets.drawBorder(previewFrame, -3, -3, 146, 146, th.border, 1.4)
    widgets.drawBorder(previewFrame, 0, 0, 140, 140, th.gold, 1.0)
    previewSub = widgets.label(previewFrame, "", 0, 146, {
      size = 13,
      color = th.gold,
      shadow = true,
      maxChars = 36,
    })
  end

  local uiClip = screen:child("UIClip")
  local rows = {}
  if uiClip then
    for i = 0, 7 do
      local idx = tostring(i)
      local pnWrap = uiClip:find("PlayerName." .. idx)
      if pnWrap and not s.shiftedNames then
        -- Native TheString edittext is 45px wide center-aligned; shift +46px so names center cleanly under Players column
        pnWrap.x = (pnWrap.x or 0) + 46
      end
      local pnTf = widgets.findText(pnWrap, 4)
      local tnTf = widgets.findText(uiClip:find("TeamNumber." .. idx), 4)
      local anTf = widgets.findText(uiClip:find("ArmyName." .. idx), 4)
      local lvlClip = uiClip:find("Level." .. idx)
      local barWrap = uiClip:find("ProgressBars.Bar" .. idx)
      local barText = barWrap and widgets.findText(barWrap:child("Text"), 2) or nil
      local segBar = barWrap and buildSegmentedBar(barWrap:child("Bar"), 25, 11) or nil

      -- Attach a crisp player color swatch & faction badge container alongside Level.<i>
      local rowY = 18.7 + i * 33.9
      local badgeBox = widgets.container(uiClip, "rowBadge_" .. idx, -326, rowY - 2, 19100 + i * 4)
      local swatch = badgeBox and widgets.rect(badgeBox, 0, 2, 8, 22, th.accent, 1.0, 1) or nil
      local facIconClip = nil
      if badgeBox then
        facIconClip = badgeBox:attach("factionicons:FactionIcons", "facIcon", 2)
          or badgeBox:attach("inteldatabase:IntelDatabaseClass", nil, 2)
        if facIconClip and facIconClip.name ~= "facIcon" then
          facIconClip:remove()
          facIconClip = nil
        end
      end
      local tagLbl = badgeBox and widgets.label(badgeBox, "", 13, 4, {
        size = 11,
        color = th.gold,
        outline = true,
      }) or nil

      rows[i + 1] = {
        slot = i + 1,
        pnWrap = pnWrap,
        pnTf = pnTf,
        tnTf = tnTf,
        anTf = anTf,
        lvlClip = lvlClip,
        barWrap = barWrap,
        barText = barText,
        segBar = segBar,
        badgeBox = badgeBox,
        swatch = swatch,
        facIconClip = facIconClip,
        tagLbl = tagLbl,
      }
    end
    s.shiftedNames = true
  end

  s.pageTitle = pageTitle
  s.previewFrame = previewFrame
  s.previewImg = previewImg
  s.previewSub = previewSub
  s.mpRows = rows
end

local function refreshMpLoadScreen(data)
  if s.pageTitle then
    widgets.setText(s.pageTitle, tostring(data.map or widgets.str("$Loading", "LOADING")), { shadow = true })
  end
  if s.previewImg and s.previewImg.alive then
    if data.preview and data.preview ~= "" then
      local want = data.preview:find("^file:") and data.preview or ("file:" .. data.preview)
      if s.previewImg.image ~= want then
        s.previewImg.imageFits = true
        s.previewImg.image = want
      end
      if s.previewFrame and s.previewFrame.alive then
        s.previewFrame.visible = true
      end
    elseif data.image and data.image ~= "" then
      local want = resolveImageSpec(data.image)
      if want and s.previewImg.image ~= want then
        s.previewImg.imageFits = true
        s.previewImg.image = want
      end
    end
  end
  if s.previewSub then
    s.previewSub.setText("")
  end

  s.shownRows = {}
  local players = data.players or {}
  for i = 1, 8 do
    local r = s.mpRows and s.mpRows[i]
    local p = players[i]
    if r then
      if p then
        local cside = canonicalSide(p.side or p.faction)
        local finfo = widgets.factionInfo(cside)
        local pcol = tonumber(p.color) or finfo.color or DEFAULT_COLORS[((i - 1) % #DEFAULT_COLORS) + 1]
        pcol = pcol & 0xFFFFFF
        local teamStr = (tonumber(p.team) and tonumber(p.team) > 0) and tostring(p.team) or "-"
        local facStr = localizedFactionLabel(cside, p.faction)
        local pct = math.max(0, math.min(100, math.floor((tonumber(p.progress) or tonumber(data.progress) or 0) + 0.5)))

        if r.pnTf then
          r.pnTf.visible = true
          r.pnTf.textColor = pcol
          r.pnTf.text = tostring(p.name or ("Player " .. tostring(i))) .. "&DropShadow"
        end
        if r.tnTf then
          r.tnTf.visible = true
          r.tnTf.textColor = pcol
          r.tnTf.text = teamStr .. "&DropShadow"
        end
        if r.anTf then
          r.anTf.visible = true
          r.anTf.textColor = pcol
          r.anTf.text = facStr .. "&DropShadow"
        end

        -- Apply faction icon via widgets.applyFactionIcon + RenderImage texture fallback + color swatch
        local iconApplied = false
        if r.facIconClip then
          iconApplied = widgets.applyFactionIcon(r.facIconClip, cside)
        end
        if r.lvlClip and r.lvlClip.alive then
          local meta = FACTION_LOGOS[cside]
          local tex = meta and (widgets.isKW() and meta.kw or meta.cc3) or nil
          if not iconApplied and widgets.applyFactionIcon(r.lvlClip, cside) then
            iconApplied = true
          elseif tex then
            r.lvlClip.visible = true
            r.lvlClip.imageFits = true
            r.lvlClip.image = tex
            iconApplied = true
          else
            r.lvlClip.visible = false
          end
        end
        if r.badgeBox and r.badgeBox.alive then
          r.badgeBox.visible = true
        end
        if r.swatch and r.swatch.alive then
          r.swatch.visible = true
          r.swatch.image = string.format("color:%06x", pcol)
          r.swatch.imageFits = true
        end
        if r.tagLbl then
          r.tagLbl.setColor(finfo.color or pcol)
          r.tagLbl.setText(not iconApplied and (finfo.tag or cside:sub(1, 3):upper()) or "")
        end

        if r.barWrap and r.barWrap.alive then
          r.barWrap.visible = true
        end
        if r.barText then
          r.barText.visible = true
          r.barText.text = tostring(pct) .. "%&DropShadow"
        end
        if r.segBar then
          r.segBar:setPercent(pct)
        end

        s.shownRows[#s.shownRows + 1] = {
          player = p.name,
          team = teamStr,
          faction = facStr,
          side = cside,
          color = pcol,
          progress = pct,
        }
      else
        if r.pnTf then r.pnTf.text = "" end
        if r.tnTf then r.tnTf.text = "" end
        if r.anTf then r.anTf.text = "" end
        if r.lvlClip and r.lvlClip.alive then r.lvlClip.visible = false end
        if r.badgeBox and r.badgeBox.alive then r.badgeBox.visible = false end
        if r.barWrap and r.barWrap.alive then r.barWrap.visible = false end
      end
    end
  end
end

-- --- Mode 2: Fullscreen artwork loadscreenimage ----------------------------------------------------

local function setupImageLoadScreen(screen)
  hideDebugClips(screen, 0)
  local root = screen:child("LoadScreenImage") or screen
  if root ~= screen and (root.frames or 1) >= 1 then
    root:gotoAndStop(1)
  end
  local scr = root:child("Screen") or root
  local bg = scr:child("BackgroundImage")
  local loadingTf = scr:child("LoadingString")

  -- Find the top title text clip (the non-LoadingString text descendant in Screen)
  local titleTf = nil
  for _, c in ipairs(scr:children()) do
    if c ~= loadingTf and c ~= bg then
      local tf = widgets.findText(c, 3)
      if tf and tf ~= loadingTf then
        titleTf = tf
        break
      end
    end
  end

  local barClip = findSegmentedBar(scr, 3)
  s.imgBg = bg
  s.imgTitleTf = titleTf
  s.imgLoadingTf = loadingTf
  s.imgBar = buildSegmentedBar(barClip, 70, 11)
end

local function refreshImageLoadScreen(data)
  local pct = math.max(0, math.min(100, math.floor((tonumber(data.progress) or 0) + 0.5)))
  if s.imgTitleTf and s.imgTitleTf.alive then
    local ttl = data.map or widgets.str("$LoadScreenTitle", widgets.str("$Loading", "LOADING"))
    s.imgTitleTf.text = tostring(ttl) .. "&DropShadow"
  end
  if s.imgBg and s.imgBg.alive then
    local spec = resolveImageSpec(data.image or (data.preview and ("file:" .. data.preview)) or nil)
    if spec and s.imgBg.image ~= spec then
      s.imgBg.imageFits = true
      s.imgBg.image = spec
    end
  end
  if s.imgLoadingTf and s.imgLoadingTf.alive then
    local base = pct >= 100
      and widgets.str("$LoadComplete", "LOAD COMPLETE")
      or widgets.str("$APT:LoadingDotDotDot", "Loading...")
    s.imgLoadingTf.text = string.format("%s (%d%%)&DropShadow", base, pct)
  end
  if s.imgBar then
    s.imgBar:setPercent(pct)
  end
end

-- --- Mode 3: Campaign briefing loadscreencampaign --------------------------------------------------

local function setupCampaignLoadScreen(screen)
  hideDebugClips(screen, 0)
  local root = screen:child("LoadScreenCampaign") or screen
  if root ~= screen and (root.frames or 1) >= 1 then
    root:gotoAndStop(1)
  end
  local scr = root:child("Screen") or root
  local bg = scr:child("BackgroundImage")
  local loadingTf = scr:child("LoadingString")
  local flasher = scr:child("flasher")
  if flasher then
    flasher:gotoAndStop("_off")
  end

  -- Locate MissionName (header text) and LoadScreenText (multiline body text)
  local missionTf, loreTf = nil, nil
  for _, c in ipairs(scr:children()) do
    if c ~= loadingTf and c ~= bg and c ~= flasher then
      local tf = widgets.findText(c, 3)
      if tf and tf ~= loadingTf then
        local raw = tostring(tf.text or "")
        if raw:find("LoadScreenText") or (c.kind == "text" and (c.y or 0) > 120) then
          loreTf = tf
        elseif not missionTf then
          missionTf = tf
        elseif not loreTf then
          loreTf = tf
        end
      end
    end
  end

  local barClip = findSegmentedBar(scr, 3)
  local startClip = findDescendant(scr, "StartGame", 3)
  local startBtn = nil
  if startClip then
    startBtn = widgets.button(startClip, widgets.str("$Play", "START MISSION"), function()
      if not s then
        return
      end
      if s.args and type(s.args.onStart) == "function" then
        s.args.onStart()
        return
      end
      local d = s.lastData or {}
      if game.mode and game.mode() == "shell" and d.faction and d.mission and game.startCampaignMission then
        game.startCampaignMission(d.faction, d.mission, d.difficulty or "medium")
        return
      end
      if root ~= screen and root.alive then
        root:gotoAndPlay("_fadeOut")
      end
    end, { enabled = false, visible = true })
  end

  s.campRoot = root
  s.campBg = bg
  s.campMissionTf = missionTf
  s.campLoreTf = loreTf
  s.campLoadingTf = loadingTf
  s.campFlasher = flasher
  s.campBar = buildSegmentedBar(barClip, 70, 11)
  s.campStartBtn = startBtn
  s.campReady = false
end

local function refreshCampaignLoadScreen(data)
  local pct = math.max(0, math.min(100, math.floor((tonumber(data.progress) or 0) + 0.5)))
  if s.campMissionTf and s.campMissionTf.alive then
    local title = data.map or widgets.str("$MissionName", "CAMPAIGN MISSION")
    s.campMissionTf.text = tostring(title) .. "&DropShadow"
  end
  if s.campLoreTf and s.campLoreTf.alive then
    local body = data.text or ""
    s.campLoreTf.text = tostring(body)
  end
  if s.campBg and s.campBg.alive then
    local spec = resolveImageSpec(data.image or (data.preview and ("file:" .. data.preview)) or nil)
    if spec and s.campBg.image ~= spec then
      s.campBg.imageFits = true
      s.campBg.image = spec
    end
  end
  if s.campBar then
    s.campBar:setPercent(pct)
  end

  local ready = (pct >= 100) or (game.mode and game.mode() == "shell" and not data.hasLive)
  if s.campLoadingTf and s.campLoadingTf.alive then
    if ready then
      s.campLoadingTf.visible = false
    else
      s.campLoadingTf.visible = true
      s.campLoadingTf.text = string.format("%s (%d%%)&DropShadow",
        widgets.str("$APT:LoadingDotDotDot", "Loading..."), pct)
    end
  end
  if s.campStartBtn then
    s.campStartBtn.setEnabled(ready)
  end
  if ready and not s.campReady then
    s.campReady = true
    if s.campFlasher and s.campFlasher.alive then
      s.campFlasher:gotoAndPlay("_on")
    end
  end
end

-- --- Lifecycle & Public API ------------------------------------------------------------------------

local function refreshAll()
  if not s or not s.screen or not s.screen.alive then
    return
  end
  local data = gatherLoadData()
  s.lastData = data
  if s.mode == "campaign" then
    refreshCampaignLoadScreen(data)
  elseif s.mode == "image" then
    refreshImageLoadScreen(data)
  else
    refreshMpLoadScreen(data)
  end
end

function loadscreen.onShow(screen, args)
  local sname = string.lower((screen and screen.screen) or "")
  local mode = "mp"
  if sname == "loadscreencampaign" or (args and args.screenMode == "campaign") then
    mode = "campaign"
  elseif sname == "loadscreenimage" or (args and args.screenMode == "image") then
    mode = "image"
  end

  s = {
    screen = screen,
    sname = sname,
    mode = mode,
    args = type(args) == "table" and args or {},
    shownRows = {},
    accumMs = 0,
  }

  local shell = require("cnc3.shell")
  shell.title(screen)

  if mode == "campaign" then
    setupCampaignLoadScreen(screen)
  elseif mode == "image" then
    setupImageLoadScreen(screen)
  else
    setupMpLoadScreen(screen)
  end

  refreshAll()
end

function loadscreen.onUpdate(screen, ms)
  if not s or s.screen ~= screen then
    return
  end
  s.accumMs = (s.accumMs or 0) + (ms or 16)
  if s.accumMs >= 80 then
    s.accumMs = 0
    refreshAll()
  end
end

function loadscreen.onKey(screen, key, down, repeated, shift, caps)
  if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
    return true
  end
  if not down or not s then
    return false
  end
  if (key == "ENTER" or key == "RETURN" or key == "SPACE") and s.mode == "campaign" and s.campStartBtn and s.campStartBtn.isEnabled() then
    s.campStartBtn.click()
    return true
  end
  if (key == "ESC" or key == "ESCAPE") and game.mode and game.mode() == "shell" then
    local shell = require("cnc3.shell")
    shell.back("main")
    return true
  end
  return false
end

function loadscreen.onHide()
  s = nil
end

function loadscreen.rows()
  return s and s.shownRows or {}
end

function loadscreen.state()
  return s and {
    mode = s.mode,
    screen = s.sname,
    data = s.lastData,
    rows = s.shownRows,
    ready = s.campReady,
  } or nil
end

return loadscreen
