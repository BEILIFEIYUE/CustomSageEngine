-- tests/shell/menu.lua -- CustomSageEngine (R7.7): the main menu played with the mouse, in a window:
--
--   customsageengine.exe ... -win -xres 1280 -yres 720 -ra3ui tests/shell/menu
--
-- starts the game's interface as main.lua does (the front end), then: the main menu is shown, the room placed in 3D;
-- the accordion's six headings with the game's strings; a click on VERSUS opens it (its three items shown, Skirmish
-- and Network enabled when their screens are there, Online not); a click on CAMPAIGN opens it and closes VERSUS;
-- a disabled item does nothing; CAMPAIGN closed again; the mouse finds the headings through the menu's perspective.
-- The wall: its six factories, an airship from each of the three of airships, bombs falling, more of them later; the
-- music: MenuTrack, one of its four tracks playing. Then EXIT ends the game. The log has "[ra3lua] menu: ..." lines, "menu: N passed, M failed" at the end.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local wallAnim = require("shell.wall")

-- the nodes MenuTrack's four tracks start at, and those of its path (the music's map)
local MENU_NODES = { [0] = true, [9] = true, [18] = true, [27] = true }
local bombsAtFirst = 0

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("menu: " .. (ok and "PASS " or "FAIL ") .. text)
  return ok
end

-- a click as the player clicks: at its middle, only when the mouse there is over it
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
    local over = ui.hover()
    print(string.format("menu: (not over %s at %.0f,%.0f: %s)", obj.name, x, y, over and over.name or "nothing"))
    return false
  end
  ui.input.click(x, y)
  return true
end

local steps = {}
local function step(ms, fn)
  steps[#steps + 1] = { ms = ms, fn = fn }
end

step(1500, function()
  local screen = ui.screen("feg_m_mainmenu3d")
  expect(shell.current() == "main" and screen ~= nil, "the main menu is shown")
  local wall = screen and screen:child("wallMC")
  expect(wall ~= nil and wall.yrotation == 328 and wall.z == 60, "the room in 3D (the wall turned 328, z 60)")
  local menu = mainmenu.menu()
  expect(menu ~= nil and #menu.cats == 6, "six headings")
  local label = menu and menu:heading(3):find("text_underMC.labelTF")
  expect(label ~= nil and label.text == ui.string("$Versus_MenuButton"), "VERSUS's label: " .. tostring(label and label.text))
  local w = wallAnim.state() or {}
  bombsAtFirst = w.bombs or 0
  expect(w.factories == 6 and w.blimps == 3 and (w.bombs or 0) >= 3, string.format(
    "the wall: %s factories, %s airships, %s bombs", tostring(w.factories), tostring(w.blimps), tostring(w.bombs)))
end)
step(500, function()
  local menu = mainmenu.menu()
  expect(click(menu:hitRegion(3)), "click: VERSUS")
end)
step(800, function()
  local menu = mainmenu.menu()
  local skirmish = menu.cats[3].items[1]
  expect(menu:isOpen(3) and menu:item(3, 1).visible and menu:item(3, 3).visible, "VERSUS open, its items shown")
  -- (R9.2: Network goes to the network games' lobby; R10.7: the test caught up with it)
  expect(skirmish.enabled == shell.has("skirmish") and not menu.cats[3].items[2].enabled
         and menu.cats[3].items[3].enabled == shell.has("lanlobby"),
         "Skirmish " .. (shell.has("skirmish") and "enabled" or "disabled") .. ", Online disabled, Network "
         .. (shell.has("lanlobby") and "enabled" or "disabled"))
  local _, y0 = menu:item(3, 1):bounds()
  local _, yh = menu:heading(4):bounds()
  expect(y0 ~= nil and yh ~= nil and yh > y0, "PROFILES moved down below VERSUS's items")
end)
step(300, function()
  local menu = mainmenu.menu()
  expect(click(menu:hitRegion(3, 2)), "click: Online (disabled)")
end)
step(400, function()
  expect(shell.current() == "main" and not shell.busy(), "nothing happened")
  local menu = mainmenu.menu()
  expect(click(menu:hitRegion(2)), "click: CAMPAIGN")
end)
step(800, function()
  local menu = mainmenu.menu()
  expect(menu:isOpen(2) and not menu:isOpen(3), "CAMPAIGN open, VERSUS closed")
  expect(menu.cats[2].items[1].enabled == shell.has("factionmenu")
         and menu.cats[2].items[2].enabled == shell.has("saveload")
         and menu.cats[2].items[4].enabled == shell.has("chapterselect"),
         "CAMPAIGN New, Load and Chapters match shell screens")
  expect(click(menu:hitRegion(2)), "click: CAMPAIGN again")
end)
step(800, function()
  local menu = mainmenu.menu()
  expect(not menu:isOpen(2) and not menu:item(2, 1).visible, "CAMPAIGN closed")
  expect(click(menu:hitRegion(3)), "click: VERSUS (open for the picture)")
end)
step(1500, function()
  local w = wallAnim.state() or {}
  expect((w.bombs or 0) > bombsAtFirst, string.format("more bombs: %s (%d at first), %s exploded", tostring(w.bombs),
                                                      bombsAtFirst, tostring(w.exploded)))
  local m = game.musicState()
  print(string.format("menu: music %s, node %d, sample %d, %.1f s, %d queued, output %s", m.event, m.node, m.sample,
                      m.seconds, m.queued, tostring(m.output)))
  -- (its first sample, or the next when the first is short)
  expect(m.event == "MenuTrack" and m.output and m.node >= 0 and m.node <= 32 and m.seconds > 0, string.format(
    "the music: MenuTrack (node %d, sample %d, %.1f s)", m.node, m.sample, m.seconds))
end)
step(100, function()
  print(string.format("menu: %d passed, %d failed", passed, failed))
  local menu = mainmenu.menu()
  click(menu:hitRegion(6))	-- EXIT
end)

local at = 0
for _, st in ipairs(steps) do
  at = at + st.ms
  ui.after(at, st.fn)
end
