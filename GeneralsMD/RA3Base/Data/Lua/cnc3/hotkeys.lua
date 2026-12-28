-- cnc3/hotkeys.lua -- Unified C&C3: Tiberium Wars ("cc3") & Kane's Wrath ("kw") Custom Hotkeys controller.
--
-- Can be mounted inside `options` via `hotkeys.mount(loaderClip, parentScreen)` after
-- `CustomHotkeyLoader:loadMovie("customhotkeys")`, and also works standalone as a screen controller
-- (`{ onShow, onHide, onKey }`) if `customhotkeys` is ever displayed directly via `ui.show`.
--
-- Handles Tiberium hotkey Groups 1..6 (`game.hotKeySlots(1..6)`):
--   1 = Top Bar (Sell, Power, Repair, Messenger, Status)
--   2 = Sidebar (Pages 0..5 + 12 Build Slots: indices 11..22 in KW vs 13..24 in CC3)
--   3 = Unit Abilities (Slots 1..4)
--   4 = Command Bar & Stances (Force Attack, Attack Move, Force Move, Reverse Move, Waypoint, Planning, Stances)
--   5 = Player Support Powers (Slots 1..15)
--   6 = Keyboard Only (Selection, Camera, Bookmarks, Misc, plus MGEndTurn in KW)

local ui = require("ui")
local widgets = require("cnc3.widgets")
local dialogs = require("cnc3.dialogs")
local shell = require("cnc3.shell")

local hotkeys = {}

local GROUP_DEFS = {
  { id = 1, keys = { "APT:HotkeyGroup1", "APT:TopBar" },        fallback = "Top Bar Controls" },
  { id = 2, keys = { "APT:HotkeyGroup2", "APT:SideBar" },       fallback = "Sidebar & Production" },
  { id = 3, keys = { "APT:HotkeyGroup3", "APT:UnitAbilities" }, fallback = "Unit Abilities" },
  { id = 4, keys = { "APT:HotkeyGroup4", "APT:CommandBar" },    fallback = "Commands & Stances" },
  { id = 5, keys = { "APT:HotkeyGroup5", "APT:SupportPowers" }, fallback = "Support Powers" },
  { id = 6, keys = { "APT:HotkeyGroup6", "APT:KeyboardOnly" },  fallback = "Keyboard Commands" },
}

local MODIFIER_KEYS = {
  LCTRL = "ctrl", RCTRL = "ctrl", CTRL = "ctrl",
  LALT = "alt",   RALT = "alt",   ALT = "alt",
  LSHIFT = "shift", RSHIFT = "shift", SHIFT = "shift",
}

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

local function localizeStaticTexts(clip, overrides, depth)
  if not clip or not clip.alive then
    return
  end
  local limit = depth or 6
  if clip.kind == "text" then
    local raw = clip.text or ""
    local clean = raw:gsub("[\r\n]+$", "")
    if overrides and overrides[clean] ~= nil then
      clip.text = overrides[clean]
    elseif clean:sub(1, 1) == "$" then
      clip.text = widgets.str(clean)
    end
    return
  end
  if limit <= 0 or clip.kind ~= "movieclip" then
    return
  end
  if (clip.frames or 1) == 2 and clip.playing then
    clip:gotoAndStop(1)
  end
  for _, ch in ipairs(clip:children()) do
    localizeStaticTexts(ch, overrides, limit - 1)
  end
end

local function humanizeSlot(slot)
  if not slot or slot == "" then
    return ""
  end
  local out = tostring(slot):gsub("^MG", "Global Conquest ")
  out = out:gsub("(%l)(%u)", "%1 %2"):gsub("(%a)(%d)", "%1 %2")
  return out
end

local function slotDisplayName(slot)
  if not slot or slot == "" then
    return ""
  end
  local up = string.upper(slot)
  return tr({
    "HOTKEYNAME:" .. up,
    "HOTKEYNAME:" .. slot,
    "CONTROLBAR:" .. slot,
    "APT:" .. slot,
    "GUI:" .. slot,
  }, humanizeSlot(slot))
end

