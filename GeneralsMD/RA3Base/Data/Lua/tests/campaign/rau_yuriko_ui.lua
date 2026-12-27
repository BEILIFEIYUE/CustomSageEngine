-- tests/campaign/rau_yuriko_ui.lua -- Uprising's Yuriko missions played with the mouse: she is selected and stays so
-- (TOGGLE_LOCK_CURRENT_SELECTION), the upper sidebar is gone (TOGGLE_RADAR_UI), her own interface is there (hud/yuriko.lua), her
-- orders and powers work from it. The environment's CAMPAIGN_MISSION: 13 (default; she has all her powers), 11 or 12.
-- Mission 12 begins with her frozen in her cell: its script puts Cryo Legionnaires into the four base defences round it (Allied01 - Setup
-- IFBDs), their 75s (ABD_AlliedLegionnaireWeapon) come faster than her tracker's 100 a second goes, by the 350 of her data (6D5BF0; 6E5100
-- in ra3ep1). Uprising's freeze is the disabled type 12, FROZEN (7F005F): she does not walk, but her powers ignore it
-- (DisabledTypesToIgnore="FROZEN"). Her blast stops the defences for 4 seconds (its ParalyzeNugget): then she thaws and may go
local ui = require("ui")
require("main")
local shell = require("shell.shell")

local number = game.launch().testMission or 13
local passed, failed = 0, 0
local function expect(ok, text)
  if ok then passed = passed + 1 else failed = failed + 1 end
  print(string.format("rau_yuriko_ui: %s %02d %s", ok and "PASS" or "FAIL", number, text))
end

local function selected()
  local ids = game.selection()
  return #ids == 1 and ids[1] or nil
end

local function clickOn(o)
  local x0, y0, x1, y1 = o:bounds()
  ui.input.move((x0 + x1) / 2, (y0 + y1) / 2)
  ui.input.click((x0 + x1) / 2, (y0 + y1) / 2)
end

local function ready(id, name)
  for _, p in ipairs(game.object(id).powers or {}) do
    if p.name == name then
      return p.ready >= 1
    end
  end
end

