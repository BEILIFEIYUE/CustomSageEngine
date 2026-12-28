-- cnc3/profiles.lua -- Unified C&C3: Tiberium Wars ("cc3") & Kane's Wrath ("kw") Profile Manager modal overlay.
--
-- Shown on top of the active shell screen via `shell.openProfiles(onClosed)` (`ui.show("profilemanager", ...)`).
-- Clip structure is 100% shared between CC3 and KW:
--   - Frame 22 (`_managerNoFade`): main Profile Manager panel (`ProfileList`, `CreateNewProfile`, `DeleteProfile`, `AcceptProfile`)
--   - Frame 28 (`_both`): New Profile modal overlay on top of the manager panel (`Buttons.ProfileCreate`, `AcceptNewProfile`, `CancelNewProfile`)

local ui = require("ui")
local widgets = require("cnc3.widgets")
local dialogs = require("cnc3.dialogs")
local shell = require("cnc3.shell")

local profiles = {}

local s = nil

local function tr(candidates, fallback)
  if type(candidates) == "string" then
    return widgets.str(candidates, fallback)
  end
  for _, k in ipairs(candidates or {}) do
    local clean = k:gsub("^%$", "")
    local got = ui.string(clean)
    if got and got ~= "" then
      return (got:gsub("[\r\n]+$", ""))
    end
  end
  if candidates and candidates[1] then
    return widgets.str(candidates[1], fallback)
  end
  return fallback or ""
end

local function sameName(a, b)
  if type(a) ~= "string" or type(b) ~= "string" then
    return false
  end
  return string.lower(a) == string.lower(b)
end

local function trimName(raw)
  return tostring(raw or ""):gsub("^%s+", ""):gsub("%s+$", "")
end

local function cleanupWidgets()
  if not s then
    return
  end
  widgets.resetScreenState("profilemanager")
  if s.field then
    s.field:destroy()
    s.field = nil
  end
  for _, c in ipairs(s.dynamicClips or {}) do
    if c and c.alive then
      c:remove()
    end
  end
  s.dynamicClips = {}
  s.list = nil
end

local function closeModal()
  local cb = s and s.onClosed
  shell.closeProfiles()
  if cb then
    cb()
  end
end

local function findManagerPanel(screen)
  local pm = screen:child("ProfileManager")
  if not pm or not pm.alive then
    return nil
  end
  if pm:child("ProfileList") then
    return pm
  end
  for _, ch in ipairs(pm:children()) do
    if ch.kind == "movieclip" and ch:child("ProfileList") then
      return ch
    end
  end
  return pm
end

local function findCreateButtonsPanel(screen)
  local np = screen:child("NewProfile")
  if np and np.alive and np:child("Buttons") then
    return np:child("Buttons")
  end
  for _, ch in ipairs(screen:children()) do
    if ch.kind == "movieclip" and ch:child("Buttons") then
      return ch:child("Buttons")
    end
  end
  return nil
end

local function formatCommanderHeader(curProfile)
  local raw = tr({ "APT:CommanderProfileName" }, "Active Profile: %s")
  if raw:find("%%s") then
    return string.format(raw, tostring(curProfile or ""))
  end
  return raw .. " " .. tostring(curProfile or "")
end

local origTextTags = {}

local function localizePanelTexts(panel, curProfile)
  if not panel or not panel.alive then
    return
  end
  for _, ch in ipairs(panel:children()) do
    if ch.kind == "text" then
      local tag = origTextTags[ch.id]
      if not tag then
        tag = (ch.text or ""):gsub("[\r\n]+$", "")
        origTextTags[ch.id] = tag
      end
      if tag == "$CommanderProfileName" then
        ch.text = formatCommanderHeader(curProfile)
      elseif tag:sub(1, 1) == "$" then
        ch.text = widgets.str(tag)
      end
    end
  end
end

local function selectedProfile()
  if not s or not s.list then
    return nil
  end
  local idx = s.list:selected()
  return idx and s.names[idx] or nil
end

