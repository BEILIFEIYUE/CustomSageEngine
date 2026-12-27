-- tests/campaign/hud_fixes.lua -- in one campaign mission (CAMPAIGN_MISSION=1..27, as tests/campaign/one.lua): the
-- co-commander's portrait on his panel, the beacon of the order he is given, and the subtitles of a film on the radar.
-- With VK8_DUMP_DIR and CAMPAIGN_PICTURES (game.launch().testPictures) there are pictures too.
local ui = require("ui")
require("main")
local shell = require("shell.shell")
local tutorial = require("hud.tutorial")

local launch = game.launch()
local number = launch.testMission or 10
local SIDES = { "Soviet", "Allies", "Japan" }
local side, mission = SIDES[math.floor((number - 1) / 9) + 1], (number - 1) % 9 + 1
-- a film with its lines in one text, and one with a text for each line
local FILMS = { { "A01TH05", 2 }, { "A01TH08", 3 } }

local passed, failed = 0, 0
local function expect(ok, what)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print((ok and "hud_fixes: ok   " or "hud_fixes: FAIL ") .. what)
end

local function picture(name)
  if launch.testPictures then
    game.snapshot("hud" .. number .. "_" .. name)
  end
end

local function finish()
  print(string.format("hud_fixes: DONE (%d passed, %d failed)", passed, failed))
  ui.quit()
end

local steps, at, wait, film = {}, 1, 0, 0

local function beaconHere()
  local clip = tutorial.coopParts().beacon
  return clip and clip.alive and clip.visible and clip or nil
end

steps[1] = function()
  if game.mode() ~= "shell" or shell.busy() then
    return
  end
  local ok, why = game.startCampaignMission(side, mission, "medium")
  expect(ok == true, "starts " .. side .. " " .. mission .. " " .. tostring(why or ""))
  return true
end

steps[2] = function()
  if game.mode() ~= "game" or game.frame() < 60 or not ui.screen("tacticalhud") then
    return
  end
  local now = game.tutorial()
  if (now.uiHidden or now.letterbox or now.fadeAlpha > 0 or now.inputDisabled) and wait < 900 then
    return   -- (the opening still goes on)
  end
  -- (the opening's film is over, or stopped: the lines counted below are the test's)
  game.stopMovie()
  local tut = game.tutorial()
  print("hud_fixes: partner", tostring(tut.coopAIPresent), "portrait", tostring(tut.coopCommanderPortrait))
  if tut.coopAIPresent then
    local portrait = tutorial.coopParts().portrait
    expect(portrait ~= nil and portrait.image == tut.coopCommanderPortrait and tut.coopCommanderPortrait ~= "",
      "the panel has the portrait " .. tostring(portrait and portrait.image))
    expect(beaconHere() == nil, "no beacon before an order")
  end
  return true
end

-- as a player gives it: a click on the panel's button, a click on the ground
steps[3] = function()
  if not game.tutorial().coopAIPresent then
    at = 6
    return
  end
  local button = ui.screen("tacticalhud"):find("main.coOpAIOrderPanel.coopControl.assaultButton")
  if wait == 1 then
    local x0, y0, x1, y1 = button:bounds()
    ui.input.move((x0 + x1) / 2, (y0 + y1) / 2)
    ui.input.click((x0 + x1) / 2, (y0 + y1) / 2)
  elseif wait == 6 then
    local w, h = ui.viewport()
    steps.wx, steps.wy = w * 0.45, h * 0.45
    ui.input.move(steps.wx, steps.wy)
    ui.input.click(steps.wx, steps.wy)
  end
  return wait >= 8
end

