-- tests/window/lan.lua -- CustomSageEngine (R9.2): the network games' screens, to look at (-ra3ui tests/window/lan; pictures
-- with game.snapshot into VK8_DUMP_DIR): the lobby (fe_lan_lobby); a game of our own, its setup (fe_lan_setup); its rules
-- tab (fe_lan_rules); the twelve-player map with its two columns of rows (fe_lan_setup12; only when the map is there:
-- tools/maps/add_start_positions.py); slot 2's menu open (fe_lan_slotmenu). Then the game ends.

local ui = require("ui")
local shell = require("shell.shell")
local lansetup = require("shell.lansetup")

local function after(ms, fn)
  ui.after(ms, function()
    local ok, why = pcall(fn)
    if not ok then
      print("lan view: " .. tostring(why))
    end
  end)
end

print("lan view: lobby shown " .. tostring(shell.start("lanlobby")))
game.lan.chat("a line said in the lobby")
after(2500, function()
  game.snapshot("fe_lan_lobby")
end)
after(3500, function()
  print("lan view: host " .. tostring(game.lan.host()))
end)
after(7000, function()
  print("lan view: setup shown " .. tostring(shell.current()))
  game.lan.setSlot(2, "hard")
  game.lan.chat("a line said in the setup")
end)
after(9000, function()
  game.snapshot("fe_lan_setup")
end)
after(10000, function()
  local u = lansetup.ui()
  if u and u.rulesTab then
    u.rulesTab.onClick(u.rulesTab)
  end
end)
after(11500, function()
  game.snapshot("fe_lan_rules")
end)
after(12500, function()
  local u = lansetup.ui()
  if u and u.mapTab then
    u.mapTab.onClick(u.mapTab)
  end
  print("lan view: twelve " .. tostring(game.lan.setMap("map_mp_12_feasel1")))
  for i = 3, 12 do
    game.lan.setSlot(i, i % 2 == 0 and "brutal" or "easy")
  end
end)
after(15000, function()
  local u = lansetup.ui()
  print("lan view: two columns " .. tostring(u and u.big) .. ", " .. (u and #u.slots or 0) .. " rows")
  game.snapshot("fe_lan_setup12")
end)
after(16000, function()
  local u = lansetup.ui()
  if u and u.slots[2] then
    u.slots[2].status:open()
  end
end)
after(17500, function()
  game.snapshot("fe_lan_slotmenu")
end)
after(19000, function()
  game.lan.close()
  ui.quit()
end)
