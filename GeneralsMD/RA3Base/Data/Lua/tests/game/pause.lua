-- tests/game/pause.lua -- CustomSageEngine (R7.6): the pause menu (hud/pausemenu.lua), as tools/ra3/scenarios/hud_pause.txt
-- runs it (windowed):
--   Esc in the game opens it: the game stops (no logic frame goes by), what follows runs on the interface's time;
--   its buttons RESUME, SETTINGS, LOAD, SAVE, QUIT with the game's strings, SETTINGS, LOAD and SAVE disabled;
--   a line for each player (name, faction, colour), the lines with none hidden; the overview is the radar;
--   RESUME closes it and the game goes on; Esc opens it again and Esc closes it.

local ui = require("ui")
local pausemenu = require("hud.pausemenu")

local memo = {}

local function expect(ok, text)
  return scenario.expect(ok, text)
end

local function center(obj)
  local x0, y0, x1, y1 = obj:bounds()
  return (x0 + x1) / 2, (y0 + y1) / 2
end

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

local function label(name)
  local b = pausemenu.button(name)
  local field = b and b.content:find("labelMC.labelTF")
  return field and field.text
end

-- while the game stands still: the menu's content, then RESUME
local function whilePaused()
  expect(game.paused() and game.frame() == memo.stood,
         string.format("the game stands still (frame %d, then %d)", memo.stood, game.frame()))
  local labels = {}
  for _, b in ipairs({ { "resumeButton", "GUI:TacticalPauseDialogResumeButton" },
                       { "settingsButton", "GUI:TacticalPauseDialogOptionsButton" },
                       { "loadButton", "GUI:TacticalPauseDialogLoadButton" },
                       { "saveButton", "GUI:TacticalPauseDialogSaveButton" },
                       { "exitButton", "GUI:TacticalPauseDialogExitMissionButton" } }) do
    labels[#labels + 1] = tostring(label(b[1]))
    expect(label(b[1]) ~= nil and label(b[1]) == ui.string(b[2]), "the button " .. b[1] .. ": " .. tostring(label(b[1])))
  end
  expect(pausemenu.button("resumeButton").enabled and pausemenu.button("settingsButton").enabled
         and pausemenu.button("exitButton").enabled
         and not pausemenu.button("loadButton").enabled
         and not pausemenu.button("saveButton").enabled, "RESUME, SETTINGS and QUIT enabled, LOAD and SAVE not")
  local screen = ui.screen("igm_pausemenu")
  local ps = pausemenu.players()
  local ok, seen = true, {}
  for i = 0, 5 do
    local line = screen:find("skirmishMC.playerListMC." .. i)
    local p = ps[i + 1]
    if p then
      local name = line:find("nameMC.nameTF")
      local color = line:find("colorMC.colorMC")
      ok = ok and line.visible and name.text == p.name and color.color == p.color % 0x1000000
      seen[#seen + 1] = name.text
    else
      ok = ok and not line.visible
    end
  end
  expect(ok and #ps >= 2, "a line for each player (" .. table.concat(seen, ", ") .. "), the others hidden")
  local map = screen:child("missionMap")
  expect(map ~= nil and map.surface == "radar", "the overview is the radar")
  memo.clicked = click(pausemenu.button("resumeButton").content)
  expect(memo.clicked and not pausemenu.isOpen() and not game.paused(), "RESUME: the menu closes, the game goes on")
end

local steps = {
  { "the interface is shown", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      return ui.screen("tacticalhud") ~= nil
    end, 300 },
  { "Esc: the pause menu opens", function()
      ui.input.key("ESC", true)
      ui.input.key("ESC", false)
      memo.frame = game.frame()
      if pausemenu.isOpen() then
        -- (the logic stands still, at most a frame on: what follows on the interface's time)
        ui.after(300, function()
          memo.stood = game.frame()
          ui.after(800, whilePaused)
        end)
        return true
      end
      return false
    end, 30 },
  { "the logic goes on again", function()
      return memo.clicked and game.frame() > memo.frame + 3
    end, 900 },
  { "Esc: open again; Esc: closed", function()
      ui.input.key("ESC", true)
      ui.input.key("ESC", false)
      local opened = pausemenu.isOpen() and game.paused()
      ui.input.key("ESC", true)
      ui.input.key("ESC", false)
      return opened and not pausemenu.isOpen() and not game.paused()
    end, 30 },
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
