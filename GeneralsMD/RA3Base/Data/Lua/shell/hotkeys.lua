-- shell/hotkeys.lua -- CustomSageEngine (R11.3): the options' hotkeys tab (feg_m_optionsSettings' "hotkeysPanel"), the keys
-- of Red Alert 3's slots (its DefaultHotKeys, as the player changes them: GameClient/RA3HotKeys.h, game.hotKeySlots).
--
-- The panel, and what the screen's class did (done here; the original asked the game for HOTKEY_LABELS?Group=<n> and
-- HOTKEYS?Group=<n> and told it %StartMappingHotKey?|Group=<n>|KeyIndex=<i>, %ClearAllHotkeysSettings,
-- %DefaultHotkeysSettings, %SaveHotkeysSettings, %DetachMappingHotKey):
-- - six buttons for the groups (std_MouseButtons with the screen's HotkeytabButtonContentClip, the one shown selected):
--   "btnSideBar" (SideBar 1), "btnUnitCommands" (UnitCommands 2), "btnPlayerPowers" (PlayerPowersBar 4), "btnCamera"
--   (Camera 0), "btnBookmarks" (Bookmarks 3), "btnMisc" (Misc 5); SideBar's first;
-- - "lbHotkeys", a list (17 seen, 29 high; two columns: the slot's name HOTKEYNAME:<SLOT> 400 wide, its key 238 wide
--   after 5) with its scroll bar "sbHotkeys": the group's slots in their order (HotKeySlot's Index); a key: its
--   modifiers and key (HOTKEY:CTRL, HOTKEY:KEY_A ... joined by HOTKEY:SEPARATOR), none: HOTKEY:UNASSIGNEDKEY;
-- - "tfSideText" (and its shadow "tfSideTextShadow"): APT:HOTKEY_INSTRUCTION_1 ("Highlight a command and CLICK to
--   change."), while a slot waits for its key APT:HOTKEY_INSTRUCTION_2 ("Select a new key. Press ESC to cancel.");
-- - "btnClearAll" ($CLEAR_ALL): every slot without a key (asked first: APT:CUSTOMHOTKEYSCLEARALLWARNING).
-- A slot clicked waits for its key (its key shown as APT:HOTKEYS_MAPPING, "???"): the next key pressed, with the
-- modifiers held, is its key (a modifier pressed and let go alone: that modifier held, as force attack's CTRL); a slot
-- that had that key has none now. ESC gives it up. The options' DEFAULT on this tab: DefaultHotKeys' keys again (asked
-- first: APT:CUSTOMHOTKEYSDEFAULTSWARNING); CONFIRM saves them, BACK gives the changes up (shell/options.lua).
--
-- hotkeys.attach(panel) when the options screen is shown; hotkeys.detach(); hotkeys.key(name, down, repeated, ctrl, alt,
-- shift) -> whether it took the key (the screen's onKey gives it its keys first); hotkeys.defaults(); hotkeys.save(on).
-- For scripts (tests): hotkeys.group() -> the group shown, hotkeys.showGroup(n), hotkeys.rows() -> { { slot, name,
-- key }, ... } as shown, hotkeys.list() -> the list (cafe/listbox), hotkeys.mapping() -> the slot waiting for its key,
-- hotkeys.text() -> the side text, hotkeys.buttons() -> { groups = { [n] = button }, clearAll }.

local ui = require("ui")
local button = require("cafe.button")
local listbox = require("cafe.listbox")
local scrollbar = require("cafe.scrollbar")

local hotkeys = {}

local SCREEN = "feg_m_optionssettings"
local CONTENT = SCREEN .. ":HotkeytabButtonContentClip"
local GROUPS = {
  { holder = "btnSideBar", group = 1, label = "$SIDEBAR" },
  { holder = "btnUnitCommands", group = 2, label = "$UNIT_COMMANDERS" },
  { holder = "btnPlayerPowers", group = 4, label = "$PLAYER_POWERS" },
  { holder = "btnCamera", group = 0, label = "$CAMERA" },
  { holder = "btnBookmarks", group = 3, label = "$BOOKMARKS" },
  { holder = "btnMisc", group = 5, label = "$MISCELLANEOUS" },
}
local ENTRIES, ENTRY_HEIGHT = 17, 29
local COLUMNS = { { width = 400, left = 0, right = 0 }, { width = 238, left = 5, right = 0 } }
local MODIFIERS = { LCTRL = true, RCTRL = true, LALT = true, RALT = true, LSHIFT = true, RSHIFT = true }

local s = nil

local function str(key, fallback)
  return ui.string((key:gsub("^%$", ""))) or fallback or key
end

-- a slot's key as Red Alert 3 writes it ("Ctrl+A", "Alt", "--")
function hotkeys.keyText(b)
  if not b.assigned then
    return str("HOTKEY:UNASSIGNEDKEY", "--")
  end
  local parts = {}
  if b.ctrl then
    parts[#parts + 1] = str("HOTKEY:CTRL", "Ctrl")
  end
  if b.alt then
    parts[#parts + 1] = str("HOTKEY:ALT", "Alt")
  end
  if b.shift then
    parts[#parts + 1] = str("HOTKEY:SHIFT", "Shift")
  end
  if b.key ~= "KEY_NONE" then
    parts[#parts + 1] = str("HOTKEY:" .. b.key, (b.key:gsub("^KEY_", "")))
  end
  return table.concat(parts, str("HOTKEY:SEPARATOR", "+"))
end

local function setSideText(key)
  for _, name in ipairs({ "tfSideText", "tfSideTextShadow" }) do
    local field = s.panel:child(name)
    if field and field.kind == "text" then
      field.text = str(key) .. "&Outline"
    end
  end
  s.sideText = key
end

-- the group's slots in the list (keep: the place it is scrolled to)
local function fill(keep)
  s.rows = {}
  local names, keys = {}, {}
  for i, b in ipairs(game.hotKeySlots(s.group)) do
    local name = str("HOTKEYNAME:" .. string.upper(b.slot), b.slot)
    local key = hotkeys.keyText(b)
    if s.mapping and s.mapping.slot == b.slot then
      key = str("APT:HOTKEYS_MAPPING", "???")
    end
    s.rows[i] = { slot = b.slot, name = name, key = key }
    names[i] = name .. "&Outline"
    keys[i] = key .. "&Outline"
  end
  if s.list then
    s.list:setColumn(1, names)
    s.list:setColumn(2, keys)
    s.list:refresh()
    if not keep then
      s.list:select(nil)
      s.list:scroll(0)
    end
  end
end

local function stopMapping()
  if s.mapping then
    s.mapping = nil
    if s.list then
      s.list:select(nil)
    end
    fill(true)
  end
  setSideText("APT:HOTKEY_INSTRUCTION_1")
end

function hotkeys.showGroup(group)
  if not s then
    return false
  end
  s.mapping = nil
  s.group = group
  for n, b in pairs(s.groups) do
    b:setSelected(n == group)
  end
  fill(false)
  setSideText("APT:HOTKEY_INSTRUCTION_1")
  return true
end

local function startMapping(index)
  local row = s.rows and s.rows[index]
  if not row then
    return
  end
  s.mapping = { slot = row.slot, index = index }
  fill(true)
  setSideText("APT:HOTKEY_INSTRUCTION_2")
end

local function assign(name, ctrl, alt, shift)
  local m = s.mapping
  local ok = game.setHotKey(m.slot, name, ctrl, alt, shift)
  if not ok then
    ui.sound("GuiDisabledCommandButtonClick")
    return
  end
  s.mapping = nil
  if s.list then
    s.list:select(nil)
  end
  fill(true)
  setSideText("APT:HOTKEY_INSTRUCTION_1")
end

function hotkeys.key(name, down, repeated, ctrl, alt, shift)
  if not s or not s.mapping then
    return false
  end
  local m = s.mapping
  if name == "ESC" then
    if down then
      stopMapping()
    end
    return true
  end
  if MODIFIERS[name] then
    -- (a modifier pressed and let go with no other key between: that modifier held is the slot's key)
    if down and not repeated then
      m.modifier = name
    elseif not down and m.modifier == name then
      assign(name, false, false, false)
    end
    return true
  end
  if down and not repeated then
    m.modifier = nil
    assign(name, ctrl, alt, shift)
  end
  return true
end

function hotkeys.attach(panel)
  hotkeys.detach()
  if not panel then
    return false
  end
  s = { panel = panel, groups = {}, group = 1, rows = {} }
  for _, g in ipairs(GROUPS) do
    local b = button.make(panel:child(g.holder), g.label, function()
      hotkeys.showGroup(g.group)
    end, { content = CONTENT, selectable = true, click = "GuiShellMinorSelection", rollover = "" })
    if b then
      s.groups[g.group] = b
    end
  end
  local clip = panel:child("lbHotkeys")
  local p = clip and clip:params() or {}
  local bar = scrollbar.new(panel:child("sbHotkeys"))
  s.list = clip and listbox.new(clip, {
    columns = COLUMNS,
    entryHeight = ENTRY_HEIGHT,
    entries = ENTRIES,
    padding = 0,
    margin = tonumber(p.m_backgroundMargin) or 2,
    background = p.m_BgVisible == "true",
    alternate = p.m_alternateBackgroundColors == "true"
                and { tonumber(p.m_backgroundColor1) or 0x280607, tonumber(p.m_backgroundColor2) or 0 } or nil,
    scrollbar = bar,
    onSelect = function(_, index)
      if index then
        startMapping(index)
      end
    end,
  }) or nil
  if s.list and bar then
    bar:setSize(s.list.height)	-- (where the panel places it)
  end
  s.clearAll = button.make(panel:child("btnClearAll"), "$CLEAR_ALL", function()
    local messagebox = require("shell.messagebox")
    messagebox.show{ title = "APT:HOTKEYSTAB", text = "APT:CUSTOMHOTKEYSCLEARALLWARNING",
                     buttons = { { "APT:YES", function()
                       game.hotKeyEdit("clearAll")
                       stopMapping()
                       fill(true)
                     end }, { "APT:NO" } } }
  end)
  game.hotKeyEdit("begin")
  hotkeys.showGroup(1)
  return true
end

function hotkeys.detach()
  s = nil
end

-- (the options' DEFAULT on this tab) DefaultHotKeys' keys again, asked first
function hotkeys.defaults()
  if not s then
    return
  end
  local messagebox = require("shell.messagebox")
  messagebox.show{ title = "APT:HOTKEYSTAB", text = "APT:CUSTOMHOTKEYSDEFAULTSWARNING",
                   buttons = { { "APT:YES", function()
                     game.hotKeyEdit("defaults")
                     stopMapping()
                     fill(true)
                   end }, { "APT:NO" } } }
end

-- (the options' CONFIRM, BACK) the keys saved, or the changes given up
function hotkeys.save(on)
  game.hotKeyEdit(on and "save" or "cancel")
end

function hotkeys.group()
  return s and s.group
end

function hotkeys.rows()
  return s and s.rows or {}
end

function hotkeys.list()
  return s and s.list
end

function hotkeys.mapping()
  return s and s.mapping and s.mapping.slot
end

function hotkeys.text()
  return s and s.sideText
end

function hotkeys.buttons()
  return s and { groups = s.groups, clearAll = s.clearAll } or {}
end

return hotkeys
