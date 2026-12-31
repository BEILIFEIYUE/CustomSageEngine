-- tests/game/hudskin.lua -- CustomSageEngine (E262 12-14: the tester's report 4, the user's 12-13 "the radar's frame"): the upper sidebar's
-- frame and the radar cover's pictures at the player's faction's frame, as tools/ra3/scenarios/hudskin_soviet.txt /
-- hudskin_japan.txt set it up (the player Soviet / Japanese):
--   1. TacticalHUD's own upperSidebarLayer.upperSidebar.sidebarFrame at the faction's label (the movie: Allies 0, Soviet 10,
--      Japan 20; the frame read here counts from 1: 11, 21);
--   2. the radar's cover shut by hand (coverMC "_closing": new instances bottomImageMC / topImageMC): they go to the faction's label
--      (the radar's movie: Allies 0, Japan 10, Soviet 20), then opened again.
-- With HUDSKIN_OLD (tests/game/hudskinold.lua, CSE_RA3_HUD_FRAME_SKIN_OLD=1, the o runs): all in the Allies' frames (1..10).
-- No mouse wanted: it runs without graphics too. What it checks goes to scenario.expect.

local ui = require("ui")
local hud = require("hud.tactical")

local HEADLESS = game.launch and game.launch().headless
local OLD = rawget(_G, "HUDSKIN_OLD") == true
local MAIN_LABEL = { Allies = 0, Soviet = 10, Japan = 20 }     -- TacticalHUD's sidebarFrame (character 31)
local COVER_LABEL = { Allies = 0, Japan = 10, Soviet = 20 }    -- TacticalHUDRadar's cover picture (character 93)
local memo = {}

local function at(frame, label)
  if frame == nil then
    return false
  end
  -- (the calibration e262c1: the frames read here count from 1; left alone a clip plays its Allies' frames to their stop, 10)
  if OLD then
    return frame <= 10
  end
  return frame == label + 1
end

local function cover()
  local screen = ui.screen("tacticalhud")
  local stage = screen and screen:find("upperSidebarLayer.upperSidebar.radar")
  return stage and stage:find("coverMC")
end

local steps = {
  { "the interface shown", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, hud)
      end
      return ui.screen("tacticalhud") ~= nil
    end, 300 },
  { "the upper sidebar's frame at the faction's" .. (OLD and " (o: the first frame)" or ""), function()
      local faction = hud.faction()
      local frame = ui.screen("tacticalhud"):find("upperSidebarLayer.upperSidebar.sidebarFrame")
      memo.log = string.format("faction %s, game.hudFrameSkin %s, sidebarFrame %s at frame %s (label %s)", tostring(faction),
        tostring(game.hudFrameSkin and game.hudFrameSkin()), tostring(frame ~= nil), tostring(frame and frame.frame),
        tostring(MAIN_LABEL[faction]))
      scenario.log("hudskin: " .. memo.log)
      return faction ~= "Allies" and frame ~= nil and at(frame.frame, MAIN_LABEL[faction])
    end, 30 },
  { "the radar's cover shutting: its pictures at the faction's" .. (OLD and " (o: the first frame)" or ""), function()
      local mc = cover()
      if not mc then
        memo.log = "no coverMC"
        return false
      end
      if not memo.shut then
        memo.shut, memo.wait = true, 2
        mc:gotoAndPlay("_closing")
        return false
      end
      if memo.wait > 0 then
        memo.wait = memo.wait - 1
        return false
      end
      local faction = hud.faction()
      local seen, good = 0, 0
      local said = {}
      for _, name in ipairs({ "imageMC", "bottomImageMC", "topImageMC" }) do
        local c = mc:child(name)
        if c then
          seen = seen + 1
          good = good + (at(c.frame, COVER_LABEL[faction]) and 1 or 0)
          said[#said + 1] = name .. " " .. tostring(c.frame)
        end
      end
      memo.log = string.format("cover at %s: %s (label %s)", tostring(mc.frame), table.concat(said, ", "), tostring(COVER_LABEL[faction]))
      scenario.log("hudskin: " .. memo.log)
      return seen > 0 and good == seen
    end, 60 },
  { "the cover opened again", function()
      local mc = cover()
      if mc and not memo.opened then
        memo.opened = true
        mc:gotoAndPlay("_opening")
      end
      return mc ~= nil
    end, 30 },
}

local current, since = 1, 0
local EVERY = 3

local function tick(t)
  if HEADLESS then
    ui.update(EVERY * 1000 / 15)
  end
  local step = steps[current]
  if not step then
    return
  end
  since = since + EVERY
  local ok, done = pcall(step[2])
  if not ok then
    scenario.expect(false, step[1] .. ": " .. tostring(done))
    current, since, memo.log = current + 1, 0, nil
  elseif done then
    scenario.expect(true, step[1])
    if not HEADLESS and game.snapshot then
      game.snapshot(string.format("hudskin_%02d", current))
    end
    current, since, memo.log = current + 1, 0, nil
  elseif since > step[3] then
    scenario.expect(false, step[1] .. " (not after " .. step[3] .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log = current + 1, 0, nil
  end
end

local frames = {}
for t = 30, 570, EVERY do
  frames[t] = tick
end
return frames
