-- tests/game/timers.lua -- CustomSageEngine (R7.6): the superweapons' timers (hud/timers.lua), as the scenario
-- tools/ra3/scenarios/hud_timers.txt sets them up (windowed): the local player's Proton Collider and Iron Curtain, the
-- enemy's Vacuum Imploder.
--   two stacks, 42 apart: the local player's of two timers (the second in the first's childStage), the enemy's of one;
--   each timer with its power's picture, its time ("m:ss", counting down) and its player's colour;
--   the mouse over the local player's stack opens it ("_down"), off it closes it ("_up");
--   once the Proton Collider is charged (the scenario skips its charge) its timer says 0:00 (12-27: as the original's,
--   the user's playtest 20, A20; CSE_RA3_TIMER_ZERO_TEXT_OLD=1: READY);
--   a click on it: the view goes to the Proton Collider.

local ui = require("ui")
local timers = require("hud.timers")

local me = game.localPlayer()
local memo = {}

local function expect(ok, text)
  return scenario.expect(ok, text)
end

local function center(obj)
  local x0, y0, x1, y1 = obj:bounds()
  return (x0 + x1) / 2, (y0 + y1) / 2
end

-- a click on an object of the interface, only when the mouse at its middle is over it
local function click(obj)
  if not obj or not obj.alive then
    return false
  end
  local x, y = center(obj)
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

-- the local player's timers and the others', bottom up
local function split()
  local mine, theirs = {}, {}
  for _, t in ipairs(timers.list()) do
    if t.owner == me then
      mine[#mine + 1] = t
    else
      theirs[#theirs + 1] = t
    end
  end
  return mine, theirs
end

local function colorOf(owner)
  local p = game.player(owner)
  return p and p.color % 0x1000000
end

local steps = {
  { "the interface is shown", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      memo.pc = scenario.unit("pc")
      return ui.screen("tacticalhud") ~= nil and memo.pc ~= nil
    end, 300 },
  { "two stacks: the local player's two timers, the enemy's one", function()
      local mine, theirs = split()
      memo.log = #mine .. " mine, " .. #theirs .. " theirs"
      if #mine ~= 2 or #theirs ~= 1 then
        return false
      end
      memo.mine, memo.theirs = mine, theirs
      return true
    end, 120 },
  { "the stacks 42 apart; the second timer in the first one's childStage", function()
      local a, b = memo.mine[1].clip, memo.theirs[1].clip
      local stage = a:find("childStage")
      memo.log = string.format("x %s and %s", tostring(a.x), tostring(b.x))
      return math.abs(math.abs(a.x - b.x) - 42) < 0.01 and stage ~= nil and memo.mine[2].clip.parent ~= nil
             and memo.mine[2].clip.parent.id == stage.id
    end, 10 },
  { "each with its power's picture, its time counting down and its player's colour", function()
      local all = {}
      for _, list in ipairs({ memo.mine, memo.theirs }) do
        for _, t in ipairs(list) do
          all[#all + 1] = t
        end
      end
      for _, t in ipairs(all) do
        local image = t.clip:find("image")
        local frame = t.clip:find("innerFrame")
        memo.log = string.format("%s: %s, image %s, colour %s (%s)", t.power, tostring(t.text),
                                 tostring(image and image.image), tostring(frame and frame.color),
                                 tostring(colorOf(t.owner)))
        if not (t.text and t.text:match("^%d+:%d%d$") and image and image.image and frame
                and frame.color == colorOf(t.owner) and t.color == colorOf(t.owner)) then
          return false
        end
      end
      return colorOf(memo.mine[1].owner) ~= colorOf(memo.theirs[1].owner)
    end, 10 },
  { "a while later the times are less", function()
      if not memo.first then
        memo.first = timers.list()[1].text
        memo.firstObject = timers.list()[1].object
        return false
      end
      for _, t in ipairs(timers.list()) do
        if t.object == memo.firstObject and t.text ~= memo.first then
          return true
        end
      end
      return false
    end, 120 },
  { "the mouse over the local player's stack opens it (_down, frames 2 to 7: the second timer up from 21 to 42)",
    function()
      local bottom = memo.mine[1].clip
      local x, y = center(bottom)
      ui.input.move(x, y)
      local h = ui.hover()
      memo.log = string.format("at %.0f,%.0f under the mouse %s; frame %s", x, y, tostring(h and h.name),
                               tostring(bottom.frame))
      return bottom.frame >= 2 and bottom.frame <= 7 and memo.mine[2].clip.frame >= 2 and memo.mine[2].clip.frame <= 7
    end, 60 },
  { "off it, it closes (_up, frames 8 to 12)", function()
      ui.input.move(640, 360)
      memo.log = "frame " .. tostring(memo.mine[1].clip.frame)
      return memo.mine[1].clip.frame >= 8 and memo.mine[2].clip.frame >= 8
    end, 60 },
  { "the Proton Collider charged: its timer says 0:00 (=1: READY)", function()
      local ready = game.ruleSwitch("CSE_RA3_TIMER_ZERO_TEXT_OLD") and "0:00" or ui.string("APT:READY")
      for _, t in ipairs(timers.list()) do
        if t.object == memo.pc then
          memo.log = tostring(t.text) .. " (" .. tostring(ready) .. ")"
          memo.pcClip = t.clip
          return ready ~= nil and t.text == ready
        end
      end
      return false
    end, 900 },
  { "a click on it (the mouse over its stack: open): the view goes to the Proton Collider", function()
      local x, y = center(memo.pcClip)
      ui.input.move(x, y)
      if memo.pcClip.frame < 2 or memo.pcClip.frame > 7 or memo.pcClip.playing then
        return false
      end
      local clicked = click(memo.pcClip)
      local h = ui.hover()
      local o = game.object(memo.pc)
      local c = game.pick(640, 360)
      local cx, cy = center(memo.pcClip)
      memo.log = string.format("clicked %s (under the mouse %s at %.0f,%.0f); view at %s,%s, the collider at %.0f,%.0f",
                               tostring(clicked), tostring(h and h.name), cx, cy, tostring(c.x), tostring(c.y), o.x, o.y)
      return c.x ~= nil and math.abs(c.x - o.x) < 60 and math.abs(c.y - o.y) < 60
    end, 120 },
}

-- --- running them --------------------------------------------------------------------------------

local current, since = 1, 0
local EVERY = 3

local function tick(t)
  local step = steps[current]
  if not step then
    return
  end
  since = since + EVERY
  local ok, done = pcall(step[2])
  if not ok then
    expect(false, step[1] .. ": " .. tostring(done))
    current, since, memo.log = current + 1, 0, nil
  elseif done then
    expect(true, step[1])
    current, since, memo.log = current + 1, 0, nil
  elseif since > step[3] then
    expect(false, step[1] .. " (not after " .. step[3] .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log = current + 1, 0, nil
  end
  if current > #steps and not memo.reported then
    memo.reported = true
    scenario.log("all steps done at frame " .. t)
  end
end

local frames = {}
for t = 30, 2970, EVERY do
  frames[t] = tick
end
return frames
