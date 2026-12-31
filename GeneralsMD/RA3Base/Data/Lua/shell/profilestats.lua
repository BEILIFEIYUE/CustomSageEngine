-- shell/profilestats.lua -- CustomSageEngine: Profile Statistics (feg_m_profileStats + careerStatsComponent), controller of
-- "feg_m_profilestats".
--
-- Screen structure & behaviour (matching feg_m_profileStats + careerStatsComponent):
--   - ScreenTitleBarSymbol ($PROFILESTATS -> "PROFILE STATS" / "用户档统计")
--   - "btnMainMenu" ($BACK; ESC too)
--   - careerStatsComponentSymbol clip on stage:
--       "tfProfileName": active profile name, outlined
--       "radOverall", "radOnline" (rctlTop): switches between "tabOverall" and "tabOnline"
--       "tabOverall": "lbOverall" + "sbOverall" (19 rows x 22px, 5 columns: label 300, summary 155, soviet 155,
--                     allies 155, japan 150, fontSize 14, non-selectable, alternating 0x330609 / 0)
--       "tabOnline": 6 sub-radios ("radUnranked", "radRanked1v1", "radRanked2v2", "radClan1v1", "radClan2v2",
--                    "radSummary"; default "radSummary") + "lbOnline" + "sbOnline" (17 rows x 22px)
--
-- For scripts (tests): profilestats.state(), profilestats.ui(), profilestats.setTab(tab), profilestats.setOnlineMode(mode).

local ui = require("ui")
local button = require("cafe.button")
local listbox = require("cafe.listbox")
local radio = require("cafe.radio")
local scrollbar = require("cafe.scrollbar")

local profilestats = {}

local COMPONENT_SCREEN = "careerstatscomponent"
local COLUMNS = {
  { width = 297, left = 3, right = 0, fontSize = 14 },
  { width = 155, left = 5, right = 0, fontSize = 14 },
  { width = 155, left = 5, right = 0, fontSize = 14 },
  { width = 155, left = 5, right = 0, fontSize = 14 },
  { width = 150, left = 5, right = 0, fontSize = 14 },
}
local ENTRY_HEIGHT = 22
local OVERALL_ENTRIES = 19
local ONLINE_ENTRIES = 17
local ONLINE_MODES = {
  { clip = "radUnranked", mode = "unranked" },
  { clip = "radRanked1v1", mode = "ranked1v1" },
  { clip = "radRanked2v2", mode = "ranked2v2" },
  { clip = "radClan1v1", mode = "clan1v1" },
  { clip = "radClan2v2", mode = "clan2v2" },
  { clip = "radSummary", mode = "summary" },
}

local s = nil

local function goBack()
  local shell = require("shell.shell")
  if not shell.busy() then
    shell.go("main")
  end
end

local function findStatsComponent(screen)
  for _, o in ipairs(screen:children()) do
    if o.kind == "movieclip" and o:child("tfProfileName") then
      return o
    end
  end
  return nil
end

local function addComponentRadio(group, holder, fallbackExport)
  if not holder then
    return nil
  end
  local p = holder:params() or {}
  local sym = p.m_contentSymbol
  if sym and sym ~= "" then
    local b = group:add(holder, { content = COMPONENT_SCREEN .. ":" .. sym })
    if b then
      return b
    end
  end
  if fallbackExport then
    local b = group:add(holder, { content = COMPONENT_SCREEN .. ":" .. fallbackExport })
    if b then
      return b
    end
  end
  return group:add(holder)
end

local function makeStatsList(tabClip, listName, barName, numEntries)
  if not tabClip then
    return nil, nil
  end
  local listClip = tabClip:child(listName)
  local barClip = tabClip:child(barName)
  local p = listClip and listClip:params() or {}
  local bar = barClip and scrollbar.new(barClip)
  local list = listClip and listbox.new(listClip, {
    columns = COLUMNS,
    entryHeight = ENTRY_HEIGHT,
    entries = numEntries,
    width = tonumber(p.m_renderWidth),
    height = tonumber(p.m_renderHeight),
    padding = 0,
    margin = tonumber(p.m_backgroundMargin) or 2,
    background = false,
    highlights = false,
    selectable = false,
    alternate = { tonumber(p.m_backgroundColor1) or 0x330609, tonumber(p.m_backgroundColor2) or 0 },
    scrollbar = bar,
  })
  if list and bar then
    bar.clip.x = listClip.x + list.width - bar:width()
    bar.clip.y = listClip.y
    bar:setSize(list.height)
  end
  return list, bar
