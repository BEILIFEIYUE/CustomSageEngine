-- shell/profiles.lua -- CustomSageEngine: Profile Manager (feg_m_profileManager), controller of "feg_m_profilemanager".
--
-- Screen structure & behaviour (matching feg_m_profileManager):
--   - ScreenTitleBarSymbol ($PROFILE_MANAGER_SCREEN_TITLE -> "PROFILE MANAGER" / "用户档管理")
--   - "btnMainMenu" ($BACK; ESC too when newProfileMC and messagebox are closed)
--   - "profileMC" (main panel):
--       "txtProfileName" (active profile name, outlined)
--       "txtProfileList" + "sldrProfiles" (6 visible entries x 27px, 525 x 162, alternating 0 / 0x390809)
--       "btnNewProfile" ($new): opens "newProfileMC"
--       "btnDeleteProfile" ($delete): enabled when a non-active profile is selected; confirms via messagebox
--       "btnAcceptProfile" ($accept): enabled when a non-active profile is selected; activates it & returns to main menu
--   - "newProfileMC" (new profile dialog, imported from fe_m_assets):
--       "newProfileName" (cafe/textinput, width 338, maxLength 16)
--       "btnNewCancel" ($CANCEL; ESC too)
--       "btnNewConfirm" ($ACCEPT; ENTER too): validates & creates profile, activates it, returns to profileMC
--
-- For scripts (tests): profiles.state(), profiles.ui(), profiles.select(indexOrName), profiles.openNew(),
-- profiles.cancelNew(), profiles.confirmNew([name]).

local ui = require("ui")
local button = require("cafe.button")
local listbox = require("cafe.listbox")
local scrollbar = require("cafe.scrollbar")
local textinput = require("cafe.textinput")
local messagebox = require("shell.messagebox")

local profiles = {}

local LIST_ENTRIES = 6
local ENTRY_HEIGHT = 27
local LIST_WIDTH = 525
local LIST_HEIGHT = 162

local s = nil

local function sameName(a, b)
  if type(a) ~= "string" or type(b) ~= "string" then
    return false
  end
  return a:lower() == b:lower()
end

local function goBack()
  local shell = require("shell.shell")
  if not shell.busy() then
    shell.go("main")
  end
end

local function selectedProfileName()
  if not s or not s.list then
    return nil
  end
  local idx = s.list:selected()
  return idx and s.names[idx] or nil
end

local function updateButtons()
  if not s then
    return
  end
  local sel = selectedProfileName()
  local canAct = sel ~= nil and not sameName(sel, s.current)
  if s.btnDelete then
    s.btnDelete:enable(canAct)
  end
  if s.btnAccept then
    s.btnAccept:enable(canAct)
  end
end