local function updateManagerButtons()
  if not s or s.creating then
    return
  end
  local sel = selectedProfile()
  local canDelete = (sel ~= nil) and (#s.names > 1) and (not sameName(sel, s.current))
  if s.btnDelete then
    s.btnDelete.setEnabled(canDelete)
  end
  if s.btnAccept then
    s.btnAccept.setEnabled(sel ~= nil)
  end
end

local setCreateMode -- forward declaration

local function activateSelectedAndClose()
  if not s then
    return
  end
  local sel = selectedProfile()
  if not sel then
    closeModal()
    return
  end
  if not sameName(sel, s.current) then
    local ok, why = game.setCurrentProfile(sel)
    if not ok then
      dialogs.alert(
        tr({ "APT:ProfileManagerTitle", "APT:Profile_Manager_Screen_Title" }, "Manage Profiles"),
        tr({ why or "APT:InvalidProfileName" }, tostring(why or "Invalid profile name."))
      )
      return
    end
  end
  closeModal()
end

local function deleteSelectedProfile()
  if not s then
    return
  end
  local sel = selectedProfile()
  if not sel or sameName(sel, s.current) or #s.names <= 1 then
    return
  end
  dialogs.confirm({
    title = tr({ "GUI:ConfirmProfileDeleteTitle", "APT:Delete" }, "Delete Profile"),
    message = tr({ "GUI:ConfirmProfileDeleteMessage" }, "Are you sure you want to delete profile '" .. sel .. "'?"),
    onYes = function()
      local ok, why = game.deleteProfile(sel)
      if not ok then
        dialogs.alert(
          tr({ "GUI:ConfirmProfileDeleteTitle", "APT:Delete" }, "Delete Profile"),
          tr({ why or "APT:InvalidProfileName" }, tostring(why or "Cannot delete profile."))
        )
      end
      if s then
        setCreateMode(false, game.currentProfile())
      end
    end,
  })
end

local function confirmNewProfile(overrideName)
  if not s or not s.creating then
    return false
  end
  if type(overrideName) == "string" and s.field then
    s.field:setText(overrideName)
  end
  local name = trimName(s.field and s.field:text() or "")
  if name == "" then
    return false
  end
  local ok, why = game.addProfile(name)
  if not ok then
    dialogs.alert(
      tr({ "APT:NewProfile", "APT:CreateNewProfile" }, "New Profile"),
      tr({ why or "APT:InvalidProfileName" }, tostring(why or "Invalid or duplicate profile name.")),
      function()
        if s and s.creating and s.field then
          s.field:focus(true)
        end
      end
    )
    return false, why
  end
  local activeNow = game.currentProfile()
  setCreateMode(false, activeNow)
  return true
end

setCreateMode = function(on, preferredSelection)
  if not s or not s.screen or not s.screen.alive then
    return
  end
  cleanupWidgets()
  s.creating = on and true or false
  s.names = game.profiles() or {}
  s.current = game.currentProfile() or (s.names[1] or "Player")

  if not s.creating then
    s.screen:gotoAndStop(22) -- settled `_managerNoFade`
  else
    s.screen:gotoAndStop(28) -- settled `_both` (manager + create sub-modal)
  end

  local panel = findManagerPanel(s.screen)
  if panel and panel.alive then
    localizePanelTexts(panel, s.current)

    local rows = {}
    local wantIdx = 1
    local target = preferredSelection or s.current
    local th = widgets.theme()
    for i, name in ipairs(s.names) do
      local isCur = sameName(name, s.current)
      rows[i] = {
        label = isCur and (name .. "  *") or name,
        profileName = name,
        color = isCur and th.gold or th.text,
      }
      if target and sameName(name, target) then
        wantIdx = i
      end
    end

    local listHolder = panel:child("ProfileList")
    if listHolder and listHolder.alive then
      s.list = widgets.listbox(listHolder, {
        rowHeight = 22,
        fontSize = 14,
        enabled = not s.creating,
        onSelect = function()
          updateManagerButtons()
        end,
        onDoubleClick = function()
          if not s.creating then
            activateSelectedAndClose()
          end
        end,
      })
      if s.list then
        table.insert(s.dynamicClips, s.list.clip)
        s.list:setItems(rows, (#rows > 0) and wantIdx or nil)
      end
    end

    s.btnNew = widgets.button(
      panel:child("CreateNewProfile"),
      tr({ "APT:CreateNewProfile", "APT:NewProfile", "APT:New" }, "New"),
      function()
        setCreateMode(true)
      end,
      { enabled = not s.creating }
    )
    s.btnDelete = widgets.button(
      panel:child("DeleteProfile"),
      tr({ "APT:DeleteProfile", "APT:Delete" }, "Delete"),
      deleteSelectedProfile,
      { enabled = not s.creating }
    )
    s.btnAccept = widgets.button(
      panel:child("AcceptProfile"),
      tr({ "APT:AcceptProfile", "APT:Accept", "APT:OK" }, "Accept"),
      activateSelectedAndClose,
      { enabled = not s.creating }
    )
    updateManagerButtons()
  end

  if s.creating then
    local btns = findCreateButtonsPanel(s.screen)
    if btns and btns.alive then
      localizePanelTexts(btns, s.current)
      local inputHolder = btns:child("ProfileCreate")
      if inputHolder and inputHolder.alive then
        s.field = widgets.textinput(inputHolder, "", function(txt)
          if s and s.btnAcceptNew then
            s.btnAcceptNew.setEnabled(#trimName(txt) > 0)
          end
        end, {
          maxLength = 16,
          placeholder = tr({ "APT:ProfileName" }, "Commander"),
          onEnter = function()
            confirmNewProfile()
          end,
        })
      end
      s.btnAcceptNew = widgets.button(
        btns:child("AcceptNewProfile"),
        tr({ "APT:AcceptNewProfile", "APT:Accept", "APT:OK" }, "Accept"),
        function()
          confirmNewProfile()
        end,
        { enabled = false }
      )
      s.btnCancelNew = widgets.button(
        btns:child("CancelNewProfile"),
        "$Cancel",
        function()
          setCreateMode(false, s.current)
        end
      )
      if s.field then
        s.field:focus(true)
      end
    end
  end
end

function profiles.onShow(screen, args)
  args = args or {}
  s = {
    screen = screen,
    args = args,
    onClosed = args.onClosed,
    names = {},
    current = "",
    creating = false,
    dynamicClips = {},
    field = nil,
    list = nil,
  }
  setCreateMode(args.create == true, nil)
end

function profiles.onHide()
  cleanupWidgets()
  s = nil
end

function profiles.onKey(screen, key, down, repeated, shift, caps)
  if not s then
    return false
  end
  if dialogs.isOpen() then
    return false
  end

  if s.creating then
    if down and not repeated and (key == "ESC" or key == "ESCAPE") then
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      setCreateMode(false, s.current)
      return true
    end
    if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
      return true
    end
    if down and not repeated and (key == "ENTER" or key == "RETURN" or key == "NUMPADENTER") then
      confirmNewProfile()
      return true
    end
    return true
  end

  if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
    return true
  end
  if down and not repeated then
    if key == "ESC" or key == "ESCAPE" then
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      closeModal()
      return true
    elseif key == "ENTER" or key == "RETURN" or key == "NUMPADENTER" then
      activateSelectedAndClose()
      return true
    end
  end
  return true
end

-- --- Test / Automation Helpers --------------------------------------------------------------------

function profiles.select(indexOrName)
  if not s or not s.list then
    return false
  end
  local idx = nil
  if type(indexOrName) == "number" then
    idx = indexOrName
  elseif type(indexOrName) == "string" then
    for i, nm in ipairs(s.names) do
      if sameName(nm, indexOrName) then
        idx = i
        break
      end
    end
  end
  if not idx or not s.names[idx] then
    return false
  end
  s.list:select(idx)
  updateManagerButtons()
  return true
end

function profiles.openNew()
  if not s then
    return false
  end
  setCreateMode(true)
  return true
end

function profiles.cancelNew()
  if not s then
    return false
  end
  setCreateMode(false, s.current)
  return true
end

function profiles.confirmNew(name)
  return confirmNewProfile(name)
end

function profiles.state()
  return s and {
    current = s.current,
    names = s.names,
    selected = s.list and s.list:selected() or nil,
    selectedName = selectedProfile(),
    creating = s.creating,
    input = s.field and s.field:text() or "",
  } or nil
end

return profiles
