-- ui.lua -- CustomSageEngine (R7.4): Red Alert 3's interface as the scripts use it.
--
-- Built on `apt`, the native module (GameClient/RA3UI.cpp). The game calls ui.update each frame and gives the mouse
-- and the keyboard to ui.input; what ui.input takes does not reach the game. The game's state and the player's commands
-- are the native module `game` (R7.5, GameClient/RA3GameAPI.h).
--
-- Screens (data\aptui\<name>.manifest):
--   ui.show(name [, args [, controller]]) -> screen   shows a screen above the others (a screen shown again starts
--                                                      afresh). controller: a table with any of onShow(screen, args),
--                                                      onHide(screen), onUpdate(screen, ms), onKey(screen, key, down,
--                                                      repeated) (true: the key is taken); without one, the module
--                                                      Data/Lua/screens/<name>.lua when there is one. nil, why: none.
--   ui.hide(name)                       ui.screen(name) -> screen or nil      ui.screens() -> names, bottom to top
--   ui.push(name [, args [, controller]])   the stack: the screen on top of it is hidden, this one shown
--   ui.pop() -> name                         ... the top one hidden, the one under it shown again (afresh)
--   ui.viewport([width, height]) -> width, height    the window, in pixels
--
-- Objects (a screen is its root object): fields name, kind ("movieclip", "shape", "button", "text", ...), depth,
-- parent, screen, x, y, scaleX, scaleY (1 = 100%), rotation (degrees), alpha (0..1), color (0xRRGGBB, its colour
-- multiplier: R7.6), visible, enabled (mouse), text (text fields), frame (from 1), frames, label, playing, dynamic, id,
-- alive. x .. color, visible, enabled, text and name can be set; once a script has moved, faded or coloured an object,
-- its timeline no longer does.
--   obj:child(name)  obj:find("a.b.c")  obj:children()  obj:gotoAndStop(frame or label)  obj:gotoAndPlay(...)
--   obj:play()  obj:stop()  obj:attach(exportName [, instanceName [, depth]]) -> object (exportName: one of the
--   screen's exports or imports, or "<screen>:<export>")  obj:remove() (only what attach made)  obj:hitTest(x, y)
--   obj:bounds() -> x0, y0, x1, y1 (window pixels)  obj:loadMovie(screen) -> obj (R7.6: that screen's movie in
--   place of what is in it, as the HUD fills its stages)
--   obj:localBounds([shown]) -> x0, y0, x1, y1 (R7.7: in its parent's coordinates, Flash's _x .. _height; buttons
--     count with their hit area, R10.7: shown, as Flash itself, with what they show)
--   obj:duplicate(instanceName [, depth]) -> object (R7.7: a copy of it on the same display list, Flash's
--   duplicateMovieClip: its place, colour, image, text; its timeline from the start; removed as attach's are)
--   obj:drawLine({ x, y, x, y, ... }, color [, width]) (R7.7: a line through the points, in its own coordinates, drawn
--   over what it shows; color 0xRRGGBB or 0xAARRGGBB; width in its units)  obj:clearLines()
--   obj:params() -> { name = value } (R7.7: what its placement's construct event gives it, as strings: a component's
--   m_label, m_width, ...; a RenderImage clip's _imageMap, which it then shows by itself)
--   obj.image = "<PackedTextureImage>" (R7.6): that image of the game's drawn in its 100 x 100 box instead of what is in
--   it (RenderImage clips); nil: what is in it again. (R7.7) Also an OnDemandTextureImage, "file:<path>" (a picture
--   file of the game's: TGA or DDS, a map's preview) and "color:RRGGBB" (a solid colour: a player's colour swatch).
--   obj.imageFits (R7.7): the image fills what is in it (its rectangle) instead of the 100 x 100 box: the game's custom
--   renders (a construct event's _type: RenderImage, ColorSwatch, MapPreview) do by themselves
--   obj.textColor = 0xRRGGBB, obj.font = "Lucida Sans", obj.fontHeight = 16 (R7.7): a text field's colour, font and
--   height instead of its own (nil: its own again); a text ending with "&Outline" is drawn outlined
--   obj.surface = "radar" (R7.6): what the game draws itself in its 100 x 100 box instead of what is in it (a
--   RenderingSurface: "radar" the radar); nil: what is in it again
--   obj.xrotation, obj.yrotation, obj.z (R7.7): placed in 3D (APT's _xrotation, _yrotation, _z): turned about its x,
--   then its y axis (degrees), z away from the view; seen in perspective (Flash's: 55 degrees across the stage, from
--   its middle). What is in it is drawn flat, then put in the window; the mouse finds what is in it there.
--   obj:on(event, fn)  obj:off(event)   events: "enter", "leave", "press", "click", "releaseOutside",
--   "rightClick" (R7.6; fn(obj)),
--   "wheel" (fn(obj, notches)), "frame" (fn(obj, frame): its timeline entered a frame), "gone" (fn(id)).
--   A movie clip listened to for the mouse (enter .. releaseOutside) takes the mouse for all that is in it, as in
--   Flash; buttons always do. The wheel goes to the innermost movie clip under the mouse that listens to it.
--
-- Time: ui.after(ms, fn) -> id    ui.every(ms, fn) -> id    ui.cancel(id)    ui.time() -> ms
-- ui.watchPress(fn) -> id (R7.7): fn(obj) after each press of the left button (obj: what was under the mouse);
--   ui.cancel(id) stops it
-- Strings and sounds: ui.string("$Key" or "Category:Key") -> text or nil    ui.sound(name) -> whether it played
-- ui.quit(): the game ends (as the main menu's quit button does)
-- ui.cursor(name or nil) (R10.2): that cursor of the game's ("SellAllies", "CantSellSoviet", "DoRepair", "CantRepair",
--   ...: the Mouse INI's names) instead of the one the game picks, for a mode of the interface's own; nil: the game's
-- Input (the game's, or a script's own clicks): ui.input.move(x, y)  ui.input.press()  ui.input.release()
--   ui.input.click(x, y)  ui.input.rightPress()  ui.input.rightRelease()  ui.input.rightClick(x, y) (R7.6)
--   ui.input.wheel(notches)  ui.input.key(name, down [, repeated [, shift [, caps [, ctrl [, alt]]]]]) -> whether the
--   interface took it ((R11.3) ctrl, alt: held; the keys themselves are "LCTRL", "RCTRL", "LALT", "RALT"; an eighth,
--   slot: the key's in Red Alert 3's DefaultHotKeys, "AttackMove", ..., as game.hotKey; controllers get it last);
--   ui.input.gameKey(name, down [, ctrl, alt, shift]) (R11.3): a key on the game's message stream, the keyboard's way
--   (R7.8: shift held, caps lock on, for text fields: controller.onKey(screen, name, down, repeated, shift, caps));
--   ui.hover() -> the object under the mouse; ui.mouse() -> x, y (the last position)
-- The game's own input (R7.6): ui.input.game(event, x, y [, dx, dy]) puts a raw mouse message on the game's message
--   stream, taken next frame as if the mouse gave it: the interface first (all of the above), then the game (selecting,
--   orders). Events: "move", "leftDown", "leftUp", "leftDrag", "rightDown", "rightUp". ui.input.gameClick(x, y [,
--   right]), ui.input.gameDrag(x0, y0, x1, y1) (a selection box). Scripts playing the game with the mouse use these.
--   (R10.1) ui.input.win32(event, x, y): the same events (but "leftDrag") as Windows sends them to the game's window, a
--   press and its release as far apart as the frames between them (the test of the real mouse: tests/game/mouse.lua)
-- The world (R7.6): ui.capture(fn [, lost]) gives what the mouse does outside the interface to fn(event, x, y) (event
--   "press", "release", "rightPress", "rightRelease", "move"); fn returns true to take it from the game (a button's
--   release goes with its press). ui.capture(nil): the game has it again. lost(): called when another capture (or
--   nil) takes its place. (Placing a building, aiming a power.)

local apt = apt
local ui = {}

local controllers = {}	-- [lower-case screen name] = { controller =, args =, screen = }
local stack = {}		-- ui.push / ui.pop: { name =, args =, controller = }
local handlers = {}		-- [object id] = { [event] = fn }
local timers = {}		-- [id] = { due =, every =, fn = }
local nextTimer = 1
local now = 0

local function call(fn, ...)
	return apt.call(fn, ...)
end

-- the events the player has queued, to their handlers (what the handlers do can queue more)
local function dispatch()
	for _ = 1, 64 do
		local events = apt.poll()
		if not events then
			return
		end
		for _, e in ipairs(events) do
			local h = handlers[e.id]
			if h then
				if e.event == "gone" then
					handlers[e.id] = nil
					if h.gone then
						call(h.gone, e.id)
					end
				elseif h[e.event] and e.object then
					call(h[e.event], e.object, e.arg)
				end
			end
		end
	end
end

-- --- objects ---------------------------------------------------------------------------------------

local methods = apt.methods

function methods.on(obj, event, fn)
	if type(fn) ~= "function" then
		error("ui: obj:on(" .. tostring(event) .. ", fn) needs a function", 2)
	end
	obj:listen(event, true)
	local h = handlers[obj.id]
	if not h then
		h = {}
		handlers[obj.id] = h
	end
	h[event] = fn
	return obj
end

function methods.off(obj, event)
	local h = handlers[obj.id]
	if h then
		h[event] = nil
		if next(h) == nil then
			handlers[obj.id] = nil
		end
	end
	if obj.alive then
		obj:listen(event, false)
	end
	return obj
end

-- --- screens ---------------------------------------------------------------------------------------

local function controllerOf(name, controller)
	if controller then
		return controller
	end
	local module = "screens/" .. string.lower(name)
	if apt.hasScript(module) then
		local ok, c = call(require, "screens." .. string.lower(name))
		if ok and type(c) == "table" then
			return c
		end
	end
	return nil
end

function ui.show(name, args, controller)
	ui.hide(name)
	local screen, why = apt.show(name)
	if not screen then
		return nil, why
	end
	local c = controllerOf(name, controller)
	controllers[string.lower(name)] = { controller = c, args = args, screen = screen }
	if c and c.onShow then
		call(c.onShow, screen, args)
	end
	dispatch()
	return screen
end

function ui.hide(name)
	local key = string.lower(name)
	local shown = controllers[key]
	controllers[key] = nil
	if shown and shown.controller and shown.controller.onHide and shown.screen.alive then
		call(shown.controller.onHide, shown.screen)
	end
	apt.hide(name)
	dispatch()
end

function ui.screen(name)
	return apt.root(name)
end

function ui.screens()
	return apt.shown()
end

function ui.push(name, args, controller)
	local top = stack[#stack]
	if top then
		ui.hide(top.name)
	end
	stack[#stack + 1] = { name = name, args = args, controller = controller }
	return ui.show(name, args, controller)
end

function ui.pop()
	local top = table.remove(stack)
	if not top then
		return nil
	end
	ui.hide(top.name)
	local under = stack[#stack]
	if under then
		ui.show(under.name, under.args, under.controller)
	end
	return top.name
end

function ui.viewport(width, height)
	return apt.viewport(width, height)
end

-- --- time ------------------------------------------------------------------------------------------

function ui.time()
	return now
end

local function addTimer(ms, every, fn)
	if type(fn) ~= "function" then
		error("ui: a timer needs a function", 3)
	end
	local id = nextTimer
	nextTimer = nextTimer + 1
	timers[id] = { due = now + ms, every = every and math.max(ms, 1) or nil, fn = fn }
	return id
end

function ui.after(ms, fn)
	return addTimer(ms, false, fn)
end

function ui.every(ms, fn)
	return addTimer(ms, true, fn)
end

local pressWatchers = {}	-- ui.watchPress: [id] = fn

function ui.cancel(id)
	timers[id] = nil
	pressWatchers[id] = nil
end

-- (R7.7) fn(obj) is called after each press of the left button (obj: what was under the mouse, or nil), until
-- ui.cancel(id): a drop-down list closes when the mouse presses elsewhere
function ui.watchPress(fn)
	if type(fn) ~= "function" then
		error("ui.watchPress(fn) needs a function", 2)
	end
	local id = nextTimer
	nextTimer = nextTimer + 1
	pressWatchers[id] = fn
	return id
end

-- a frame: ms since the last one
function ui.update(ms)
	ms = ms or 0
	now = now + ms
	apt.advance(ms)
	dispatch()
	-- the timers due, earliest first (each at most once a frame)
	local due = {}
	for id, t in pairs(timers) do
		if t.due <= now then
			due[#due + 1] = id
		end
	end
	table.sort(due, function(a, b)
		if timers[a].due ~= timers[b].due then
			return timers[a].due < timers[b].due
		end
		return a < b
	end)
	for _, id in ipairs(due) do
		local t = timers[id]
		if t then
			if t.every then
				t.due = t.due + t.every
				if t.due <= now then
					t.due = now + t.every
				end
			else
				timers[id] = nil
			end
			call(t.fn)
		end
	end
	-- the screens' controllers
	for _, name in ipairs(apt.shown()) do
		local shown = controllers[string.lower(name)]
		if shown and shown.controller and shown.controller.onUpdate then
			call(shown.controller.onUpdate, shown.screen, ms)
		end
	end
	dispatch()
end

-- --- strings, sounds -------------------------------------------------------------------------------

function ui.string(key)
	return apt.string(key)
end

function ui.sound(name)
	return apt.sound(name)
end

function ui.stopSound(name)
	return apt.stopSound(name)
end

-- --- input -----------------------------------------------------------------------------------------

ui.input = { shift = false }

local mouseX, mouseY = -1, -1
local capture = nil			-- ui.capture
local captureLost = nil
local captured = {}			-- [button] = true: its press went to capture, so does its release

function ui.capture(fn, lost)
	if fn ~= nil and type(fn) ~= "function" then
		error("ui.capture(fn) needs a function or nil", 2)
	end
	local before = captureLost
	capture, captureLost = fn, lost
	captured = {}
	if apt and apt.worldCaptured then
		apt.worldCaptured(fn ~= nil)
	end
	if before then
		call(before)
	end
end

function ui.mouse()
	return mouseX, mouseY
end

-- what the interface did not take: to the capture (true: it took it)
local function toWorld(event, button, down, used)
	if not down and captured[button] then
		captured[button] = nil
		if capture then
			call(capture, event, mouseX, mouseY)
		end
		return true
	end
	if used or not capture then
		return used
	end
	local ok, took = call(capture, event, mouseX, mouseY)
	took = ok and took == true
	if down and took then
		captured[button] = true
	end
	return took
end

function ui.input.move(x, y)
	mouseX, mouseY = x, y
	local used = apt.mouse(x, y)
	dispatch()
	if not used and capture then
		call(capture, "move", x, y)
	end
	return used
end

function ui.input.press(shift)
	if shift ~= nil then
		ui.input.shift = shift == true
	end
	local used = apt.button(true)
	dispatch()
	if next(pressWatchers) then
		local over = apt.hover()
		local ids = {}
		for id in pairs(pressWatchers) do
			ids[#ids + 1] = id
		end
		table.sort(ids)
		for _, id in ipairs(ids) do
			local fn = pressWatchers[id]
			if fn then
				call(fn, over)
			end
		end
	end
	return toWorld("press", "left", true, used)
end

function ui.input.release(shift)
	if shift ~= nil then
		ui.input.shift = shift == true
	end
	local used = apt.button(false)
	dispatch()
	return toWorld("release", "left", false, used)
end

function ui.input.rightPress(shift)
	if shift ~= nil then
		ui.input.shift = shift == true
	end
	local used = apt.rightButton(true)
	dispatch()
	return toWorld("rightPress", "right", true, used)
end

function ui.input.rightRelease(shift)
	if shift ~= nil then
		ui.input.shift = shift == true
	end
	local used = apt.rightButton(false)
	dispatch()
	return toWorld("rightRelease", "right", false, used)
end

function ui.input.rightClick(x, y, shift)
	if x and y then
		ui.input.move(x, y)
	end
	local a = ui.input.rightPress(shift)
	local b = ui.input.rightRelease(shift)
	return a or b
end

function ui.input.click(x, y, shift)
	if x and y then
		ui.input.move(x, y)
	end
	local a = ui.input.press(shift)
	local b = ui.input.release(shift)
	return a or b
end

function ui.input.game(event, x, y, dx, dy)
	return apt.inject(event, x, y, dx, dy)
end

function ui.input.gameClick(x, y, right)
	apt.inject("move", x, y)
	apt.inject(right and "rightDown" or "leftDown", x, y)
	return apt.inject(right and "rightUp" or "leftUp", x, y)
end

function ui.input.win32(event, x, y)
	return apt.win32(event, x, y)
end

-- (R11.3) a key on the game's message stream, as the keyboard gives it: the interface first (ui.input.key, its slot),
-- then the engine's key map (Red Alert 3's keys: selecting, groups, the camera...)
function ui.input.gameKey(name, down, ctrl, alt, shift)
	return apt.injectKey(name, down, ctrl or false, alt or false, shift or false)
end

function ui.input.gameDrag(x0, y0, x1, y1)
	apt.inject("move", x0, y0)
	apt.inject("leftDown", x0, y0)
	-- (in steps, as a hand drags)
	local px, py = x0, y0
	for i = 1, 4 do
		local x = math.floor(x0 + (x1 - x0) * i / 4)
		local y = math.floor(y0 + (y1 - y0) * i / 4)
		apt.inject("move", x, y)
		apt.inject("leftDrag", x, y, x - px, y - py)
		px, py = x, y
	end
	return apt.inject("leftUp", x1, y1)
end

function ui.input.wheel(notches)
	local used = apt.wheel(notches)
	dispatch()
	return used
end

-- a key (its name: "ESC", "ENTER", "A", "F1", "UP", ...) to the screens' controllers, top first; (R11.3) slot: its
-- slot in Red Alert 3's DefaultHotKeys (the game gives it; a script's own key: game.hotKey finds it)
function ui.input.key(name, down, repeated, shift, caps, ctrl, alt, slot)
	if name == "LSHIFT" or name == "RSHIFT" or name == "SHIFT" then
		ui.input.shift = down == true
	elseif shift ~= nil then
		ui.input.shift = shift == true
	end
	if slot == nil and game and game.hotKey then
		slot = game.hotKey(name, ctrl or false, alt or false, shift or false)
	end
	local shown = apt.shown()
	for i = #shown, 1, -1 do
		local s = controllers[string.lower(shown[i])]
		if s and s.controller and s.controller.onKey then
			local ok, taken = call(s.controller.onKey, s.screen, name, down, repeated or false, shift or false, caps or false,
			                       ctrl or false, alt or false, slot)
			if ok and taken then
				dispatch()
				return true
			end
		end
	end
	dispatch()
	return false
end

function ui.hover()
	return apt.hover()
end

function ui.quit()
	apt.quit()
end

function ui.cursor(name)
	return apt.cursor(name)
end

-- CustomSageEngine (E264 12-15) the faction whose pictures the clips made from now on show, where they have them (nil: none)
function ui.skin(faction)
	return apt.skin and apt.skin(faction) or false
end

return ui
