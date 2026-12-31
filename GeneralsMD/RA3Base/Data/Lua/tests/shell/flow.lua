-- tests/shell/flow.lua -- CustomSageEngine (R7.7): from a game to the front end, in a window:
--
--   customsageengine.exe ... -win -xres 1280 -yres 720 -ra3skirmish map_mp_2_feasel1 -ra3ui tests/shell/flow
--
-- starts the game's interface as main.lua does: the skirmish goes on, the in-game interface is shown by itself; Esc
-- opens the pause menu, its QUIT leaves the game; the front end shows its statistics (R7.7), the in-game interface
-- gone, the music StatsLoseTrack (the game was left); MAIN MENU: the main menu, its music MenuTrack. No front end music
-- in the game. Then EXIT ends the game. The log has "[ra3lua] flow: ..." lines, "flow: N passed,
-- M failed" at the end.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local pausemenu = require("hud.pausemenu")
local messagebox = require("shell.messagebox")
local postgame = require("shell.postgame")

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("flow: " .. (ok and "PASS " or "FAIL ") .. text)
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

local quitClicked = false
local quitConfirmed = false

-- steps, each tried every 100 ms until it is done (or its time is up)
local steps = {
  { "the game: the in-game interface shown by itself", 30000, function()
      return game.mode() == "game" and ui.screen("tacticalhud") ~= nil and shell.current() == nil
    end },
  { "no front end music in the game", 1000, function()
      return game.musicState().event ~= "MenuTrack"
    end },
  { "Esc: the pause menu", 5000, function()
      if not pausemenu.isOpen() then
        ui.input.key("ESC", true)
        ui.input.key("ESC", false)
        return false
      end
      return true
    end },
  { "click: QUIT -> confirm Quit; the game is left", 10000, function()
      if game.mode() == "game" then
        if messagebox.isOpen() then
          local mbtns = messagebox.buttons()
          if mbtns[1] and not quitConfirmed then
            quitConfirmed = click(mbtns[1].content)
          end
        else
          local b = pausemenu.button("exitButton")
          if b and not quitClicked then
            quitClicked = click(b.content)
          end
        end
        return false
      end
      return true
    end },
  { "the front end: the game's statistics, the in-game interface gone", 10000, function()
      local st = postgame.state()
      return game.mode() == "shell" and shell.current() == "postgame" and ui.screen("tacticalhud") == nil
             and st ~= nil and #st.players >= 2
    end },
  { "the statistics' music: StatsLoseTrack, playing", 15000, function()
      local m = game.musicState()
      return postgame.music() == "StatsLoseTrack" and m.event == "StatsLoseTrack" and m.output and m.seconds > 0.2
    end },
  { "MAIN MENU: the main menu", 10000, function()
      if shell.current() == "postgame" and not shell.busy() then
        click(postgame.buttons().mainMenu.content)
        return false
      end
      return game.mode() == "shell" and shell.current() == "main" and not shell.busy()
             and ui.screen("feg_m_mainmenu3d") ~= nil and mainmenu.menu() ~= nil
    end },
  { "the main menu's music: MenuTrack", 3000, function()
      return game.musicState().event == "MenuTrack"
    end },
}

local current, waited = 1, 0
local id
id = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(id)
    print(string.format("flow: %d passed, %d failed", passed, failed))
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