local W, H = 0, 0
-- a point of the window, its parts of the width and the height
local function point(x, y) return math.floor(W * x), math.floor(H * y) end
local yuriko, from
local steps = {}
local function step(wait, fn) steps[#steps + 1] = { wait = wait, fn = fn } end

step(30, function()
  W, H = ui.viewport()
  yuriko = selected()
  expect(game.player().side == "Yuriko", "the player's side is Yuriko")
  local hud = ui.screen("tacticalhud")
  expect(not hud:find("upperSidebarLayer").visible, "the upper sidebar is faded out")
  local panel = hud:find("main.lowerSidebar.selectionDetails")
  expect(not panel:child("advCommands").visible and not panel:child("basicCommands").visible, "no orders, no stances")
  local x0, _, x1 = panel:child("portrait"):bounds()
  expect(x0 > W * 0.3 and x1 < W * 0.5, "her portrait is left of the middle")
  ui.input.gameClick(point(0.4, 0.5))
  local x2, y2 = point(0.4, 0.4)
  local bx, by = point(0.2, 0.2)
  ui.input.gameDrag(bx, by, x2, y2)
  game.select({})
end)
local function sendHer()
  from = game.object(yuriko)
  local x, y = point(0.47, 0.58)
  ui.input.gameClick(x, y, true)
end
local function gone()
  local o = game.object(yuriko)
  return (o.x - from.x) ^ 2 + (o.y - from.y) ^ 2
end
step(10, function()
  expect(selected() == yuriko, "a click, a box and an empty selection leave her selected")
  sendHer()
end)
step(25, function()
  if number == 12 then
    expect(gone() < 1, "frozen in her cell she does not go")
  else
    expect(gone() > 100, "a right click moves her")
  end
end)

local function clickAt(x, y)
  ui.input.move(x, y)
  ui.input.click(x, y)
end

-- the window's point of the nearest thing in sight the power takes
local function targetOf(name)
  local best, bx, by, what
  local from = game.object(yuriko)
  for _, id in ipairs(game.objects({ x = from.x, y = from.y, radius = 150 })) do
    local o = id ~= yuriko and game.powerTakes(name, id, yuriko) and game.object(id)
    local sx, sy = nil, nil
    if o then
      sx, sy = game.toScreen(o.x, o.y)
    end
    if sx and sx > 20 and sx < W - 20 and sy > 20 and sy < H * 0.8 then
      local d = (o.x - from.x) ^ 2 + (o.y - from.y) ^ 2
      if not best or d < best then
        best, bx, by, what = d, math.floor(sx), math.floor(sy), o
      end
    end
  end
  return bx, by, what
end

-- her power used from its button; aimed: at something it takes, thrown: then at a place too
local function power(name, aimed, thrown)
  local used, target = true, nil
  step(5, function()
    local b = require("hud.powers").button(name)
    expect(b ~= nil and b.enabled, name .. " has its button")
    if not b then
      return
    end
    local x, y
    if aimed then
      x, y, target = targetOf(name)
      if not x then
        used = false
        print("rau_yuriko_ui: nothing in sight for " .. name)
        return
      end
    end
    clickOn(b)
    if aimed then
      clickAt(x, y)
    end
  end)
  step(20, function()
    if used then
      expect(ready(yuriko, name) == false, name .. " is used from its button")
    end
    if used and thrown then
      local o = game.object(target.id)
      expect(o and o.z > target.z + 40, "what she lifts is in the air")
      clickAt(point(0.5, 0.35))
    end
  end)
  if thrown then
    step(20, function()
      if used then
        local o = game.object(target.id)
        expect(not o or o.health <= 0 or o.z < target.z + 20, "the second click throws it")
      end
    end)
  end
end
if number == 13 then
  power("RA3_SpecialPower_ActivateYurikoShieldRank1")
  power("RA3_SpecialPower_ActivateYurikoLureRank1", true)
  power("RA3_SpecialPowerPsychicSlamSelect_Rank1", true, "RA3_SpecialPowerPsychicSlamThrow_Rank1")
end
step(5, function()
  clickOn(require("hud.selection").abilityButton())
end)
step(15, function()
  expect(ready(yuriko, "RA3_SpecialPower_PsyonicBlast_EP1") == false, "her blast is used from its button")
  if number ~= 12 then
    clickOn(require("hud.experience").storeButton())
  end
end)
if number == 12 then
  -- (40 frames after the blast she has thawed; the defences are back 60 after it)
  step(25, sendHer)
  step(20, function()
    expect(gone() > 100, "thawed by her blast, a right click moves her")
    clickOn(require("hud.experience").storeButton())
  end)
end
step(10, function()
  expect(require("hud.techstore").isOpen(), "the button of her upgrades opens them")
  expect(selected() == yuriko, "she is still selected")
end)

local list = {}
for _, f in ipairs(game.campaigns() or {}) do
  for i in ipairs(f.missions or {}) do
    list[#list + 1] = { f.faction, i }
  end
end
local phase, ticks, at, due = "start", 0, 1, 0	-- due: the frame of the step before; a step waits so many frames
ui.every(100, function()
  ticks = ticks + 1
  if phase == "start" then
    if game.mode() == "shell" and not shell.busy() then
      expect(game.startCampaignMission(list[number][1], list[number][2], "medium") == true, "starts")
      phase, ticks = "intro", 0
    end
  elseif phase == "intro" then
    local tut = game.mode() == "game" and game.tutorial()
    if tut and selected() and not tut.inputDisabled and not tut.letterbox then
      phase, due = "play", game.frame()
    elseif ticks > 900 then
      expect(false, "she is selected once the introduction is over")
      phase, at = "play", #steps + 1
    end
  elseif at > #steps then
    print(string.format("rau_yuriko_ui: DONE %02d (%d passed, %d failed)", number, passed, failed))
    ui.quit()
  elseif game.frame() >= due + steps[at].wait then
    due = game.frame()
    at = at + 1
    steps[at - 1].fn()
  end
end)
