-- hud/aim.lua -- OpenCNC (R7.6): aiming something of the interface's at the ground (a power, a unit's ability, an
-- attack move): the next left click on the ground (outside the interface) gives the place to the aim's function; the
-- right button or Esc gives it up. One aim at a time; placing a building (hud/commandbar.lua) ends it too (ui.capture).
--
-- aim.start(what, fn(x, y, picked))   what: a name for it (aim.what()); fn gets the map's x, y and game.pick's table
-- aim.cancel()   aim.what() -> what is aimed, or nil   aim.key(name, down) -> whether it took the key (Esc)
-- aim.at(x, y) -> whether something was aimed: a place picked elsewhere (the radar: a place of the map) goes to it

local ui = require("ui")

local aim = {}

local current = nil

local function lost()
  current = nil
end

local function input(event, x, y)
  local a = current
  if not a then
    return false
  end
  if event == "press" or event == "rightPress" then
    return true
  elseif event == "rightRelease" then
    aim.cancel()
    return true
  elseif event == "release" then
    local at = game.pick(x, y)
    if at.x then
      aim.cancel()	-- (first: what it does may aim again)
      a.fn(at.x, at.y, at)
    end
    return true
  end
  return false
end

function aim.start(what, fn)
  aim.cancel()
  current = { what = what, fn = fn }
  ui.capture(input, lost)
end

function aim.cancel()
  if current then
    current = nil
    ui.capture(nil)
  end
end

function aim.at(x, y)
  local a = current
  if not a then
    return false
  end
  aim.cancel()
  a.fn(x, y, { x = x, y = y })
  return true
end

function aim.what()
  return current and current.what
end

function aim.key(name, down)
  if current and name == "ESC" then
    if down then
      aim.cancel()
    end
    return true
  end
  return false
end

return aim
