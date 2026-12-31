-- tests/window/dropdowns.lua -- CustomSageEngine (R10.11): the skirmish screen's drop-down menus opened, to look at
-- (-ra3ui tests/window/dropdowns, VK8_DUMP_DIR: the pictures): slot 1's faction menu (dropdown_faction), slot 1's team
-- menu (dropdown_team), slot 1's colour menu (dropdown_color). The log has each menu's list
-- settings (its construct event's: "dropdowns: faction m_BgVisible=...") and whether its background plate is shown.
-- Then it quits.

local ui = require("ui")
local shell = require("shell.shell")
local skirmish = require("shell.skirmish")

local function report(name, m)
  local clip = m and m.content and m.content:child("listbox")
  if not clip then
    print("dropdowns: " .. name .. ": no list")
    return
  end
  local keys = {}
  for k, v in pairs(clip:params() or {}) do
    keys[#keys + 1] = k .. "=" .. tostring(v)
  end
  table.sort(keys)
  local back = clip:child("background")
  print("dropdowns: " .. name .. " " .. table.concat(keys, " ") .. "; background " ..
        (back and tostring(back.visible) or "none") .. "; symbol " .. tostring(m.symbol))
end

print("dropdowns: shown " .. tostring(shell.start("skirmish")))
ui.after(3000, function()
  local u = skirmish.ui()
  for _, what in ipairs({ "status", "faction", "personality", "team", "color" }) do
    report(what, u.slots[1][what])
  end
  u.slots[1].faction:open()
end)
ui.after(4000, function()
  game.snapshot("dropdown_faction")
end)
ui.after(6000, function()
  local u = skirmish.ui()
  u.slots[1].faction:close()
  u.slots[1].team:open()
end)
ui.after(7000, function()
  game.snapshot("dropdown_team")
end)
ui.after(9000, function()
  local u = skirmish.ui()
  u.slots[1].team:close()
  u.slots[1].color:open()
end)
ui.after(10000, function()
  game.snapshot("dropdown_color")
end)
ui.after(12000, function()
  ui.quit()
end)
