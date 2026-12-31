-- tests/shell/skirmish7.lua -- CustomSageEngine (12-23): the skirmish's setup with seven rows, and a local player who watches six
-- computers on a map for six, in a window:
--
--   customsageengine.exe ... -win -xres 1280 -yres 720 -ra3ui tests/shell/skirmish7
--
-- With the mouse: the setup, a map for six: seven rows, the seventh closed while the local player plays; Observer: the
-- seventh opens, the other six computers of all four levels, a start position goes to the seventh; playing again closes it;
-- a map for two takes him and two computers; a map for twelve (its layout only): fourteen slots while he watches. BEGIN: the
-- game has six computers and the observer. The log has "[ra3lua] skirmish7: ..." lines, "skirmish7: N passed, M failed" at the end.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local skirmish = require("shell.skirmish")

local OBSERVER = -2
local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("skirmish7: " .. (ok and "PASS " or "FAIL ") .. text)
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
    return false
  end
  ui.input.click(x, y)
  return true
end

local function slots()
  local u = skirmish.ui()
  return u and u.slots or {}
end

local function has(menu, value)
  for _, v in ipairs(menu and menu.values or {}) do
    if v == value then
      return true
    end
  end
  return false
end

-- a drop-down menu's value chosen with the mouse; true once chosen
local function choose(menu, value)
  if not menu then
    return false
  end
  if menu:value() == value then
    menu:close(true)
    return true
  end
  if not menu:isOpen() then
    click(menu.button and menu.button:child("hitRegion"))
    return false
  end
  for i, v in ipairs(menu.values) do
    if v == value then
      menu.list:show(i)
      local entry = menu:entry(i)
      click(entry and entry:child("hitRegion"))
      return menu:value() == value
    end
  end
  return false
end

local function chooseMapFor(players)
  local m = nil
  for _, x in ipairs(skirmish.maps()) do
    if x.name == skirmish.setup().map then
      m = x
    end
  end
  if m and m.players == players then
    return true
  end
  for i, x in ipairs(skirmish.maps()) do
    if x.players == players then
      skirmish.chooseMap(i)
      return false
    end
  end
  return false
end

local LEVELS = { "easy", "medium", "hard", "brutal", "easy", "medium" }
local asked, held, begun = false, 0, false
local realMaps = nil

local steps = {
  { "the skirmish's setup", 30000, function()
      if not asked and shell.current() == "main" and not shell.busy() then
        asked = true
        shell.go("skirmish")
      end
      return shell.current() == "skirmish" and not shell.busy() and skirmish.ui() ~= nil
    end },
  { "a map for six: seven rows, the seventh closed and only that while the local player plays", 5000, function()
      return chooseMapFor(6) and #slots() == 7 and slots()[1].faction:value() ~= OBSERVER
             and #slots()[7].status.values == 1 and slots()[7].status:value() == "closed" and has(slots()[6].status, "hard")
    end },
  { "every row is on the screen, one under the other", 1000, function()
      local last = 0
      for i = 1, 7 do
        local _, y0, _, y1 = slots()[i].holder:bounds()
        if not y0 or y0 <= last or y1 > 645 then
          return false
        end
        last = y0
      end
      return true
    end },
  { "slot 1 Observer: the seventh row takes a computer", 8000, function()
      return choose(slots()[1].faction, OBSERVER) and has(slots()[7].status, "brutal")
    end },
}
for i = 2, 7 do
  steps[#steps + 1] = { "slot " .. i .. ": " .. LEVELS[i - 1], 8000, function()
    return choose(slots()[i].status, LEVELS[i - 1])
  end }
end
steps[#steps + 1] = { "a start position goes round to the seventh slot", 8000, function()
    local b = skirmish.ui().positions[1]
    if skirmish.setup().slots[7].position == 0 then
      return true
    end
    click(b.content or b.holder)
    return false
  end, function() return tostring(skirmish.setup().slots[7].position) end }
