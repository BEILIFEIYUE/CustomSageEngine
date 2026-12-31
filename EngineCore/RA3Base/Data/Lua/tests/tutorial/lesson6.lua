-- tests/tutorial/lesson6.lua -- the co-commander's lesson (TUTORIAL_AICommander_Smith) with the map's own computer (AIP_T06_Coop):
-- the orders the lesson asks for are given, he does them with the units he makes himself. The log has what he has and does.
-- The first order is given by the mouse: the panel's button, then the ground, its cursor and circle meanwhile.
-- CAMPAIGN_FRAMES: the most frames it plays (9000).
local ui = require("ui")
require("main")
local shell = require("shell.shell")
local tutorial = require("hud.tutorial")

local launch = game.launch()
local last = launch.testFrames or 9000
if game.fastForward then
  game.fastForward(true)
end

local passed, failed = 0, 0
local function expect(ok, what)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print((ok and "lesson6: ok   " or "lesson6: FAIL ") .. what)
end

-- ("OBJECTIVE 01 - TAKE POSITION" -> "OBJECTIVE01")
local function idOf(o)
  return (tostring(o.id):upper():gsub("%s*%-.*$", ""):gsub("%s", ""))
end

local function status(tut, id)
  for _, o in ipairs(tut.objectives or {}) do
    if idOf(o) == id then
      return tostring(o.status or o.state or "")
    end
  end
  return ""
end

local function his(all)
  local n, list = {}, {}
  for _, id in ipairs(all) do
    local o = game.object(id)
    if o and not o.dead and o.playerName == "Player_2" then
      n[o.template] = (n[o.template] or 0) + 1
    end
  end
  for k, v in pairs(n) do
    list[#list + 1] = k .. "=" .. v
  end
  table.sort(list)
  return table.concat(list, " "), n
end

local function picture(name)
  if launch.testPictures then
    game.snapshot("lesson6_" .. name)
  end
end

local clicks, steps = 0, {}
local started, reported, ended, seen, orders = false, 0, false, {}, {}
local function finish()
  if ended then
    return
  end
  ended = true
  for _, id in ipairs { "OBJECTIVE01", "OBJECTIVE02", "OBJECTIVE03", "OBJECTIVE04", "OBJECTIVE05" } do
    expect(seen[id] == "completed", id .. " " .. tostring(seen[id]))
  end
  print(string.format("lesson6: DONE (%d passed, %d failed)", passed, failed))
  ui.quit()
end

ui.every(100, function()
  if ended then
    return
  end
  if not started then
    if game.mode() == "shell" and not shell.busy() then
      started = true
      expect(game.startTutorial(6) ~= false, "starts")
    end
    return
  end
  if game.mode() ~= "game" then
    if reported > 0 then
      finish()
    end
    return
  end
  local tut = game.tutorial()
  local frame = game.frame()
  for _, o in ipairs(tut.objectives or {}) do
    seen[idOf(o)] = tostring(o.status or o.state or "")
  end
  for _, h in ipairs(tut.hotSpots or {}) do
    if h.visible and not h.active then
      game.activateHotSpot(h.id)
    end
  end
  local function order(id, name, ...)
    if status(tut, id) == "active" and tut.coopAIOrder ~= name and (orders[id] or -300) + 150 < frame then
      orders[id] = frame
      print("lesson6: order " .. name .. " at " .. frame)
      game.setCoopAIOrder(name, ...)
    end
  end
  if status(tut, "OBJECTIVE01") == "active" and tut.coopAIOrder ~= "holdPosition" then
    clicks = clicks + 1
    local button = ui.screen("tacticalhud"):find("main.coOpAIOrderPanel.coopControl.holdPositionButton")
    if clicks == 1 then
      game.lookAt(344.6, 1672.1)
    elseif clicks == 4 then
      local x0, y0, x1, y1 = button:bounds()
      ui.input.move((x0 + x1) / 2, (y0 + y1) / 2)
      ui.input.click((x0 + x1) / 2, (y0 + y1) / 2)
    elseif clicks == 6 then
      steps.x, steps.y = game.toScreen(344.6, 1672.1)
      ui.input.win32("move", steps.x, steps.y)	-- (the engine's own mouse: the cursor and the circle are its)
    elseif clicks > 6 and clicks < 14 then
      ui.input.win32("move", steps.x + clicks % 2, steps.y)
    elseif clicks == 14 then
      local circles = game.rangeCircles and game.rangeCircles() or {}
      local c = circles[1]
      expect(#circles == 1 and math.abs((c.r or c.radius or 0) - 250) < 1, "one circle of 250 under the mouse (" .. #circles .. ")")
      print("lesson6: cursor " .. tostring(game.cursor and game.cursor()))
      expect(tostring(game.cursor()) == "RA3PlaceHoldBeacon", "the cursor of a holding's beacon")
      picture("aim")
    elseif clicks == 18 then
      print("lesson6: order holdPosition by the mouse at " .. frame)
      ui.input.click(steps.x, steps.y)
    end
  end
  if tut.coopAIOrder == "holdPosition" and not steps.done then
    steps.done = frame
    expect(tutorial.coopParts().beacon ~= nil, "its beacon")
  elseif steps.done and frame > steps.done + 30 and not steps.shot then
    steps.shot = true
    picture("ordered")
  end
  if status(tut, "OBJECTIVE02") == "active" then
    for _, id in ipairs(game.objects()) do
      local o = game.object(id)
      if o and not o.dead and o.template:find("AlliedBarracks") then
        order("OBJECTIVE02", "holdObject", o.x, o.y, id)
        break
      end
    end
  end
  order("OBJECTIVE03", "assault", 2353.7, 1855.1)
  order("OBJECTIVE04", "normal")
  if frame >= reported + 300 or reported == 0 then
    reported = frame
    local portrait = tutorial.coopParts().portrait
    local list = {}
    for k, v in pairs(seen) do
      list[#list + 1] = k .. ":" .. v
    end
    table.sort(list)
    print(string.format("lesson6: frame %d partner %s portrait %s order %s status %s | %s | %s", frame, tostring(tut.coopAIPresent),
      tostring(portrait and portrait.image), tostring(tut.coopAIOrder), tostring(tut.coopStatus), table.concat(list, " "), (his(game.objects()))))
  end
  if frame >= last then
    finish()
  end
end)