local function refreshProfiles(selectName)
  if not s then
    return
  end
  s.names = game.profiles()
  s.current = game.currentProfile()
  if s.txtProfileName and s.txtProfileName.kind == "text" then
    s.txtProfileName.text = (s.current or "") .. "&Outline"
  end
  local entries = {}
  local wantIndex = 1
  local target = selectName or s.current
  for i, name in ipairs(s.names) do
    entries[i] = name .. "&Outline"
    if target and sameName(name, target) then
      wantIndex = i
    end
  end
  if s.list then
    s.list:setColumn(1, entries)
    s.list:select(#s.names > 0 and wantIndex or nil)
    if #s.names > 0 then
      s.list:show(wantIndex)
    end
  end
  updateButtons()
end

local function setNewMode(on)
  if not s then
    return
  end
  s.creating = on and true or false
  if s.profileMC then
    s.profileMC.visible = not s.creating
  end
  if s.newProfileMC then
    s.newProfileMC.visible = s.creating
  end
  if s.field then
    if s.creating then
      s.field:setText("")
      s.field:focus(true)
    else
      s.field:focus(false)
    end
  end
end

local function onAcceptProfile()
  if not s then
    return
  end
  local sel = selectedProfileName()
  if not sel or sameName(sel, s.current) then
    return
  end
  local ok, why = game.setCurrentProfile(sel)
  if not ok then
    messagebox.show({
      title = "APT:PROFILE_MANAGER_SCREEN_TITLE",
      text = why or "APT:INVALIDPROFILENAME",
      buttons = { { "APT:OK" } },
    })
    return
  end
  goBack()
end

local function onDeleteProfile()
  if not s then
    return
  end
  local sel = selectedProfileName()
  if not sel or sameName(sel, s.current) then
    return
  end
  messagebox.show({
    title = "GUI:CONFIRMPROFILEDELETETITLE",
    text = "GUI:CONFIRMPROFILEDELETEMESSAGE",
    buttons = {
      { "APT:YES", function()
        local ok, why = game.deleteProfile(sel)
        if not ok then
          messagebox.show({
            title = "GUI:CONFIRMPROFILEDELETETITLE",
            text = why or "APT:INVALIDPROFILENAME",
            buttons = { { "APT:OK" } },
          })
        end
        if s then
          refreshProfiles(s.current)
        end
      end },
      { "APT:NO" },
    },
  })
end

local function onConfirmNew(overrideName)
  if not s or not s.creating then
    return false
  end
  if type(overrideName) == "string" and s.field then
    s.field:setText(overrideName)
  end
  local raw = s.field and s.field:text() or ""
  local ok, why = game.addProfile(raw)
  if not ok then
    messagebox.show({
      title = "APT:PROFILE_MANAGER_SCREEN_TITLE",
      text = why or "APT:INVALIDPROFILENAME",
      buttons = { { "APT:OK", function()
        if s and s.creating and s.field then
          s.field:focus(true)
        end
      end } },
    })
    return false, why
  end
  setNewMode(false)
  refreshProfiles(game.currentProfile())
  return true
end

function profiles.onShow(screen)
  s = { screen = screen, names = {}, current = "", creating = false }
  local shell = require("shell.shell")
  shell.title(screen)

  s.btnBack = button.make(screen:child("btnMainMenu"), "$BACK", function()
    if s and s.creating then
      setNewMode(false)
    else
      goBack()
    end
  end)

  s.profileMC = screen:child("profileMC")
  s.newProfileMC = screen:child("newProfileMC")
  if s.newProfileMC then
    s.newProfileMC.visible = false
  end
  if s.profileMC then
    s.profileMC.visible = true
    s.txtProfileName = s.profileMC:child("txtProfileName")
    local listClip = s.profileMC:child("txtProfileList")
    local barClip = s.profileMC:child("sldrProfiles")
    local p = listClip and listClip:params() or {}
    local bar = barClip and scrollbar.new(barClip)
    s.list = listClip and listbox.new(listClip, {
      columns = { { width = 523, left = 2, right = 0 } },
      entryHeight = ENTRY_HEIGHT,
      entries = LIST_ENTRIES,
      width = tonumber(p.m_renderWidth) or LIST_WIDTH,
      height = tonumber(p.m_renderHeight) or LIST_HEIGHT,
      padding = 0,
      margin = tonumber(p.m_backgroundMargin) or 2,
      background = p.m_BgVisible ~= "false",
      alternate = { tonumber(p.m_backgroundColor1) or 0, tonumber(p.m_backgroundColor2) or 0x390809 },
      scrollbar = bar,
      onSelect = function()
        updateButtons()
      end,
    })
    if s.list and bar then
      bar.clip.x = listClip.x + s.list.width + 10
      bar.clip.y = listClip.y
      bar:setSize(s.list.height)
    end

    s.btnNew = button.make(s.profileMC:child("btnNewProfile"), "$new", function()
      setNewMode(true)
    end)
    s.btnDelete = button.make(s.profileMC:child("btnDeleteProfile"), "$delete", onDeleteProfile)
    s.btnAccept = button.make(s.profileMC:child("btnAcceptProfile"), "$accept", onAcceptProfile)
  end

  if s.newProfileMC then
    s.field = textinput.new(s.newProfileMC:child("newProfileName"), {
      width = 338,
      maxLength = 16,
      onEnter = function()
        onConfirmNew()
      end,
    })
    s.btnNewCancel = button.make(s.newProfileMC:child("btnNewCancel"), "$CANCEL", function()
      setNewMode(false)
    end)
    s.btnNewConfirm = button.make(s.newProfileMC:child("btnNewConfirm"), "$ACCEPT", function()
      onConfirmNew()
    end)
  end

  refreshProfiles()
end

function profiles.onKey(screen, name, down, repeated, shift, caps)
  if messagebox.isOpen() then
    return false
  end
  if s and s.creating then
    if name == "ESC" and down then
      ui.sound("Gui_GlobalShell_BackButton")
      setNewMode(false)
      return true
    end
    if s.field and s.field:key(name, down, repeated, shift, caps) then
      return true
    end
    if (name == "ENTER" or name == "NUMPADENTER") and down and not repeated then
      onConfirmNew()
      return true
    end
    return true
  end
  if name == "ESC" and down then
    ui.sound("Gui_GlobalShell_BackButton")
    goBack()
    return true
  end
  return false
end

function profiles.onHide(screen)
  if messagebox.isOpen() then
    messagebox.close()
  end
  if s and s.field then
    s.field:close()
  end
  s = nil
end

function profiles.state()
  return s and {
    current = s.current,
    names = s.names,
    selected = s.list and s.list:selected() or nil,
    selectedName = selectedProfileName(),
    creating = s.creating,
    input = s.field and s.field:text() or "",
  }
end

function profiles.ui()
  return s and {
    back = s.btnBack,
    list = s.list,
    new = s.btnNew,
    delete = s.btnDelete,
    accept = s.btnAccept,
    field = s.field,
    newCancel = s.btnNewCancel,
    newConfirm = s.btnNewConfirm,
  }
end

function profiles.select(indexOrName)
  if not s or not s.list then
    return false
  end
  local idx = nil
  if type(indexOrName) == "number" then
    idx = indexOrName
  elseif type(indexOrName) == "string" then
    for i, n in ipairs(s.names) do
      if sameName(n, indexOrName) then
        idx = i
        break
      end
    end
  end
  if not idx or not s.names[idx] then
    return false
  end
  s.list:select(idx)
  s.list:show(idx)
  updateButtons()
  return true
end

function profiles.openNew()
  if not s then
    return false
  end
  setNewMode(true)
  return true
end

function profiles.cancelNew()
  if not s then
    return false
  end
  setNewMode(false)
  return true
end

function profiles.confirmNew(name)
  return onConfirmNew(name)
end

return profiles