steps[#steps + 1] = { "(held for a picture, the seventh's list open)", 9000, function()
    held = held + 100
    if held == 100 then
      click(slots()[7].status.button:child("hitRegion"))
    end
    if held >= 8000 then
      slots()[7].status:close(true)
      return true
    end
    return false
  end }
steps[#steps + 1] = { "a faction again: the seventh closed; Observer again, and its computer", 12000, function()
    local st = skirmish.setup()
    if not realMaps then
      realMaps = "played"
    end
    if realMaps == "played" then
      if not choose(slots()[1].faction, -1) then
        return false
      end
      realMaps = st.slots[7].state == "closed" and "closed" or "still open"
      return false
    end
    return realMaps == "closed" and choose(slots()[1].faction, OBSERVER) and choose(slots()[7].status, "medium")
  end, function() return tostring(realMaps) end }
steps[#steps + 1] = { "a map for two: he and two computers, the fourth row closed", 5000, function()
    local st = skirmish.setup()
    return chooseMapFor(2) and st.slots[3].state ~= "closed" and st.slots[4].state == "closed"
           and has(slots()[3].status, "hard") and #slots()[4].status.values == 1
  end }
steps[#steps + 1] = { "a map for twelve: fourteen rows while he watches, twelve when he plays", 15000, function()
    local list, big = {}, nil
    for i, m in ipairs(skirmish.maps()) do
      list[i] = m
      if m.players == 12 then
        big = i
      end
    end
    if not big then
      local copy = {}
      for k, v in pairs(list[1]) do
        copy[k] = v
      end
      copy.name, copy.players = "test_twelve", 12
      list[#list + 1] = copy
      skirmish.useMaps(list)
      return false
    end
    if skirmish.setup().map ~= list[big].name then
      skirmish.chooseMap(big)
      return false
    end
    if not begun then
      begun = #slots() == 14 and has(slots()[13].status, "hard") and #slots()[14].status.values == 1
      return false
    end
    return choose(slots()[1].faction, -1) and #slots() == 12
  end, function() return #slots() .. " rows" end }
steps[#steps + 1] = { "a map for six again, Observer, six computers", 30000, function()
    if not (chooseMapFor(6) and #slots() == 7 and choose(slots()[1].faction, OBSERVER)) then
      return false
    end
    for i = 2, 7 do
      if not choose(slots()[i].status, LEVELS[i - 1]) then
        return false
      end
    end
    return true
  end }
steps[#steps + 1] = { "BEGIN: the game, six computers and the observer", 120000, function()
    if game.mode() == "shell" then
      if shell.current() == "skirmish" and not shell.busy() then
        click(skirmish.ui().play.content)
      end
      return false
    end
    if game.frame() < 60 then
      return false
    end
    local computers, watching = 0, 0
    for _, p in ipairs(game.players()) do
      if p.observer or p.side == "Observer" then
        watching = watching + 1
      else
        computers = computers + 1
      end
    end
    return computers == 6 and watching >= 1
  end, function() return game.mode() .. " frame " .. tostring(game.frame and game.frame()) .. ", " .. #game.players() .. " players" end }
steps[#steps + 1] = { "every computer has a base after 30 seconds", 90000, function()
    if game.frame() < 450 then
      return false
    end
    for _, p in ipairs(game.players()) do
      if not (p.observer or p.side == "Observer") and #game.objects{ owner = p.index } < 2 then
        return false
      end
    end
    return true
  end, function()
    local out = {}
    for _, p in ipairs(game.players()) do
      out[#out + 1] = tostring(p.name) .. " " .. tostring(p.side) .. " " .. #game.objects{ owner = p.index }
    end
    return table.concat(out, "; ")
  end }
steps[#steps + 1] = { "(held for a picture)", 7000, function()
    held = held + 100
    return held >= 14000
  end }

local current, waited = 1, 0
local id
id = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(id)
    print(string.format("skirmish7: %d passed, %d failed", passed, failed))
    ui.quit()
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
