-- tests/shell/lanplay.lua -- CustomSageEngine (R9.3): a network game being played, by three instances of the game on one machine
-- (tools/ra3/lan.sh's LAN_PLAY=1): set up by -lanTest (map_mp_4_feasel2, a computer in slot 2), then
--   the first instance (tests/shell/lanplayhost.lua): its interface (hud/tactical.lua); ENTER, typed "hello in the
--     game", ENTER: said to everyone, the line among the game's messages; the second instance's reply too;
--   the second (tests/shell/lanplayjoin.lua): the host's line among its messages; it replies (game.chat);
--   the third stops answering at frame 600 (-testHangAtFrame): the first two show the disconnect screen
--     (feg_m_disconnect: its name, the seconds left; picture lan_disconnect), the game waits; then it is dropped, the
--     screen goes, the game goes on;
--   the second gives up at frame 1500 (game.exitGame: its things destroyed for the others): its statistics, CONTINUE:
--     the network lobby again;
--   the first sees it defeated and goes on to frame 1800; then leaves too (the pause menu's QUIT): its statistics,
--     CONTINUE: the lobby.
-- The log has "[ra3lua] lanplay: ..." lines, "lanplay: N passed, M failed" at the end; the logic's CRCs compared
-- outside (tools/ra3/lan.sh: the same as far as both went).

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local postgame = require("shell.postgame")
local lanlobby = require("shell.lanlobby")
local chat = require("hud.chat")
local disconnect = require("hud.disconnect")
local pausemenu = require("hud.pausemenu")
local messagebox = require("shell.messagebox")

local HELLO = "hello in the game"
local REPLY = "reply from the joiner"
local HANG_FRAME = 600
local GIVE_UP_FRAME = 1500
local LAST_FRAME = 1800

return function(role)
  local host = role == "host"
  local passed, failed = 0, 0
  local function expect(ok, text)
    if ok then
      passed = passed + 1
    else
      failed = failed + 1
    end
    print("lanplay: " .. (ok and "PASS " or "FAIL ") .. role .. ": " .. text)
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

  local function heard(text)
    for _, m in ipairs(game.messages()) do
      if m.text:find(text, 1, true) then
        return true
      end
    end
    return false
  end

  local function type(text)
    for c in text:gmatch(".") do
      ui.input.key(c == " " and "SPACE" or c:upper(), true)
      ui.input.key(c == " " and "SPACE" or c:upper(), false)
    end
  end

  local joiner = nil		-- (the host) the second instance's player
  local typed, replied, shot, gaveUp = false, false, false, false

  local steps = {
    { "the game: four players, the interface", 90000, function()
        return game.mode() == "game" and ui.screen("tacticalhud") ~= nil and game.network() ~= nil
               and #game.players() >= 4 and game.frame() > 60
      end, function()
        return game.mode() .. ", " .. #game.players() .. " players"
      end },
  }
  if host then
    steps[#steps + 1] = { "ENTER: the chat, the line typed in it", 15000, function()
        if not chat.isOpen() then
          ui.input.key("ENTER", true)
          ui.input.key("ENTER", false)
          return false
        end
        if not typed then
          type(HELLO)
          typed = true
          game.snapshot("lan_chat")
        end
        return chat.text() == HELLO
      end }
    steps[#steps + 1] = { "ENTER: the line said, among the game's messages", 15000, function()
        if chat.isOpen() then
          ui.input.key("ENTER", true)
          ui.input.key("ENTER", false)
          return false
        end
        return heard(HELLO)
      end }
    steps[#steps + 1] = { "the joiner's reply", 30000, function()
        local ok = heard(REPLY)
        if ok then
          game.snapshot("lan_messages")
        end
        return ok
      end }
  else
    steps[#steps + 1] = { "the host's line among the messages; the reply said", 30000, function()
        if heard(HELLO) and not replied then
          replied = game.chat(REPLY)
        end
        return replied and heard(REPLY)
      end }
  end
  steps[#steps + 1] = { "the third stops answering: the disconnect screen, its name and the seconds left", 60000,
    function()
      if not disconnect.isShown() then
        return false
      end
      local rows = disconnect.rows()
      local r = rows[1]
      local ok = r ~= nil and r.name ~= "" and tonumber(r.time) ~= nil and ui.screen("feg_m_disconnect") ~= nil
      if ok and not shot then
        shot = true
        game.snapshot("lan_disconnect_" .. role)
      end
      return ok
    end, function()
      local info = game.network()
      return "frame " .. game.frame() .. ", disconnect " .. tostring(info and info.disconnect)
    end }
  steps[#steps + 1] = { "the third dropped: the screen gone, the game goes on", 100000, function()
      return not disconnect.isShown() and ui.screen("feg_m_disconnect") == nil and game.frame() > HANG_FRAME + 100
    end, function()
      return "frame " .. game.frame() .. ", rows " .. #disconnect.rows()
    end }
  if host then
    steps[#steps + 1] = { "the joiner gives up: defeated", 120000, function()
        if not joiner then
          for _, p in ipairs(game.players()) do
            if p.human and p.index ~= game.localPlayer() and p.side == "Japan" then
              joiner = p.index
            end
          end
        end
        local p = joiner and game.player(joiner)
        return p ~= nil and p.defeated
      end, function()
        return "frame " .. game.frame() .. ", joiner " .. tostring(joiner)
      end }
    steps[#steps + 1] = { "the game goes on to frame " .. LAST_FRAME, 60000, function()
        return game.frame() >= LAST_FRAME
      end }
    steps[#steps + 1] = { "QUIT (the pause menu): its statistics", 30000, function()
        if game.mode() == "game" then
          if messagebox.isOpen() then
            local mbtns = messagebox.buttons()
            click(mbtns[1] and mbtns[1].content)
          elseif not pausemenu.isOpen() then
            pausemenu.open()
          else
            local quit = pausemenu.button("exitButton")
            click(quit and quit.content)
          end
          return false
        end
        return shell.current() == "postgame" and not shell.busy() and postgame.state() ~= nil
      end, function()
        return game.mode() .. " " .. tostring(shell.current())
      end }
  else
    steps[#steps + 1] = { "gives up at frame " .. GIVE_UP_FRAME .. ": its statistics", 90000, function()
        if game.mode() == "game" and game.frame() >= GIVE_UP_FRAME and not gaveUp then
          gaveUp = game.exitGame()
        end
        return shell.current() == "postgame" and not shell.busy() and postgame.state() ~= nil
      end, function()
        return game.mode() .. " " .. tostring(shell.current()) .. " frame " .. game.frame()
      end }
  end
  steps[#steps + 1] = { "CONTINUE: the network lobby again", 20000, function()
      if shell.current() == "postgame" and not shell.busy() then
        local b = postgame.buttons()
        click(b and b.next and b.next.content)
        return false
      end
      return shell.current() == "lanlobby" and not shell.busy() and game.lan.isOpen() and lanlobby.ui() ~= nil
    end, function()
      return tostring(shell.current()) .. ", open " .. tostring(game.lan.isOpen())
    end }

  local current, waited = 1, 0
  local id
  id = ui.every(100, function()
    local st = steps[current]
    if not st then
      ui.cancel(id)
      print(string.format("lanplay: %d passed, %d failed", passed, failed))
      ui.after(3000, function()
        ui.quit()
      end)
      return
    end
    waited = waited + 100
    local ok, done = pcall(st[3])
    if not ok or done or waited > st[2] then
      local why = ""
      if ok and not done and st[4] then
        local fine, text = pcall(st[4])
        why = " (" .. tostring(text) .. ")"
      end
      expect(ok and done, st[1] .. (ok and why or (": " .. tostring(done))))
      current, waited = current + 1, 0
    end
  end)
end
