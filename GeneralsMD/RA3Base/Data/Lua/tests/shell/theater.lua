-- tests/shell/theater.lua -- CustomSageEngine (R7.8 (3)): the Replay Theater, in a window:
--
--   customsageengine.exe ... -win -xres 1280 -yres 720 -ra3ui tests/shell/theater
--
-- (after tests/shell/replay.lua, which keeps the replay REPLAY). With the mouse: PROFILES > Replay Theater: the replays
-- on file (REPLAYS ON FILE), REPLAY among them; a copy of the last game's replay (DOOMED, game.saveReplay: what this test
-- may delete) chosen, DELETE: the question, YES: it is gone (from the list and the folder); REPLAY chosen, LOAD: it is
-- played back, the replay control panel's button makes it fast (and its picture shows so), on to its end; back in the
-- replays on file; BACK: the main menu; EXIT. The log has "[ra3lua] theater: ..." lines, "theater: N passed, M
-- failed" at the end.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local saveload = require("shell.saveload")
local messagebox = require("shell.messagebox")
local replay = require("hud.replay")

local REPLAY = "ocn_ra3_replay_test"
local DOOMED = "ocn_ra3_replay_test_delete"

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("theater: " .. (ok and "PASS " or "FAIL ") .. text)
  return ok
end

local function click(obj)
  if not obj or not obj.alive then
    return false
  end
  local x0, y0, x1, y1 = obj:bounds()
  if not x0 then
    return false
  end
  local x, y = (x0 + x1) / 2, (y0 + y1) / 2
  ui.input.move(x, y)
  local h = ui.hover()
  while h and h.id ~= obj.id do
    h = h.parent
  end
  if not h then
    return false
  end
  ui.input.click(x, y)
  return true
end

local function indexOf(file)
  local st = saveload.state()
  for i, f in ipairs(st and st.files or {}) do
    if f.file == file then
      return i
    end
  end
end

-- a file's entry clicked (scrolled into view first)
local function pick(file)
  local i = indexOf(file)
  local list = saveload.ui().list
  if not i then
    return false
  end
  list:show(i)
  click(list:entry(i):child("hitRegion"))
  return saveload.state().selected == i
end

local function onDisk(file)
  for _, r in ipairs(game.replays()) do
    if r.file == file then
      return true
    end
  end
  return false
end

local memo = {}

local steps = {
  { "the main menu", 30000, function()
      if not memo.copied then
        memo.copied = game.saveReplay(DOOMED)
      end
      return shell.current() == "main" and not shell.busy() and mainmenu.menu() ~= nil and onDisk(DOOMED)
    end },
  { "PROFILES > Replay Theater: REPLAYS ON FILE, " .. REPLAY .. " among them", 10000, function()
      local menu = mainmenu.menu()
      if shell.current() == "saveload" then
        local st = saveload.state()
        return not shell.busy() and st and st.mode == "load" and indexOf(REPLAY) ~= nil and indexOf(DOOMED) ~= nil
      end
      if menu and not menu:isOpen(4) then
        click(menu:hitRegion(4))
      elseif menu and not memo.opened then
        memo.opened = click(menu:hitRegion(4, 4))
      end
      return false
    end },
  { DOOMED .. " chosen, DELETE: the question; YES: gone", 15000, function()
      if not memo.asked then
        if not pick(DOOMED) then
          return false
        end
        click(saveload.ui().delete.content)
        memo.asked = messagebox.isOpen()
        return false
      end
      if messagebox.isOpen() then
        local st = messagebox.state()
        memo.question = st and st.text
        click(messagebox.buttons()[1].content)
        return false
      end
      return indexOf(DOOMED) == nil and not onDisk(DOOMED) and memo.question ~= nil
    end },
  { REPLAY .. " chosen, LOAD: played back, with the replay control panel", 120000, function()
      local r = game.replay()
      if r then
        return game.mode() == "game" and replay.button() ~= nil and r.file == REPLAY
      end
      if shell.current() == "saveload" and not shell.busy() and not memo.loaded then
        if pick(REPLAY) then
          memo.loaded = click(saveload.ui().action.content)
        end
      end
      return false
    end },
  { "the panel's button: fast (its picture too)", 10000, function()
      if not replay.fast() then
        click(replay.button())
        return false
      end
      return true
    end },
  { "fast, on to its end; then the replays on file again", 120000, function()
      local r = game.replay()
      if r then
        memo.last = r.frame
        return false
      end
      return game.mode() == "shell" and shell.current() == "saveload" and not shell.busy() and
             saveload.state().mode == "load"
    end },
  { "BACK: the main menu", 15000, function()
      if shell.current() == "saveload" and not shell.busy() then
        click(saveload.ui().back.content)
        return false
      end
      return shell.current() == "main" and not shell.busy() and mainmenu.menu() ~= nil
    end },
}

local current, waited = 1, 0
local id
id = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(id)
    print(string.format("theater: %d passed, %d failed", passed, failed))
    local menu = mainmenu.menu()
    if not (menu and click(menu:hitRegion(6))) then
      ui.quit()
    end
    return
  end
  waited = waited + 100
  local ok, done = pcall(st[3])
  if not ok or done or waited > st[2] then
    expect(ok and done, st[1] .. (ok and "" or (": " .. tostring(done))))
    current, waited = current + 1, 0
  end
end)
