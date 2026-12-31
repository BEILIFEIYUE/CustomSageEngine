-- hud/yuriko.lua -- the in-game interface of Uprising's Yuriko missions: what the movies' own scripts do when the player's faction is
-- "Yuriko". Her portrait, her ability, her powers and the button of her upgrades stand in a row in the middle of the bottom of the
-- screen, her health bar under them; there are no orders, no stances, no unit's name, no threat meter.
--
--   TacticalHUD            UseYurikoOffsets
--   SelectionDetails       the code of "_singleUnit" (frame 10)
--   PlayerPowersBar        CreateNewButtonSlot, SetButtonSlotCount (YurikoXoffset, YurikoYoffset)
--   PlayerPowerCommandButton  "bttn"'s first frame: no "background"
--   ExperiencePanel        its first frame's code
--
-- yuriko.is(faction); yuriko.place(screen); yuriko.panel(root) each update: the movie places its parts anew at each of its states;
-- yuriko.experience(stage) once; yuriko.powerSlot(i) -> x, y of the powers' i-th button (from 0); yuriko.powerButton(bttn) once.

local yuriko = {}

local POWERS_X, POWERS_Y, POWERS_STEP = 17, -130, 56	-- buttonSlotWidth 61 - 5

local PANEL_HIDDEN = { "advCommands", "basicCommands", "unitname", "health_background" }
local EXPERIENCE_HIDDEN = { "threatMeter", "playerExperienceMeter", "redAlertButton", "playerTechStoreButtonHighlight" }
local EXPERIENCE_MOVED = { playerTechStoreButton = { -163, -6 }, ugly = { -163, -6 }, helpSite = { -250, -120 } }

-- where UseYurikoOffsets puts the three, one after the other: half of main._width, all of main._height. Those are of what main holds
-- at that moment, not of the screen, and moving the first changes them for the others; the numbers for the others are measured: her
-- upgrades' button is then in the panel's round hole and her powers in its three empty places
local PLACES = { lowerSidebar = { 1365 / 2 }, expPanel = { 658 }, playerPowersBar = { 658, 818 } }

function yuriko.is(faction)
  return faction == "Yuriko"
end

local function hide(root, names)
  for _, name in ipairs(names) do
    local o = root:child(name)
    if o and o.visible then
      o.visible = false
    end
  end
end

function yuriko.place(screen)
  for name, at in pairs(PLACES) do
    local o = screen:find("main." .. name)
    if o then
      o.x, o.y = at[1], at[2] or o.y
    end
  end
end

-- o (its own size natural x naturalY) as large as _width and _height make it
local function size(o, width, height, natural, naturalY)
  o.scaleX, o.scaleY = width / natural, height / naturalY
end

function yuriko.panel(root)
  hide(root, PANEL_HIDDEN)
  local abilities, bar, portrait = root:child("abilities"), root:child("healthBar"), root:child("portrait")
  if abilities then
    abilities.x, abilities.y = -59, -73
  end
  if bar and bar.x ~= -54 then
    size(bar, 215, 8, 184, 8)
    bar.x, bar.y = -54, -17
  end
  if portrait and portrait.x ~= -126 then
    size(portrait, 61, 61, 100, 100)
    portrait.x, portrait.y = -126, -71
  end
end

function yuriko.experience(stage)
  hide(stage, EXPERIENCE_HIDDEN)
  for name, by in pairs(EXPERIENCE_MOVED) do
    local o = stage:child(name)
    if o then
      o.x, o.y = o.x + by[1], o.y + by[2]
    end
  end
end

function yuriko.powerButton(bttn)
  hide(bttn, { "background" })
end

function yuriko.powerSlot(i)
  return POWERS_X + i * POWERS_STEP, POWERS_Y
end

return yuriko
