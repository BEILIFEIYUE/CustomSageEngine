-- hud/aim.lua -- OpenCNC (R7.6): aiming something of the interface's at the ground (a power, a unit's ability, an
-- attack move): the next left click on the ground (outside the interface) gives the place to the aim's function; the
-- right button or Esc gives it up. One aim at a time; placing a building (hud/commandbar.lua) ends it too (ui.capture).
-- (R10.15) A player power's radius cursor lies on the ground under the mouse meanwhile (game.aimCursor).
--
-- aim.start(what, fn(x, y, picked) [, mode [, step [, at]]])   what: a name for it (aim.what()); fn gets the map's x, y and
--   game.pick's table; (R11.3) mode: one of game.commandMode's ("forceAttack", "forceMove"), on while it is aimed (the cursor
--   and the hints over what is under the mouse are that mode's); (2026-10-29) at: what a unit's ability is aimed at
--   ({ target = "position" | "object" | "either", relations = its NEED_TARGET bits }: the mouse cursor over a valid target
--   and elsewhere, game.aimCursor)
-- aim.cancel()   aim.what() -> what is aimed, or nil   aim.key(name, down) -> whether it took the key (Esc)
-- aim.at(x, y [, picked]) -> whether something was aimed: a place picked elsewhere (the radar: a place of the map) goes to it;
--   (E121 11-30) picked: what game.pick would say there (an object: scripts aiming a power at one)

local ui = require("ui")

local aim = {}

local current = nil

-- (R10.15) a player power's radius cursor under the mouse while it is aimed (game.aimCursor; none for the rest);
-- (the user's superweapon fix) step: which pick of a power aimed more than once (its cursor for that pick)
local function cursor(what, step, at)
  if game and game.aimCursor then
    if at then
      game.aimCursor(what, step, at.target, at.relations, at.source)
    else
      game.aimCursor(what, step)
    end
  end
end

-- (R11.3) the aim's click mode on or off
local function mode(a, on)
  if a and a.mode and game and game.commandMode then
    game.commandMode(a.mode, on)
  end
end

local function lost()
  local onCancel = current and current.onCancel
  if current then
    current.onCancel = nil
  end
  mode(current, false)
  current = nil
  cursor(nil)
  if onCancel then
    onCancel()
  end
end

local function finishPick()
  if current then
    current.onCancel = nil
    aim.cancel()
  end
end

local function rmbScrollAllowed()
  return game and game.uiInputCamLetterbox and game.uiInputCamLetterbox() == true
end

local function rmbDragExceeded(rd, x, y)
  if not rd then
    return false
  end
  local tol = (game and game.dragTolerance and game.dragTolerance()) or 25
  local dx, dy = x - rd.x, y - rd.y
  return dx * dx + dy * dy > tol * tol
end

local function input(event, x, y)
  local a = current
  if not a then
    return false
  end
  if event == "move" then
    if a.rightDown and rmbDragExceeded(a.rightDown, x, y) then
      a.rightDown.dragged = true
    end
    return false
  elseif event == "press" then
    return true
  elseif event == "rightPress" then
    if rmbScrollAllowed() then
      a.rightDown = { x = x, y = y, dragged = false }
      return false
    end
    return true
  elseif event == "rightRelease" then
    if rmbScrollAllowed() then
      local rd = a.rightDown
      a.rightDown = nil
      if not rd or rd.dragged or rmbDragExceeded(rd, x, y) then
        return false
      end
    end
    aim.cancel()
    return true
  elseif event == "release" then
    local at = game.pick(x, y)
    if at.x and a.takes and not a.takes(at) then
      return true	-- (not there: it is aimed still)
    end
    if at.x then
      finishPick()	-- (first: what it does may aim again)
      a.fn(at.x, at.y, at)
    end
    return true
  end
  return false
end

function aim.start(what, fn, clickMode, step, at, onCancel)
  aim.cancel()
  current = { what = what, fn = fn, mode = clickMode, onCancel = onCancel }
  ui.capture(input, lost)
  cursor(what, step, at)
  mode(current, true)
end

-- what is aimed goes only where takes(picked) says so
function aim.only(takes)
  if current then
    current.takes = takes
  end
end

function aim.cancel()
  if current then
    local onCancel = current.onCancel
    current.onCancel = nil
    mode(current, false)
    current = nil
    ui.capture(nil)
    cursor(nil)
    if onCancel then
      onCancel()
    end
  end
end

function aim.at(x, y, picked)
  local a = current
  if not a then
    return false
  end
  if a.takes and not a.takes(picked or { x = x, y = y }) then
    return true
  end
  finishPick()
  a.fn(x, y, picked or { x = x, y = y })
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
