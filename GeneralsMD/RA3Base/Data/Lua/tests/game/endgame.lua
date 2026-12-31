-- tests/game/endgame.lua -- CustomSageEngine (R7.6): the end of the game (hud/endgame.lua), as tools/ra3/scenarios/
-- hud_victory.txt and hud_defeat.txt run it (windowed, at the game's own speed): the scenario kills one side; then
--   the end of the game is shown: "Victory" and VICTORIOUS, or "Defeat" and DEFEATED, as game.result() says; the
--   faction's picture; its half black background over the whole window;
--   it loops seven times, fades out and goes; the game goes on.

local ui = require("ui")
local endgame = require("hud.endgame")

local memo = {}

local function expect(ok, text)
  return scenario.expect(ok, text)
end

local function atDepth(obj, depth)
  for _, c in ipairs(obj:children()) do
    if c.depth == depth then
      return c
    end
  end
  return nil
end

local RANGES = { victory = { 11, 20, "APT:Victorious" }, defeat = { 21, 30, "APT:Defeat" } }

local steps = {
  { "the interface is shown", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      return ui.screen("tacticalhud") ~= nil
    end, 60 },
  { "the game ends for the local player: the end of the game is shown", function()
      local st = endgame.state()
      memo.log = "result " .. tostring(game.result())
      return st ~= nil and st.shown and ui.screen("tacticalendgamedialog") ~= nil
    end, 300 },
  { "its panel and text as the result says, the faction's picture", function()
      local result = game.result()
      local r = RANGES[result]
      local screen = ui.screen("tacticalendgamedialog")
      local panel = screen:child("panel")
      local image = panel:child("imageMC")
      local text = atDepth(panel, 5)
      local texts = {}
      for _, f in ipairs(text and text:children() or {}) do
        if f.kind == "text" then
          texts[#texts + 1] = f.text
        end
      end
      memo.log = string.format("%s: panel frame %d, image frame %d, texts %s", tostring(result), panel.frame, image.frame,
                               table.concat(texts, "/"))
      return r ~= nil and panel.frame >= r[1] and panel.frame <= r[2] and #texts == 2 and texts[1] == ui.string(r[3])
             and texts[2] == ui.string(r[3]) and image.frame <= 10
    end, 30 },
  { "its background over the whole window", function()
      local panel = ui.screen("tacticalendgamedialog"):child("panel")
      local x0, y0, x1, y1 = panel:child("background"):bounds()
      local w, h = ui.viewport()
      memo.log = string.format("%.0f,%.0f - %.0f,%.0f in %d x %d", x0, y0, x1, y1, w, h)
      return x0 <= 1 and y0 <= 1 and x1 >= w - 1 and y1 >= h - 1
    end, 30 },
  { "it loops seven times, fades out and goes; the game goes on", function()
      local st = endgame.state()
      memo.log = string.format("loops %d, closed %s", st.loops, tostring(st.closed))
      if st.closed and not ui.screen("tacticalendgamedialog") then
        memo.frame = memo.frame or game.frame()
        return st.loops == 6 and game.inGame()
      end
      return false
    end, 600 },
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
for t = 30, 870, EVERY do
  frames[t] = tick
end
return frames
