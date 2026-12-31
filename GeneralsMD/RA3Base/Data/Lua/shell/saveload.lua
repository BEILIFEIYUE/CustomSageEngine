-- shell/saveload.lua -- CustomSageEngine (R7.8 (3)): the replays (feg_m_saveLoadMenu in its replay mode, SAVEMODE_REPLAY), the
-- controller of the screen "saveload": from the main menu (PROFILES > Replay Theater, args { mode = "load" }) the
-- replays on file, one played back (LOAD) or deleted (DELETE); from the statistics (SAVE, args { mode = "save" }) the last
-- game's replay kept under a name; from the campaign (args { mode = "campaign_load" }) the saved games, one gone on with, and
-- the missions reached, one begun again.
--
-- The screen, and what its class (feg_m_saveLoadMenu) did with the game's SAVE_FILES (done here with game.replays()):
-- - the title bar "titleBarMC": REPLAYS ON FILE (load) or SAVE REPLAY (save);
-- - "saveFileList" (cafe/listbox.lua, its scroll bar "saveFileListScrollbar"): the files (those whose map is here: Zero
--   Hour's replays in the same folder are left out), four columns (name 300, map
--   314, time 110, date 76 and 26 to the right; Lucida Sans 14), 20 high, 19 of them seen (save: 17); under the
--   screen's own headings (Name, Mission, Time, Date). The last game's replay is "Last Replay". Saving, the first entry
--   is ** NEW SAVE FILE **; a file clicked puts its name in the field.
-- - saving: "SaveBottomImg" (New Saved Game) and the field "txt_saveFileName" (cafe/textinput.lua) for the name;
--   loading: "addCommentaryPanel" (a replay with commentary: not here, hidden);
-- - BACK ("button_Cancel": where it came from; ESC too), DELETE ("button_Delete": a file chosen; asks first,
--   shell/messagebox.lua), LOAD or SAVE ("button_SaveLoad"). LOAD plays the chosen replay back (a file whose map is not
--   here cannot be); SAVE keeps the last game's replay as the field's name (an existing file of that name: asks first),
--   then goes back.
--
-- For scripts (tests): saveload.state() -> { mode, files = { { file, name, map, time, date } }, selected (index in
-- files; nil: the new file / none), name (the field's) }; saveload.ui() -> { list, field, back, delete, action };
-- saveload.choose(file) -> whether it is in the list (selected as a click does).

local ui = require("ui")
local button = require("cafe.button")
local checkbox = require("cafe.checkbox")
local listbox = require("cafe.listbox")
local scrollbar = require("cafe.scrollbar")
local textinput = require("cafe.textinput")
local messagebox = require("shell.messagebox")

local saveload = {}

local SCREEN = "feg_m_saveloadmenu"
local COLUMNS = { { width = 300 }, { width = 314 }, { width = 110 }, { width = 76, right = 26 } }
local FONT = 14
local ENTRY_HEIGHT = 20
local ENTRIES = { load = 19, save = 17, campaign_load = 22 }

local s = nil

local function text(key)
  return ui.string((key:gsub("^%$", ""))) or key
end

local function setTitle(key)
  local bar = s.screen:child("titleBarMC")
  local title = text(key)
  for _, name in ipairs({ "titleTF", "shadowTF" }) do
    local field = bar and bar:find(name)
    if field and field.kind == "text" then
      field.text = name == "titleTF" and (title .. "&Outline") or title
    end
  end
end

local function hide(obj)
  if obj then
    obj.visible = false
  end
end

-- the files, the newest first (the last game's at the top); only Red Alert 3's (their maps here: the folder is the one
-- Zero Hour keeps its replays in too)
local function readFiles()
  if s and s.mode == "campaign_load" then
    local files = {}
    -- the games the missions' scripts saved (CustomSageEngine: RA3_*.sav), then the missions to begin again
    for _, g in ipairs((game.savedGames and game.savedGames()) or {}) do
      files[#files + 1] = { file = g.file, name = g.name, map = g.mapName, mapName = g.mapName, time = g.time, date = g.date,
                            game = true, playable = true }
    end
    for _, cs in ipairs((game.campaignSaves and game.campaignSaves()) or {}) do
      files[#files + 1] = {
        file = cs.id or cs.name,
        name = cs.name,
        map = cs.missionName or "",
        mapName = cs.missionName or "",
        time = cs.time or "",
        date = cs.date or "",
        faction = cs.faction,
        mission = cs.mission,
        difficulty = cs.difficulty,
        playable = true,
      }
    end
    return files
  end
  local files = {}
  for _, r in ipairs(game.replays()) do
    if r.playable then
      files[#files + 1] = r
    end
  end
  table.sort(files, function(a, b)
    if a.last ~= b.last then
      return a.last
    end
    if a.date ~= b.date then
      return a.date > b.date
    end
    if a.time ~= b.time then
      return a.time > b.time
    end
    return a.file < b.file
  end)
  return files
end

local function shownName(r)
  if r.name and r.name ~= "" then
    return r.name
  end
  return r.last and text("GUI:LastReplay") or r.file
end

-- the list's entries: (saving) the new file first, then the files
local function offset()
  return s.mode == "save" and 1 or 0
end

local function fileAt(index)
  return index and s.files[index - offset()]
end

local function updateButtons()
  local r = fileAt(s.list and s.list:selected())
  if s.delete then
    s.delete:enable(r ~= nil and not (s.mode == "save" and r.last))
  end
  if s.action then
    if s.mode == "load" or s.mode == "campaign_load" then
      s.action:enable(r ~= nil and r.playable)
    else
      s.action:enable(s.field ~= nil and #s.field:text() > 0)
    end
  end
end

local function fill()
  s.files = readFiles()
  if not s.list then
    return
  end
  local names, maps, times, dates = {}, {}, {}, {}
  if s.mode == "save" then
    names[1], maps[1], times[1], dates[1] = text("GUI:NEWSAVEGAME"), "", "", ""
  end
  for _, r in ipairs(s.files) do
    names[#names + 1] = shownName(r)
    maps[#maps + 1] = r.mapName or r.map
    times[#times + 1] = r.time
    dates[#dates + 1] = r.date
  end
  s.list:setColumn(1, names)
  s.list:setColumn(2, maps)
  s.list:setColumn(3, times)
  s.list:setColumn(4, dates)
  s.list:refresh()
  s.list:select(s.mode == "save" and 1 or (#s.files > 0 and 1 or nil))
  updateButtons()
end

local function back()
  local shell = require("shell.shell")
  messagebox.close()
  shell.go(s.from or "main")
end

local function load()
  local r = fileAt(s.list:selected())
  if not (r and r.playable) then
    return
  end
  if r.game then
    local ok, why = game.loadSavedGame(r.file)
    if not ok then
      messagebox.show { title = "APT:HEADERLOADGAME", text = tostring(why), buttons = { { "APT:OK" } } }
    end
    return
  end
  if s.mode == "campaign_load" then
    local shell = require("shell.shell")
    if shell.busy() then
      return
    end
    if game.setCampaignState then
      game.setCampaignState({
        faction = r.faction,
        mission = r.mission,
        difficulty = r.difficulty,
        hasContinue = true,
      })
    end
    messagebox.close()
    local isPureRau = game.uprisingMode and game.uprisingMode() == "pure"
    shell.go(isPureRau and "objectivesbriefing" or "missionbriefing", {
      faction = r.faction,
      mission = r.mission,
      difficulty = r.difficulty,
      playIntro = false,
      from = "saveload",
    })
    return
  end
  local ok, why = game.playReplay(r.file)
  if not ok then
    messagebox.show { title = "APT:ERRORLOADINGREPLAY", text = tostring(why), buttons = { { "APT:OK" } } }
  end
end

local function save()
  local name = s.field and s.field:text() or ""
  if #name == 0 then
    return
  end
  local function really()
    local ok, why = game.saveReplay(name)
    if ok then
      s.saved = name
      back()
    else
      messagebox.show { title = "APT:ERRORSAVINGREPLAY", text = tostring(why), buttons = { { "APT:OK" } } }
    end
  end
  for _, r in ipairs(s.files) do
    if r.file:lower() == name:lower() then
      messagebox.show { title = "APT:HEADERSAVEREPLAY", text = "APT:OVERWRITESAVECONFIRMATION",
                        buttons = { { "APT:YES", really }, { "APT:NO" } } }
      return
    end
  end
  really()
end

local function delete()
  local r = fileAt(s.list:selected())
  if not r then
    return
  end
  messagebox.show { title = "APT:DELETE", text = "APT:DELETEGAMECONFIRMATION", buttons = {
    { "APT:YES", function()
        local ok, why
        if r.game then
          ok, why = game.deleteSavedGame(r.file)
        elseif s and s.mode == "campaign_load" then
          ok = game.deleteCampaignSave and game.deleteCampaignSave(r.file)
          why = "campaign save delete failed"
        else
          ok, why = game.deleteReplay(r.file)
        end
        if not ok then
          print("saveload: " .. r.file .. " not deleted: " .. tostring(why))
        end
        if s then
          fill()
        end
      end },
    { "APT:NO" } } }
end

local function chosen(index)
  local r = fileAt(index)
  if s.mode == "save" and s.field then
    -- (an existing file: its name in the field, as SAVE_FILE_BY_INDEX gave it)
    if r and not r.last then
      s.field:setText(r.file)
    end
  end
  updateButtons()
end

function saveload.onShow(screen, args)
  args = args or {}
  local mode = "load"
  if args.mode == "save" then
    mode = "save"
  elseif args.mode == "campaign_load" then
    mode = "campaign_load"
  end
  s = { screen = screen, mode = mode, from = args.from }
  s.from = s.from or (s.mode == "save" and "postgame" or "main")
  setTitle(s.mode == "save" and "APT:HEADERSAVEREPLAY"
           or (s.mode == "campaign_load" and "APT:HEADERLOADGAME" or "APT:HEADERLOADREPLAY"))
  local commentaryPanel = screen:child("addCommentaryPanel")
  if commentaryPanel then
    commentaryPanel.visible = s.mode == "load"
    if s.mode == "load" then
      s.commentary = checkbox.new(commentaryPanel:child("addCommentaryCheckbox"), nil, {
        label = text("APT:ADDCOMMENTARYTOREPLAY") .. "&DropShadow",
      })
    end
  end
  local bottom = screen:child("SaveBottomImg")
  if bottom then
    bottom.visible = s.mode == "save"
  end
  -- the list
  local clip = screen:child("saveFileList")
  local p = clip and clip:params() or {}
  local bar = scrollbar.new(screen:child("saveFileListScrollbar"))
  local columns = {}
  for i, c in ipairs(COLUMNS) do
    columns[i] = { width = c.width, left = 0, right = c.right or 0, fontSize = FONT }
  end
  s.list = clip and listbox.new(clip, {
    columns = columns,
    entryHeight = ENTRY_HEIGHT,
    entries = ENTRIES[s.mode],
    padding = 0,
    margin = tonumber(p.m_backgroundMargin) or 2,
    background = p.m_BgVisible == "true",
    alternate = p.m_alternateBackgroundColors == "true"
                and { tonumber(p.m_backgroundColor1) or 0x280607, tonumber(p.m_backgroundColor2) or 0 } or nil,
    scrollbar = bar,
    onSelect = function(_, index)
      chosen(index)
    end,
  })
  if s.list and bar then
    bar.clip.x = clip.x + s.list.width - bar:width()
    bar.clip.y = clip.y
    bar:setSize(s.list.height)
  end
  -- the name (saving)
  local holder = screen:child("txt_saveFileName")
  if s.mode == "save" then
    s.field = holder and textinput.new(holder, {
      onChange = function()
        updateButtons()
      end,
      onEnter = function()
        save()
      end,
    })
  elseif holder then
    holder.visible = false
  end
  -- the buttons
  s.back = button.make(screen:child("button_Cancel"), "APT:CANCEL", back)
  s.delete = button.make(screen:child("button_Delete"), "APT:DELETE", delete)
  s.action = button.make(screen:child("button_SaveLoad"), s.mode == "save" and "APT:SAVE" or "APT:LOAD",
                         s.mode == "save" and save or load)
  fill()
end

function saveload.onKey(screen, name, down, repeated, shift, caps)
  if messagebox.isOpen() then
    return false
  end
  if s and s.field and s.field:key(name, down, repeated, shift, caps) then
    return true
  end
  if name == "ESC" and down and s then
    back()
    return true
  end
  return false
end

function saveload.onHide(screen)
  if s and s.field then
    s.field:close()
  end
  messagebox.close()
  s = nil
end

function saveload.state()
  if not s then
    return nil
  end
  local files = {}
  for i, r in ipairs(s.files or {}) do
    files[i] = { file = r.file, name = shownName(r), map = r.mapName or r.map, time = r.time, date = r.date,
                 playable = r.playable }
  end
  local sel = s.list and s.list:selected()
  local index = sel and sel - offset()
  return { mode = s.mode, files = files, selected = (index and index >= 1) and index or nil,
           name = s.field and s.field:text(), saved = s.saved,
           commentary = s.commentary and s.commentary:checked() or false }
end

function saveload.ui()
  return s and { list = s.list, field = s.field, back = s.back, delete = s.delete, action = s.action,
                 commentary = s.commentary }
end

-- a file chosen as a click on its entry does
function saveload.choose(file)
  if not (s and s.list) then
    return false
  end
  for i, r in ipairs(s.files) do
    if r.file == file then
      s.list:select(i + offset())
      chosen(i + offset())
      return true
    end
  end
  return false
end

saveload.SCREEN = SCREEN

return saveload