steps[4] = function()
  if wait == 6 then
    local clip = beaconHere()
    local tut = game.tutorial()
    local tut = game.tutorial()
    if tutorial.isElementDisabled("coopaiassaultorderbutton") or tutorial.isElementDisabled("coopaiaassaultorderbutton") then
      -- (the Allies' fourth: the map's scripts turn the button off)
      expect(clip == nil and tut.coopAIOrder == "normal", "the assault's button is off here: no beacon")
      return
    end
    expect(clip ~= nil and tutorial.coopParts().beaconSymbol == "AIAssaultBeaconIndicator", "an assault's beacon")
    if clip then
      local x0, y0, x1, y1 = clip:bounds()
      -- (the camera may have gone on since the click)
      local wx, wy = game.toScreen(tut.coopAITargetX, tut.coopAITargetY)
      expect(wx and wx > x0 - 4 and wx < x1 + 4 and math.abs(wy - y1) < 12,
        string.format("it stands where the order was given: %s,%s in %.0f..%.0f,%.0f..%.0f", tostring(wx), tostring(wy), x0, x1, y0, y1))
    end
    picture("assault")
  elseif wait == 16 then
    -- one on an object: over it. An enemy's, the nearest building: the button takes no thing of the player's own
    -- (AttachableObjectFilter), and an order on what is no enemy of the partner's ends at once (0x8A9A00)
    local tut, least = game.tutorial(), nil
    for _, id in ipairs(game.objects()) do
      local o = game.object(id)
      if o and not o.dead and o.structure and o.relationship == "enemies" then
        local far = (o.x - tut.coopAITargetX) ^ 2 + (o.y - tut.coopAITargetY) ^ 2
        if not least or far < least then
          steps.on, least = id, far
        end
      end
    end
    if steps.on then
      game.lookAt(game.object(steps.on).x, game.object(steps.on).y)
    end
    if not steps.on then
      return true
    end
    local o = game.object(steps.on)
    game.setCoopAIOrder("assault", o.x, o.y, steps.on)
  elseif wait == 22 then
    local clip = beaconHere()
    local o = game.object(steps.on)
    local _, _, _, y1 = 0, 0, 0, 0
    if clip then
      _, _, _, y1 = clip:bounds()
    end
    local _, wy = game.toScreen(o.x, o.y)
    expect(clip ~= nil and wy and y1 < wy, string.format("one on an object stands over it: %.0f < %s", y1, tostring(wy)))
    picture("object")
  end
  return wait >= 30
end

steps[5] = function()
  if wait == 1 then
    local camera = game.camera()
    game.setCoopAIOrder("holdPosition", camera.x, camera.y)
  elseif wait == 8 then
    expect(beaconHere() ~= nil and tutorial.coopParts().beaconSymbol == "AIHoldBeaconIndicator", "a holding's beacon")
    picture("hold")
  elseif wait == 16 then
    game.setCoopAIOrder("normal")
    return true
  end
end

steps[6] = function()
  if wait < 6 then
    return
  end
  expect(beaconHere() == nil, "the beacon goes with the order")
  return true
end

steps[7] = function()
  film = film + 1
  if not FILMS[film] then
    return finish()
  end
  steps.seen = {}
  game.tutorialConfigure { radarMovie = FILMS[film][1] }
  return true
end

steps[8] = function()
  -- its own lines: the mission says things too, and the older lines go after 20 s
  local lines = game.movieSubtitles(FILMS[film][1])
  local seen, order = steps.seen, true
  for _, text in ipairs(game.tutorial().subtitleLines or {}) do
    for i, line in ipairs(lines) do
      if text == line.text and not seen[i] then
        seen[i] = wait * 0.05
      end
    end
  end
  if #seen < #lines and wait < 300 then
    return
  end
  for i, line in ipairs(lines) do
    print(string.format("hud_fixes: line due %.1f seen %.1f %s", line.startTime, seen[i] or -1, line.text))
    order = order and seen[i] ~= nil and seen[i] > line.startTime - 0.3 and not line.text:find("[", 1, true)
  end
  expect(#lines == FILMS[film][2] and order, FILMS[film][1] .. ": all its lines, none before its time")
  expect(tutorial.subtitleStage() ~= nil, "the panel is there")
  picture("film" .. film)
  at = 7
  wait = 0
end

local total = 0
ui.every(50, function()
  total = total + 1
  wait = wait + 1
  if total > 3000 then
    expect(false, "in time (step " .. at .. ")")
    return finish()
  end
  if steps[at] and steps[at]() then
    at = at + 1
    wait = 0
  end
end)
