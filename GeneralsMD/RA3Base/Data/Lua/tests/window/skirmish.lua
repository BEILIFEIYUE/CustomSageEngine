-- tests/window/skirmish.lua -- CustomSageEngine (R7.7): the skirmish's setup, to look at (-ra3ui tests/window/skirmish): the
-- screen as it starts; slot 2's menu open; a map for six, slot 3's menu open; a map for twelve (made up from the last
-- one: twelve start positions in a ring) with its two columns of six slots, slot 7's faction menu open. Then the game
-- ends.

local ui = require("ui")
local shell = require("shell.shell")
local skirmish = require("shell.skirmish")

print("skirmish view: shown " .. tostring(shell.start("skirmish")))
ui.after(3000, function()
  local u = skirmish.ui()
  print("skirmish view: " .. #u.slots .. " slots, " .. #u.positions .. " start positions")
  u.slots[2].status:open()
end)
ui.after(6000, function()
  local u = skirmish.ui()
  u.slots[2].status:close()
  for i, m in ipairs(skirmish.maps()) do
    if m.players == 6 then
      skirmish.chooseMap(i)
      break
    end
  end
  skirmish.ui().slots[3].status:open()
end)
ui.after(9000, function()
  skirmish.ui().slots[3].status:close()
  local maps = skirmish.maps()
  local twelve = {}
  for k, v in pairs(maps[#maps]) do
    twelve[k] = v
  end
  twelve.name, twelve.title, twelve.players, twelve.starts = "twelve", "Twelve", 12, {}
  for k = 1, 12 do
    local a = (k - 1) / 12 * math.pi * 2
    twelve.starts[k] = { x = 0.5 + 0.4 * math.cos(a), y = 0.5 + 0.4 * math.sin(a) }
  end
  maps[#maps + 1] = twelve
  skirmish.useMaps(maps)
  skirmish.chooseMap(#maps)
  print("skirmish view: two columns " .. tostring(skirmish.ui().big) .. ", " .. #skirmish.ui().slots .. " slots")
end)
ui.after(12000, function()
  skirmish.ui().slots[7].faction:open()
end)
ui.after(15000, function()
  ui.quit()
end)