end

local function populateList(list, mode)
  local rows = game.careerStats(mode)
  if not list then
    return rows
  end
  local c1, c2, c3, c4, c5 = {}, {}, {}, {}, {}
  for i, r in ipairs(rows) do
    c1[i] = r.label
    c2[i] = r.summary
    c3[i] = r.soviet
    c4[i] = r.allies
    c5[i] = r.japan
  end
  list:setColumn(1, c1)
  list:setColumn(2, c2)
  list:setColumn(3, c3)
  list:setColumn(4, c4)
  list:setColumn(5, c5)
  list:scroll(0)
  list:refresh()
  return rows
end

local function applyOnlineMode(mode)
  if not s then
    return false
  end
  local buttonForMode = s.onlineRadios[mode]
  if not buttonForMode then
    return false
  end
  s.onlineMode = mode
  if s.onlineGroup then
    s.onlineGroup:check(buttonForMode)
  end
  s.rows = populateList(s.lbOnline, mode)
  return true
end

local function applyTab(tab)
  if not s then
    return false
  end
  local isOnline = tab == "online"
  s.tab = isOnline and "online" or "overall"
  if s.topGroup then
    s.topGroup:check(isOnline and s.radOnline or s.radOverall)
  end
  if s.tabOverall then
    s.tabOverall.visible = not isOnline
  end
  if s.tabOnline then
    s.tabOnline.visible = isOnline
  end
  if isOnline then
    applyOnlineMode("summary")
  else
    s.rows = populateList(s.lbOverall, "overall")
  end
  return true
end

function profilestats.onShow(screen)
  s = {
    screen = screen,
    profile = (game.currentProfile and game.currentProfile()) or "Player",
    tab = "overall",
    onlineMode = "summary",
    onlineRadios = {},
    rows = {},
  }
  local shell = require("shell.shell")
  shell.title(screen)

  s.btnBack = button.make(screen:child("btnMainMenu"), "$BACK", goBack)

  local comp = findStatsComponent(screen)
  s.component = comp
  if comp then
    local tfName = comp:child("tfProfileName")
    if tfName and tfName.kind == "text" then
      tfName.text = s.profile .. "&Outline"
    end

    s.tabOverall = comp:child("tabOverall")
    s.tabOnline = comp:child("tabOnline")
    s.lbOverall = makeStatsList(s.tabOverall, "lbOverall", "sbOverall", OVERALL_ENTRIES)
    s.lbOnline = makeStatsList(s.tabOnline, "lbOnline", "sbOnline", ONLINE_ENTRIES)

    s.topGroup = radio.group(function(_, checked)
      if not s then
        return
      end
      applyTab(checked == s.radOnline and "online" or "overall")
    end)
    s.radOverall = addComponentRadio(s.topGroup, comp:child("radOverall"), "top_radioButtonMC")
    s.radOnline = addComponentRadio(s.topGroup, comp:child("radOnline"), "top_radioButtonMC")

    if s.tabOnline then
      s.onlineGroup = radio.group(function(_, checked)
        if not s then
          return
        end
        for mode, btn in pairs(s.onlineRadios) do
          if btn == checked then
            applyOnlineMode(mode)
            break
          end
        end
      end)
      for _, entry in ipairs(ONLINE_MODES) do
        local btn = addComponentRadio(s.onlineGroup, s.tabOnline:child(entry.clip), "online_radioButtonMC")
        if btn then
          s.onlineRadios[entry.mode] = btn
        end
      end
    end
  end

  applyTab("overall")
end

function profilestats.onKey(screen, name, down)
  if name == "ESC" and down then
    ui.sound("Gui_GlobalShell_BackButton")
    goBack()
    return true
  end
  return false
end

function profilestats.onHide(screen)
  s = nil
end

function profilestats.state()
  return s and {
    profile = s.profile,
    tab = s.tab,
    onlineMode = s.onlineMode,
    rows = s.rows,
  }
end

function profilestats.ui()
  return s and {
    back = s.btnBack,
    radOverall = s.radOverall,
    radOnline = s.radOnline,
    onlineRadios = s.onlineRadios,
    lbOverall = s.lbOverall,
    lbOnline = s.lbOnline,
  }
end

function profilestats.setTab(tab)
  return applyTab(tab)
end

function profilestats.setOnlineMode(mode)
  return applyOnlineMode(mode)
end

return profilestats