function hotkeys.formatKey(b)
  if not b or not b.assigned then
    return tr({ "HOTKEY:UNASSIGNEDKEY" }, "--")
  end
  local parts = {}
  if b.ctrl then
    parts[#parts + 1] = tr({ "HOTKEY:CTRL" }, "Ctrl")
  end
  if b.alt then
    parts[#parts + 1] = tr({ "HOTKEY:ALT" }, "Alt")
  end
  if b.shift then
    parts[#parts + 1] = tr({ "HOTKEY:SHIFT" }, "Shift")
  end
  if b.key and b.key ~= "" and b.key ~= "KEY_NONE" then
    local short = tostring(b.key):gsub("^KEY_", "")
    parts[#parts + 1] = tr({ "HOTKEY:" .. tostring(b.key), "HOTKEY:KEY_" .. short }, short)
  end
  if #parts == 0 then
    return tr({ "HOTKEY:UNASSIGNEDKEY" }, "--")
  end
  return table.concat(parts, tr({ "HOTKEY:SEPARATOR" }, "+"))
end

local function formatLiveCombo(ctrl, alt, shift, keyName)
  local parts = {}
  if ctrl then
    parts[#parts + 1] = tr({ "HOTKEY:CTRL" }, "Ctrl")
  end
  if alt then
    parts[#parts + 1] = tr({ "HOTKEY:ALT" }, "Alt")
  end
  if shift then
    parts[#parts + 1] = tr({ "HOTKEY:SHIFT" }, "Shift")
  end
  if keyName and keyName ~= "" then
    local short = tostring(keyName):gsub("^KEY_", "")
    parts[#parts + 1] = tr({ "HOTKEY:KEY_" .. short }, short)
  else
    parts[#parts + 1] = "..."
  end
  return table.concat(parts, tr({ "HOTKEY:SEPARATOR" }, "+"))
end

local function bindingToInputArgs(b)
  if not b or not b.assigned then
    return nil
  end
  local rawKey = tostring(b.key or "KEY_NONE")
  if rawKey == "KEY_NONE" or rawKey == "" then
    if b.ctrl then
      return "LCTRL", false, false, false
    elseif b.alt then
      return "LALT", false, false, false
    elseif b.shift then
      return "LSHIFT", false, false, false
    end
    return nil
  end
  local short = rawKey:gsub("^KEY_", "")
  return short, b.ctrl and true or false, b.alt and true or false, b.shift and true or false
end

local function assignKeyInEngine(slot, keyName, ctrl, alt, shift)
  if game.assignHotKey then
    return game.assignHotKey(slot, keyName, ctrl, alt, shift)
  end
  if game.setHotKey then
    return game.setHotKey(slot, keyName, ctrl, alt, shift)
  end
  return false, "no hotkey API"
end

local function resetAllDefaultsInEngine()
  if game.resetHotKeys then
    return game.resetHotKeys()
  end
  if game.hotKeyEdit then
    return game.hotKeyEdit("defaults")
  end
  return false
end

-- Unassign a single hotkey slot using the existing C++ hotkey API (`clearAll` + restore other slots)
local function clearSingleSlotInEngine(targetSlot)
  if not targetSlot or targetSlot == "" then
    return false
  end
  if game.clearHotKey then
    return game.clearHotKey(targetSlot)
  end
  if not (game.hotKeySlots and game.hotKeyEdit) then
    return false
  end
  local snapshot = {}
  for g = 1, 6 do
    for _, b in ipairs(game.hotKeySlots(g) or {}) do
      if b.assigned and string.lower(tostring(b.slot)) ~= string.lower(tostring(targetSlot)) then
        local k, c, a, sh = bindingToInputArgs(b)
        if k then
          snapshot[#snapshot + 1] = { slot = b.slot, key = k, ctrl = c, alt = a, shift = sh }
        end
      end
    end
  end
  game.hotKeyEdit("clearAll")
  for _, item in ipairs(snapshot) do
    assignKeyInEngine(item.slot, item.key, item.ctrl, item.alt, item.shift)
  end
  return true
end

local function cancelSuccessTimer()
  if s and s.successTimer then
    ui.cancel(s.successTimer)
    s.successTimer = nil
  end
end

local function hidePopups()
  if not s or not s.root or not s.root.alive then
    return
  end
  cancelSuccessTimer()
  for _, name in ipairs({ "HoverInd", "ReadyPop", "KeyboardPop", "SuccessPop", "ErrorPop", "ClearDefaultsPop" }) do
    local pop = s.root:child(name)
    if pop and pop.alive then
      pop:gotoAndStop("_hidden")
      pop.visible = false
    end
  end
end

local origTextTags = {}

local function setPopupFields(pop, mapping)
  if not pop or not pop.alive then
    return
  end
  local function walk(c, d)
    if not c or not c.alive or d < 0 then
      return
    end
    if c.kind == "text" then
      local tag = origTextTags[c.id]
      if not tag then
        tag = (c.text or ""):gsub("[\r\n]+$", "")
        origTextTags[c.id] = tag
      end
      if mapping[tag] ~= nil then
        c.text = mapping[tag]
      elseif tag:sub(1, 1) == "$" then
        c.text = widgets.str(tag)
      end
      return
    end
    if c.kind == "movieclip" then
      if (c.frames or 1) == 2 and c.playing then
        c:gotoAndStop(1)
      end
      for _, ch in ipairs(c:children()) do
        walk(ch, d - 1)
      end
    end
  end
  walk(pop, 6)
end

local function updateHudHighlights()
  if not s or not s.hudLayout or not s.hudLayout.alive then
    return
  end
  for g = 1, 6 do
    local grpClip = s.hudLayout:child(tostring(g))
    if grpClip and grpClip.alive then
      if g == s.group then
        grpClip:gotoAndStop(19) -- settled `_select` frame
      else
        grpClip:gotoAndStop(30) -- settled `_deselect` frame
      end
    end
  end
  for key, btnHandle in pairs(s.hudButtons or {}) do
    local isSel = (s.selectedHudKey == key)
    btnHandle.setSelected(isSel)
  end
end

local function showHoverPopup(group, hudIdx)
  if not s or s.capturing or not s.root or not s.root.alive then
    return
  end
  local hover = s.root:child("HoverInd")
  if not hover or not hover.alive then
    return
  end
  local main = hover:child("Main")
  hover.visible = true
  hover:gotoAndStop(10) -- `_show`
  if group == 6 then
    if main then
      main:gotoAndStop("_keyboard")
    end
    setPopupFields(hover, {
      ["$ViewKeyOnly"] = tr({ "APT:ViewKeyOnly" }, "Press to select commands that do not map to UI buttons."),
      ["$ClickToSelect"] = tr({ "APT:ClickToSelect" }, "Click to view keyboard commands"),
    })
  else
    if main then
      main:gotoAndStop("_normal")
    end
    local entry = s.slotMap[group] and s.slotMap[group][tostring(hudIdx)]
    local sName = entry and entry.name or ""
    local sKey = entry and entry.keyText or "--"
    setPopupFields(hover, {
      ["$chk:OverSlotName"] = sName,
      ["$chk:OverHotkey"] = sKey,
      ["$ClickToSelect"] = tr({ "APT:ClickToSelect" }, "Click to assign a new hotkey"),
      ["$HotkeySlot"] = tr({ "APT:HotkeySlot" }, "Command"),
      ["$HotkeyValue"] = tr({ "APT:HotkeyValue" }, "Hotkey"),
    })
  end
end

local function hideHoverPopup()
  if not s or not s.root or not s.root.alive then
    return
  end
  local hover = s.root:child("HoverInd")
  if hover and hover.alive then
    hover.visible = false
  end
end

local function showSuccessPopup(slotName, keyStr)
  if not s or not s.root or not s.root.alive then
    return
  end
  local pop = s.root:child("SuccessPop")
  if not pop or not pop.alive then
    return
  end
  cancelSuccessTimer()
  pop.visible = true
  pop:gotoAndStop(16) -- settled `_show`
  setPopupFields(pop, {
    ["$chk:CurSlotName"] = slotName or "",
    ["$chk:CurHotkey"] = keyStr or "",
    ["$chk:EditKeyCombo"] = keyStr or "",
    ["$chk:EditKeyComboError"] = "",
    ["$PleaseEnterNewHotkey"] = "",
    ["$NewHotkeyAssignedSuccessfully"] = tr({ "APT:NewHotkeyAssignedSuccessfully" }, "New hotkey assigned successfully"),
    ["$HotkeySlot"] = tr({ "APT:HotkeySlot" }, "Command"),
    ["$HotkeyValue"] = tr({ "APT:HotkeyValue" }, "Hotkey"),
  })
  s.successTimer = ui.after(1400, function()
    if s then
      s.successTimer = nil
    end
    if pop and pop.alive then
      pop.visible = false
    end
  end)
end

local function rebuildSlotMap()
  if not s then
    return
  end
  s.slotMap = {}
  local isKW = widgets.isKW()
  for g = 1, 6 do
    s.slotMap[g] = {}
    local slots = (game.hotKeySlots and game.hotKeySlots(g)) or {}
    for i, b in ipairs(slots) do
      local hudIdx = b.index
      -- Fallback for Group 2 build slots if XML index was absent: KW uses 11..22, CC3 uses 13..24
      if g == 2 and (hudIdx == nil or hudIdx < 0) then
        local slotNum = tonumber(tostring(b.slot):match("SideBarButtonSlot(%d+)$"))
        if slotNum then
          hudIdx = (isKW and 10 or 12) + slotNum
        end
      end
      local entry = {
        slot = b.slot,
        name = slotDisplayName(b.slot),
        keyText = hotkeys.formatKey(b),
        binding = b,
        group = g,
        hudIdx = hudIdx,
        rowIndex = i,
      }
      if hudIdx ~= nil and hudIdx >= 0 then
        s.slotMap[g][tostring(hudIdx)] = entry
      end
    end
  end
end

local function populateGroupList(keepSelection)
  if not s then
    return
  end
  rebuildSlotMap()
  local slots = (game.hotKeySlots and game.hotKeySlots(s.group)) or {}
  s.rows = {}
  local items = {}
  for i, b in ipairs(slots) do
    local nm = slotDisplayName(b.slot)
    local kt = hotkeys.formatKey(b)
    if s.capturing and s.capturing.slot == b.slot then
      kt = tr({ "APT:Hotkeys_Mapping" }, "???")
    end
    local hudIdx = b.index
    local row = {
      slot = b.slot,
      name = nm,
      keyText = kt,
      binding = b,
      hudIdx = hudIdx,
      cols = { nm, kt },
    }
    s.rows[i] = row
    items[i] = row
  end

  if s.list then
    local prevSel = keepSelection and s.list:selected() or nil
    s.list:setItems(items, prevSel)
  end

  if s.allSlotsInstr and s.allSlotsInstr.alive then
    s.allSlotsInstr.visible = (s.group == 6)
  end
  if s.headers and s.headers.alive then
    s.headers:gotoAndStop("_show")
  end
  updateHudHighlights()
end

local function openReadyPop(row, rowIdx)
  if not s or not row or not s.root or not s.root.alive then
    return
  end
  hidePopups()
  s.capturing = {
    slot = row.slot,
    name = row.name,
    keyText = row.keyText,
    rowIndex = rowIdx,
    hudIdx = row.hudIdx,
    heldCtrl = false,
    heldAlt = false,
    heldShift = false,
  }
  if row.hudIdx ~= nil and s.group >= 1 and s.group <= 5 then
    s.selectedHudKey = tostring(s.group) .. ":" .. tostring(row.hudIdx)
  else
    s.selectedHudKey = (s.group == 6) and "6:0" or nil
  end
  populateGroupList(true)

  local ready = s.root:child("ReadyPop")
  if ready and ready.alive then
    ready.visible = true
    ready:gotoAndStop(21) -- settled `_show` frame
    setPopupFields(ready, {
      ["$chk:CurSlotName"] = row.name,
      ["$chk:CurHotkey"] = row.keyText,
      ["$chk:EditKeyCombo"] = tr({ "APT:Hotkeys_Mapping" }, "???"),
      ["$chk:EditKeyComboError"] = "",
      ["$PleaseEnterNewHotkey"] = tr({ "APT:PleaseEnterNewHotkey" }, "Please enter new hotkey (ESC to cancel)"),
      ["$HotkeySlot"] = tr({ "APT:HotkeySlot" }, "Command"),
      ["$HotkeyValue"] = tr({ "APT:HotkeyValue" }, "Hotkey"),
    })
    local main = ready:child("Main")
    local clearBtn = main and main:child("ClearHotkey")
    if clearBtn and clearBtn.alive then
      widgets.button(clearBtn, tr({ "APT:ClearHotkey" }, "Clear"), function()
        if not s or not s.capturing then
          return
        end
        local targetSlot = s.capturing.slot
        local targetName = s.capturing.name
        clearSingleSlotInEngine(targetSlot)
        s.capturing = nil
        hidePopups()
        populateGroupList(true)
        showSuccessPopup(targetName, tr({ "HOTKEY:UNASSIGNEDKEY" }, "--"))
      end)
    end
  end
end

function hotkeys.cancelCapture()
  if not s then
    return false
  end
  local wasCapturing = (s.capturing ~= nil)
  s.capturing = nil
  hidePopups()
  populateGroupList(true)
  return wasCapturing
end

function hotkeys.selectGroup(groupIdx, showKbPop)
  if not s then
    return false
  end
  local g = tonumber(groupIdx) or 1
  if g < 1 or g > 6 then
    g = 1
  end
  s.capturing = nil
  s.group = g
  s.selectedHudKey = (g == 6) and "6:0" or nil
  hidePopups()

  if s.groupCombo then
    s.groupCombo:select(g)
  end
  populateGroupList(false)

  if showKbPop and g == 6 and s.root and s.root.alive then
    local kbPop = s.root:child("KeyboardPop")
    if kbPop and kbPop.alive then
      kbPop.visible = true
      kbPop:gotoAndStop(19) -- settled `_show`
      setPopupFields(kbPop, {
        ["$ViewKeyOnlySelected"] = tr({ "APT:ViewKeyOnlySelected" }, "Keyboard Commands Selected"),
        ["$SelectHotkeyToAssign"] = tr({ "APT:SelectHotkeyToAssign" }, "Select a command on the left to assign a hotkey."),
      })
    end
  end
  return true
end

function hotkeys.resetDefaults()
  if not s then
    return
  end
  dialogs.confirm({
    title = "$HotkeysTab",
    message = tr({ "APT:CustomHotkeysDefaultsWarning" }, "This will reset all hotkeys to their default values. Are you sure?"),
    onYes = function()
      resetAllDefaultsInEngine()
      if s then
        s.capturing = nil
        hidePopups()
        populateGroupList(false)
      end
    end,
  })
end

function hotkeys.clearAll()
  if not s then
    return
  end
  dialogs.confirm({
    title = "$HotkeysTab",
    message = tr({ "APT:CustomHotkeysClearAllWarning" }, "This will clear the current settings for all hotkeys. Are you sure?"),
    onYes = function()
      if game.hotKeyEdit then
        game.hotKeyEdit("clearAll")
      end
      if s then
        s.capturing = nil
        hidePopups()
        populateGroupList(false)
      end
    end,
  })
end

local function wireHudDiagram(hudLayout)
  if not hudLayout or not hudLayout.alive then
    return
  end
  s.hudButtons = {}
  local isKW = widgets.isKW()

  for g = 1, 6 do
    local grpClip = hudLayout:child(tostring(g))
    if grpClip and grpClip.alive then
      grpClip:gotoAndStop(30)
      for _, ch in ipairs(grpClip:children()) do
        local idxNum = tonumber(ch.name)
        if ch.kind == "movieclip" and idxNum ~= nil then
          local errState = ch:child("ErrorUpState")
          if errState then
            errState.visible = false
          end

          if g == 6 and idxNum == 0 then
            local hKey = "6:0"
            s.hudButtons[hKey] = widgets.button(ch, "", function()
              hotkeys.selectGroup(6, true)
            end, {
              isKick = true,
              onHover = function(over)
                if over then
                  showHoverPopup(6, 0)
                else
                  hideHoverPopup()
                end
              end,
            })
          else
            -- Check whether this HUD button corresponds to a configurable slot in KW vs CC3:
            -- In Group 2: KW build slots are 11..22 (6..10 subtabs, 23..24 arrows);
            -- CC3 build slots are 13..24 (6 & 12 arrows, 7..11 subtabs).
            local entry = s.slotMap[g] and s.slotMap[g][tostring(idxNum)]
            local isNonBindableGroup2 = (g == 2) and (
              (isKW and ((idxNum >= 6 and idxNum <= 10) or idxNum == 23 or idxNum == 24))
              or ((not isKW) and (idxNum >= 6 and idxNum <= 12))
            )
            if entry and not isNonBindableGroup2 then
              local hKey = tostring(g) .. ":" .. tostring(idxNum)
              s.hudButtons[hKey] = widgets.button(ch, "", function()
                if s.group ~= g then
                  hotkeys.selectGroup(g, false)
                end
                local latest = s.slotMap[g] and s.slotMap[g][tostring(idxNum)]
                if latest and s.list then
                  s.list:select(latest.rowIndex)
                  openReadyPop(s.rows[latest.rowIndex] or latest, latest.rowIndex)
                end
              end, {
                isKick = true,
                onHover = function(over)
                  if over then
                    showHoverPopup(g, idxNum)
                  else
                    hideHoverPopup()
                  end
                end,
              })
            else
              -- Non-bindable decorative sub-tab or arrow on sidebar diagram: clicking selects Sidebar group
              widgets.button(ch, "", function()
                if s.group ~= g then
                  hotkeys.selectGroup(g, false)
                end
              end, { isKick = true, enabled = false })
            end
          end
        end
      end
    end
  end
end

function hotkeys.unmount()
  cancelSuccessTimer()
  if s and s.dynamicClips then
    for _, c in ipairs(s.dynamicClips) do
      if c and c.alive then
        c:remove()
      end
    end
  end
  s = nil
end

function hotkeys.mount(hostClip, parentScreen, opts)
  hotkeys.unmount()
  if not hostClip or not hostClip.alive then
    return false
  end
  opts = opts or {}
  local root = hostClip:child("CustomHotkeys") or hostClip
  s = {
    host = hostClip,
    root = root,
    screen = parentScreen or hostClip,
    standalone = opts.standalone == true,
    group = 1,
    rows = {},
    slotMap = {},
    hudButtons = {},
    dynamicClips = {},
    capturing = nil,
    selectedHudKey = nil,
    successTimer = nil,
  }

  -- Hide authoring debug buttons (`Test Success` / `Test Error` at bottom y ~ 674.8)
  for _, ch in ipairs(root:children()) do
    if ch.name == "" and ch.kind == "movieclip" and (ch.y or 0) > 600 then
      ch.visible = false
      ch.enabled = false
    elseif ch.name == "" and ch.kind == "button" then
      -- Background click-away catcher deselects active slot capture
      ch:on("click", function()
        if s and s.capturing then
          hotkeys.cancelCapture()
        end
      end)
    end
  end

  hidePopups()
  localizeStaticTexts(root, {
    ["$ShowKeyboardInstructions"] = tr({ "APT:ShowKeyboardInstructions" }, "Select a slot from the above list to assign a new hotkey."),
    ["$CustomHotkeysInstructions1"] = tr({ "APT:CustomHotkeysInstructions1", "APT:Hotkey_Instruction_1" }, "Select a command to configure hotkeys."),
  })

  local keyUi = root:child("KeyChangeUi")
  if keyUi and keyUi.alive then
    local fx = keyUi:child("Fx")
    if fx and fx.alive then
      fx:gotoAndStop(2)
      fx.visible = false
    end
    s.headers = keyUi:child("Headers")
    if s.headers and s.headers.alive then
      s.headers:gotoAndStop("_show")
      localizeStaticTexts(s.headers)
    end
    s.allSlotsInstr = keyUi:child("AllSlotsInstr")
    if s.allSlotsInstr and s.allSlotsInstr.alive then
      localizeStaticTexts(s.allSlotsInstr, {
        ["Plaese select a slot for the above list to begin assigning new Hotkeys."] =
          tr({ "APT:ShowKeyboardInstructions" }, "Select a slot from the above list to assign a new hotkey."),
      })
      s.allSlotsInstr.visible = false
    end

    -- Category/Group ComboBox (Groups 1..6)
    local comboItems = {}
    for i, gd in ipairs(GROUP_DEFS) do
      comboItems[i] = { label = tr(gd.keys, gd.fallback), value = gd.id }
    end
    local grpHolder = keyUi:child("GroupSelector")
    if grpHolder and grpHolder.alive then
      s.groupCombo = widgets.combobox(grpHolder, comboItems, 1, function(idx)
        hotkeys.selectGroup(idx, idx == 6)
      end, { maxVisible = 6 })
      if s.groupCombo and s.groupCombo.clip then
        table.insert(s.dynamicClips, s.groupCombo.clip)
      end
    end

    -- Command & Binding 2-column ListBox inside `KeyChangeUi.ListBoxes`
    local lbs = keyUi:child("ListBoxes")
    if lbs and lbs.alive then
      local refSub = nil
      local refHolder = nil
      for i = 1, 7 do
        local sub = lbs:child(tostring(i))
        if sub and sub.alive then
          if i <= 6 and not refHolder then
            local h = sub:child(tostring(i))
            if h and h.alive then
              refSub = sub
              refHolder = h
            end
          end
          sub.visible = false
          sub.enabled = false
        end
      end
      local rect = nil
      if refHolder and refHolder.alive then
        local x0, y0, x1, y1 = refHolder:localBounds()
        local sx = (refSub and refSub.scaleX) or 1
        local sy = (refSub and refSub.scaleY) or 1
        local ox = ((refSub and refSub.x) or 0) + ((x0 or 0) * sx)
        local oy = ((refSub and refSub.y) or 0) + ((y0 or 0) * sy)
        local w = (x0 and x1 and (x1 - x0) > 10) and ((x1 - x0) * math.abs(sx)) or 242
        local h = (y0 and y1 and (y1 - y0) > 10) and ((y1 - y0) * math.abs(sy)) or 360
        rect = { parent = lbs, x = ox, y = oy, w = w, h = h, screenName = lbs.screen }
      else
        rect = { parent = lbs, x = 0, y = 0, w = 242, h = 360, screenName = lbs.screen }
      end
      s.list = widgets.listbox(nil, {
        rect = rect,
        rowHeight = 22,
        fontSize = 12,
        columns = {
          { width = 140 },
          { width = 82 },
        },
        alwaysFireSelect = true,
        onSelect = function(idx, row)
          if row then
            openReadyPop(row, idx)
          end
        end,
      })
      if s.list and s.list.clip then
        table.insert(s.dynamicClips, s.list.clip)
      end
    end
  end

  -- Wire bottom `Defaults` and `ClearAll` buttons inside CustomHotkeys
  for _, ch in ipairs(root:children()) do
    if ch.kind == "movieclip" and (ch:child("Defaults") or ch:child("ClearAll")) then
      local defBtn = ch:child("Defaults")
      local clrBtn = ch:child("ClearAll")
      if defBtn then
        s.btnDefaults = widgets.button(defBtn, tr({ "APT:Defaults", "APT:ResetToDefaults" }, "Defaults"), function()
          hotkeys.resetDefaults()
        end)
      end
      if clrBtn then
        s.btnClearAll = widgets.button(clrBtn, tr({ "APT:ClearAll", "APT:Clear_All" }, "Clear All"), function()
          hotkeys.clearAll()
        end)
      end
      break
    end
  end

  rebuildSlotMap()
  s.hudLayout = root:child("HudLayout")
  wireHudDiagram(s.hudLayout)
  hotkeys.selectGroup(1, false)
  return true
end

function hotkeys.refresh()
  if s then
    populateGroupList(true)
  end
end

function hotkeys.isCapturing()
  return s ~= nil and s.capturing ~= nil
end

function hotkeys.finish(save)
  if game.hotKeyEdit then
    game.hotKeyEdit(save and "save" or "cancel")
  end
end

-- Handle keyboard input while mounted or standalone. Returns true when key is consumed.
function hotkeys.handleKey(key, down, repeated, shift, caps, ctrl, alt)
  if not s then
    return false
  end
  if dialogs.isOpen() then
    return false
  end
  if not s.capturing then
    return false
  end

  local cap = s.capturing
  if key == "ESC" or key == "ESCAPE" then
    if down then
      widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
      hotkeys.cancelCapture()
    end
    return true
  end

  -- Modifier keys: update live preview without capturing bare modifiers!
  local modKind = MODIFIER_KEYS[key]
  if modKind then
    if modKind == "ctrl" then
      cap.heldCtrl = down and true or false
    elseif modKind == "alt" then
      cap.heldAlt = down and true or false
    elseif modKind == "shift" then
      cap.heldShift = down and true or false
    end
    local ready = s.root and s.root.alive and s.root:child("ReadyPop") or nil
    if ready and ready.alive and ready.visible then
      local anyMod = cap.heldCtrl or cap.heldAlt or cap.heldShift
      local preview = anyMod
        and formatLiveCombo(cap.heldCtrl, cap.heldAlt, cap.heldShift, nil)
        or tr({ "APT:Hotkeys_Mapping" }, "???")
      setPopupFields(ready, {
        ["$chk:CurSlotName"] = cap.name,
        ["$chk:CurHotkey"] = cap.keyText,
        ["$chk:EditKeyCombo"] = preview,
        ["$chk:EditKeyComboError"] = "",
      })
    end
    return true
  end

  if not down or repeated then
    return true
  end

  local useCtrl = (ctrl or cap.heldCtrl) and true or false
  local useAlt = (alt or cap.heldAlt) and true or false
  local useShift = (shift or cap.heldShift) and true or false
  local ok = assignKeyInEngine(cap.slot, key, useCtrl, useAlt, useShift)
  if not ok then
    widgets.playSound("GuiDisabledCommandButtonClick", "Gui_ShellButtonClick")
    local ready = s.root and s.root.alive and s.root:child("ReadyPop") or nil
    if ready and ready.alive and ready.visible then
      setPopupFields(ready, {
        ["$chk:CurSlotName"] = cap.name,
        ["$chk:CurHotkey"] = cap.keyText,
        ["$chk:EditKeyCombo"] = "",
        ["$chk:EditKeyComboError"] = formatLiveCombo(useCtrl, useAlt, useShift, key),
      })
    end
    return true
  end

  local assignedName = cap.name
  s.capturing = nil
  hidePopups()
  populateGroupList(true)
  local newKeyStr = formatLiveCombo(useCtrl, useAlt, useShift, key)
  for _, r in ipairs(s.rows) do
    if r.slot == cap.slot then
      newKeyStr = r.keyText
      break
    end
  end
  widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
  showSuccessPopup(assignedName, newKeyStr)
  return true
end

-- --- Standalone Screen Controller Interface (`{ onShow, onHide, onKey }`) --------------------------

function hotkeys.onShow(screen, args)
  if game.hotKeyEdit then
    game.hotKeyEdit("begin")
  end
  hotkeys.mount(screen, screen, { standalone = true, args = args })
  if args and args.group then
    hotkeys.selectGroup(args.group)
  end
end

function hotkeys.onHide()
  hotkeys.unmount()
end

function hotkeys.onKey(screen, key, down, repeated, shift, caps, ctrl, alt)
  if hotkeys.handleKey(key, down, repeated, shift, caps, ctrl, alt) then
    return true
  end
  if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
    return true
  end
  if s and s.standalone and down and not repeated and (key == "ESC" or key == "ESCAPE") then
    hotkeys.finish(false)
    shell.back("options")
    return true
  end
  return false
end

function hotkeys.state()
  return s and {
    group = s.group,
    rows = s.rows,
    capturing = s.capturing and s.capturing.slot or nil,
    selected = s.list and s.list:selected() or nil,
  } or nil
end

return hotkeys
