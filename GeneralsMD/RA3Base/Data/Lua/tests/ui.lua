-- tests/ui.lua -- CustomSageEngine (R7.4): the interface's API (ui.lua on apt), each part of it, on Red Alert 3's own screens.
--
-- std_MouseButton is the standard button: its stage is 400 x 400 (the window is made the same, so window pixels are
-- the stage's), its root timeline is empty, and it exports "buttonContentSymbol", a movie clip of 58 frames (labels
-- "_disable" at 1, "default" at 11, "_downState" at 51, "_intro" at 54; stop() at 10, 20, ..., 53, 55, 58) with a
-- button "hitRegion" and a text field "labelMC.labelTF" on it. It plays at 12 frames a second (83 ms).

local test = require("test")
local ui = require("ui")

local FRAME = 83

-- n frames of the interface
local function frames(n)
  for _ = 1, n do
    ui.update(FRAME)
  end
end

-- a fresh std_MouseButton with a button content on it
local function button()
  for _, name in ipairs(ui.screens()) do
    ui.hide(name)
  end
  ui.viewport(400, 400)
  local screen = test.ok(ui.show("std_mousebutton"), "std_mousebutton is shown")
  local b = test.ok(screen:attach("buttonContentSymbol", "btn"), "buttonContentSymbol is attached")
  return screen, b
end

local function center(obj)
  local x0, y0, x1, y1 = obj:bounds()
  return (x0 + x1) / 2, (y0 + y1) / 2
end

test.case("screens are shown and hidden", function()
  ui.viewport(400, 400)
  local s = test.ok(ui.show("std_mousebutton"))
  test.eq(s.kind, "movieclip")
  test.eq(s.screen, "std_mousebutton")
  test.eq(s.parent, nil)
  test.eq(s.frame, 1)
  test.eq(ui.screen("std_mousebutton"), s)
  local screens = ui.screens()
  test.eq(screens[#screens], "std_mousebutton")
  local none, why = ui.show("no_such_screen")
  test.eq(none, nil)
  test.ok(why)
  ui.hide("std_mousebutton")
  test.eq(#ui.screens(), 0)
  test.eq(s.alive, false)
  test.fails(function() return s.x end, "is gone")
end)

test.case("the screen stack and the controllers", function()
  local log = {}
  local function controller(tag)
    return {
      onShow = function(screen, args) log[#log + 1] = "show " .. tag .. " " .. tostring(args) end,
      onHide = function(screen) log[#log + 1] = "hide " .. tag end,
    }
  end
  ui.push("std_mousebutton", 1, controller("a"))
  ui.push("std_mousecheckbox", 2, controller("b"))
  test.eq(table.concat(ui.screens(), ","), "std_mousecheckbox")
  test.eq(ui.pop(), "std_mousecheckbox")
  test.eq(table.concat(ui.screens(), ","), "std_mousebutton")
  test.eq(ui.pop(), "std_mousebutton")
  test.eq(#ui.screens(), 0)
  test.eq(ui.pop(), nil)
  test.eq(table.concat(log, ";"), "show a 1;hide a;show b 2;hide b;show a 1;hide a")
end)

test.case("instances by export name; frames, labels, play and stop", function()
  local s, b = button()
  test.eq(b.name, "btn")
  test.eq(b.kind, "movieclip")
  test.eq(b.dynamic, true)
  test.eq(b.depth, 16384)
  test.eq(b.parent, s)
  test.eq(s:child("btn"), b)
  test.eq(#s:children(), 1)
  test.eq(b.frames, 58)
  test.eq(b.frame, 1)
  test.eq(b.label, "_disable")
  test.eq(b.playing, true)
  frames(12)
  test.eq(b.frame, 10, "it stops at its stop()")
  test.eq(b.playing, false)
  test.ok(b:gotoAndStop("_downState"))
  test.eq(b.frame, 51)
  test.eq(b.label, "_downState")
  test.ok(b:gotoAndPlay("_downState"))
  frames(5)
  test.eq(b.frame, 53)
  test.eq(b.playing, false)
  b:play()
  frames(1)
  test.eq(b.frame, 54)
  test.eq(b.label, "_intro")
  test.eq(b:gotoAndStop("no such label"), false)
  test.eq(b:gotoAndStop(59), false)
  test.ok(b:gotoAndStop(1))
  test.eq(b.frame, 1)
  test.eq(b.playing, false)
  b:play()
  frames(2)
  test.eq(b.frame, 3)
  b:stop()
  frames(2)
  test.eq(b.frame, 3)
  -- what is not exported; a clip another screen exports
  local nothing, why = s:attach("no such export")
  test.eq(nothing, nil)
  test.ok(why)
  local other = test.ok(ui.show("std_mousecheckbox"))
  local borrowed = test.ok(other:attach("std_mousebutton:buttonContentSymbol", "borrowed"))
  test.eq(borrowed.frames, 58)
  test.eq(borrowed.screen, "std_mousecheckbox")
  ui.hide("std_mousecheckbox")
end)

test.case("objects stay the same objects while on the display list", function()
  local _, b = button()
  local hit = test.ok(b:child("hitRegion"))
  local label = test.ok(b:find("labelMC.labelTF"))
  test.eq(hit.kind, "button")
  test.eq(label.kind, "text")
  test.ok(b:gotoAndStop("_downState"))
  test.ok(b:gotoAndStop(1))
  test.eq(b:child("hitRegion"), hit, "after jumps")
  test.eq(b:find("labelMC.labelTF"), label)
  test.ok(hit.alive)
end)

test.case("text", function()
  local _, b = button()
  local label = b:find("labelMC.labelTF")
  test.eq(label.text, "")
  label.text = "Hello, 世界"
  test.eq(label.text, "Hello, 世界")
  test.fails(function() b.text = "x" end, "not a text field")
  test.eq(b.text, nil)
end)

test.case("the game's strings, and text fields that show them", function()
  local credits = test.ok(ui.string("$ST_CREDITS_MENU"), "$ST_CREDITS_MENU")
  test.eq(ui.string("APT:ST_CREDITS_MENU"), credits)
  test.ok(ui.string("GUI:DESCRIBE_COMLINK_USAGE"))
  test.eq(ui.string("$NO_SUCH_STRING_123"), nil)
  -- the main menu: a text field whose initial text is $ST_CREDITS_MENU shows the string
  ui.viewport(1280, 720)
  local menu = test.ok(ui.show("feg_m_mainmenu3d"))
  local found = false
  local function walk(obj, depth)
    if depth > 40 or found then
      return
    end
    if obj.kind == "text" and obj.text == credits then
      found = true
      return
    end
    if obj.kind == "movieclip" then
      for _, child in ipairs(obj:children()) do
        walk(child, depth + 1)
      end
    end
  end
  walk(menu, 0)
  ui.hide("feg_m_mainmenu3d")
  test.ok(found, "a text field shows the credits string")
end)

test.case("visibility, position, scale, rotation, alpha", function()
  local _, b = button()
  frames(12)
  local x0, y0, x1, y1 = b:bounds()
  test.ok(x0 and y1 > y0 and x1 > x0, "it has bounds")
  b.x = 100
  b.y = 50
  test.eq(b.x, 100)
  test.eq(b.y, 50)
  local a0, c0, a1, c1 = b:bounds()
  test.near(a0, x0 + 100, 0.01)
  test.near(c0, y0 + 50, 0.01)
  test.near(a1 - a0, x1 - x0, 0.01)
  b.scaleX = 2
  b.scaleY = 0.5
  test.near(b.scaleX, 2, 1e-5)
  test.near(b.scaleY, 0.5, 1e-5)
  a0, c0, a1, c1 = b:bounds()
  test.near(a1 - a0, 2 * (x1 - x0), 0.05)
  test.near(c1 - c0, 0.5 * (y1 - y0), 0.05)
  b.rotation = 90
  test.near(b.rotation, 90, 1e-3)
  test.near(b.scaleX, 2, 1e-4, "rotating keeps the scale")
  a0, c0, a1, c1 = b:bounds()
  test.near(a1 - a0, 0.5 * (y1 - y0), 0.05, "turned: the width is the height")
  b.rotation = 0
  b.scaleX = 1
  b.scaleY = 1
  b.alpha = 0.5
  test.near(b.alpha, 0.5, 0.01)
  -- the timeline no longer moves what a script moved
  local labelMC = b:child("labelMC")
  local lx = labelMC.x
  labelMC.x = lx + 7
  b:gotoAndStop("_downState")
  b:gotoAndStop(1)
  test.near(b:child("labelMC").x, lx + 7, 1e-4)
  -- hidden: not under the mouse
  local hit = b:child("hitRegion")
  local hx, hy = center(hit)
  test.ok(b:hitTest(hx, hy))
  test.ok(ui.input.move(hx, hy))
  test.eq(ui.hover(), hit)
  b.visible = false
  test.eq(b.visible, false)
  test.eq(ui.input.move(hx, hy), false)
  test.eq(ui.hover(), nil)
  b.visible = true
end)

test.case("the mouse: enter, leave, press, click, release outside", function()
  local _, b = button()
  frames(12)
  local hit = b:child("hitRegion")
  local x, y = center(hit)
  local log = {}
  for _, e in ipairs({ "enter", "leave", "press", "click", "releaseOutside" }) do
    hit:on(e, function(obj)
      test.eq(obj, hit)
      log[#log + 1] = e
    end)
  end
  test.eq(ui.input.move(-50, -50), false, "nothing there")
  test.eq(ui.input.move(x, y), true)
  test.eq(ui.input.press(), true)
  test.eq(ui.input.release(), true)
  test.eq(ui.input.move(-50, -50), false)
  test.eq(table.concat(log, ","), "enter,press,click,leave")
  log = {}
  ui.input.move(x, y)
  ui.input.press()
  ui.input.move(-50, -50)
  ui.input.release()
  test.eq(table.concat(log, ","), "enter,press,leave,releaseOutside")
  -- not enabled: no events (what is drawn there still keeps the mouse from the game)
  log = {}
  hit.enabled = false
  test.eq(ui.input.click(x, y), true)
  test.eq(#log, 0)
  hit.enabled = true
  -- off
  hit:off("click")
  ui.input.click(x, y)
  test.eq(table.concat(log, ","), "enter,press")
end)

test.case("a movie clip listened to takes the mouse for what is in it; the wheel", function()
  local _, b = button()
  frames(12)
  local hit = b:child("hitRegion")
  local x, y = center(hit)
  local clicks = {}
  hit:on("click", function() clicks[#clicks + 1] = "button" end)
  b:on("click", function(obj)
    test.eq(obj, b)
    clicks[#clicks + 1] = "clip"
  end)
  test.ok(ui.input.click(x, y))
  test.eq(table.concat(clicks, ","), "clip")
  b:off("click")
  ui.input.click(x, y)
  test.eq(table.concat(clicks, ","), "clip,button")
  local turned = 0
  b:on("wheel", function(obj, notches) turned = turned + notches end)
  ui.input.move(x, y)
  test.ok(ui.input.wheel(-2))
  test.eq(turned, -2)
  ui.input.click(x, y)
  test.eq(table.concat(clicks, ","), "clip,button,button", "listening to the wheel does not take the clicks")
  ui.input.move(-50, -50)
  ui.input.wheel(1)
  test.eq(turned, -2, "not over it")
end)

test.case("frames entered, and objects gone", function()
  local s, b = button()
  local entered = {}
  b:on("frame", function(obj, frame) entered[#entered + 1] = frame end)
  frames(3)
  test.eq(table.concat(entered, ","), "2,3,4")
  entered = {}
  b:gotoAndStop("_downState")
  ui.update(0)
  test.eq(table.concat(entered, ","), "51")
  local c = s:attach("buttonContentSymbol", "second")
  local goneId
  c:on("gone", function(id) goneId = id end)
  local id = c.id
  test.eq(c:remove(), true)
  ui.update(0)
  test.eq(goneId, id)
  test.eq(c.alive, false)
  test.eq(b:child("hitRegion"):remove(), false, "the timeline's objects stay")
end)

test.case("timers", function()
  local fired = {}
  local t0 = ui.time()
  ui.after(100, function() fired[#fired + 1] = "after" end)
  local every = ui.every(40, function() fired[#fired + 1] = "every" end)
  local cancelled = ui.after(50, function() fired[#fired + 1] = "cancelled" end)
  ui.cancel(cancelled)
  ui.update(39)
  test.eq(#fired, 0)
  ui.update(1)
  ui.update(40)
  ui.update(20)
  test.eq(table.concat(fired, ","), "every,every,after")
  ui.cancel(every)
  ui.update(100)
  test.eq(#fired, 3)
  test.eq(ui.time() - t0, 200)
end)

test.case("keys go to the screens' controllers, top first", function()
  local s, _ = button()
  local keys = {}
  ui.show("std_mousecheckbox", nil, {
    onKey = function(screen, key, down)
      keys[#keys + 1] = key .. (down and "+" or "-")
      return key == "ESC"
    end,
  })
  test.eq(ui.input.key("ESC", true), true)
  test.eq(ui.input.key("A", true), false)
  test.eq(ui.input.key("ESC", false), true)
  test.eq(table.concat(keys, ","), "ESC+,A+,ESC-")
  ui.hide("std_mousecheckbox")
end)

test.case("sounds", function()
  test.eq(ui.sound("GuiShellStandardButtonClick"), true)
  test.eq(ui.sound("NoSuchSound123"), false)
end)

test.case("errors in handlers are logged, not thrown", function()
  local _, b = button()
  frames(12)
  local hit = b:child("hitRegion")
  local x, y = center(hit)
  local after = false
  hit:on("click", function() error("a handler's error (the test expects it)") end)
  ui.after(0, function() after = true end)
  test.ok(ui.input.click(x, y))
  ui.update(0)
  test.ok(after, "the interface goes on")
  for _, name in ipairs(ui.screens()) do
    ui.hide(name)
  end
end)

test.case("a screen loaded into a stage (loadMovie)", function()
  for _, name in ipairs(ui.screens()) do
    ui.hide(name)
  end
  ui.viewport(1365, 768)
  local hud = test.ok(ui.show("tacticalhud"))
  local stage = test.ok(hud:find("main.playerPowersBar"))
  test.eq(#stage:children(), 0, "the stage is empty")
  test.eq(stage:loadMovie("tacticalhudplayerpowersbar"), stage)
  test.eq(stage.name, "playerPowersBar", "it keeps its name")
  test.eq(stage.screen, "tacticalhud")
  test.ok(#stage:children() > 0, "the bar's movie is in it")
  test.ok(stage.frames >= 1)
  -- the HUD's own timeline jumping leaves it
  test.ok(hud:gotoAndPlay("_fadeIn"))
  frames(3)
  test.eq(hud:find("main.playerPowersBar"), stage)
  test.ok(#stage:children() > 0)
  local nothing, why = stage:loadMovie("no_such_screen")
  test.eq(nothing, nil)
  test.ok(why)
  ui.hide("tacticalhud")
end)

test.case("an image of the game's in a clip's box", function()
  local _, b = button()
  frames(12)
  local label = b:child("labelMC")
  test.eq(label.image, nil)
  label.x = 50
  label.y = 20
  label.scaleX = 0.5
  label.scaleY = 0.25
  label.image = "Button_JapanSuperWeapon"
  test.eq(label.image, "Button_JapanSuperWeapon")
  -- its 100 x 100 box, placed: 50 x 25 at the clip's place inside b (b at 0, 0)
  local x0, y0, x1, y1 = label:bounds()
  test.near(x1 - x0, 50, 0.01)
  test.near(y1 - y0, 25, 0.01)
  test.ok(label:hitTest(x0 + 1, y0 + 1))
  test.eq(label:hitTest(x1 + 5, y0 + 1), false)
  label.image = nil
  test.eq(label.image, nil)
end)

test.case("the right button: a right click; what the interface does not take goes to the capture", function()
  local _, b = button()
  frames(12)
  local hit = b:child("hitRegion")
  local x, y = center(hit)
  local log = {}
  hit:on("rightClick", function(obj)
    test.eq(obj, hit)
    log[#log + 1] = "rightClick"
  end)
  hit:on("click", function() log[#log + 1] = "click" end)
  test.eq(ui.input.rightClick(x, y), true)
  test.eq(table.concat(log, ","), "rightClick")
  -- down over it, up elsewhere: none
  ui.input.move(x, y)
  ui.input.rightPress()
  ui.input.move(-50, -50)
  ui.input.rightRelease()
  test.eq(table.concat(log, ","), "rightClick")
  -- the world's mouse: only what the interface does not take; a press taken takes its release
  local world = {}
  ui.capture(function(event, wx, wy)
    world[#world + 1] = event .. "@" .. wx .. "," .. wy
    return event ~= "move" and event ~= "rightPress"
  end)
  test.eq(ui.input.click(x, y), true)
  test.eq(#world, 0, "the interface took it")
  test.eq(ui.input.click(-50, -60), true, "the capture took it")
  test.eq(table.concat(world, " "), "move@-50,-60 press@-50,-60 release@-50,-60")
  world = {}
  test.eq(ui.input.rightClick(-40, -40), true, "the release was taken")
  test.eq(table.concat(world, " "), "move@-40,-40 rightPress@-40,-40 rightRelease@-40,-40")
  -- pressed outside, released over the interface: still the capture's
  world = {}
  ui.input.move(-50, -50)
  ui.input.press()
  ui.input.move(x, y)
  test.eq(ui.input.release(), true)
  test.eq(table.concat(world, " "), "move@-50,-50 press@-50,-50 release@" .. x .. "," .. y)
  test.eq(table.concat(log, ","), "rightClick,click", "and the interface's own clicks still went to it")
  local mx, my = ui.mouse()
  test.eq(mx, x)
  test.eq(my, y)
  ui.capture(nil)
  world = {}
  test.eq(ui.input.click(-50, -50), false, "nobody takes it")
  test.eq(#world, 0)
end)

test.case("a disabled clip shows no mouse states", function()
  for _, name in ipairs(ui.screens()) do
    ui.hide(name)
  end
  ui.viewport(1365, 768)
  local hud = test.ok(ui.show("tacticalhud"))
  for _, name in ipairs({ "shroud", "inputShield", "fadeSurface", "letterBoxLayer" }) do
    hud:find(name).visible = false	-- (over everything: they would take the mouse)
  end
  -- a command button: its "_up", "_over", "_down" and "_disabled" frames
  local b = test.ok(hud:find("main.playerPowersBar"):loadMovie("standardcommandbutton"))
  frames(1)
  b:on("click", function() end)
  test.ok(b:gotoAndStop("_up"))
  local area = nil	-- its button (what the mouse is over)
  for _, c in ipairs(b:children()) do
    if c.kind == "button" then
      area = c
    end
  end
  local x, y = center(test.ok(area))
  ui.input.move(x, y)
  test.eq(b.label, "_over", "enabled: the mouse's states")
  ui.input.move(-500, -500)
  test.eq(b.label, "_up")
  b.enabled = false
  test.ok(b:gotoAndStop("_disabled"))
  ui.input.move(x, y)
  ui.input.press()
  ui.input.release()
  test.eq(b.label, "_disabled", "disabled: the script's frame stays")
  ui.input.move(-500, -500)
  test.eq(b.label, "_disabled")
  ui.hide("tacticalhud")
end)

test.case("a placement whose load event hides it starts hidden", function()
  for _, name in ipairs(ui.screens()) do
    ui.hide(name)
  end
  ui.viewport(1365, 768)
  local hud = test.ok(ui.show("tacticalhud"))
  local stage = test.ok(hud:find("upperSidebarLayer.upperSidebar.mainCommandBar"))
  test.eq(stage:loadMovie("tacticalhudmaincommandbar"), stage)
  -- its pages: this._visible = false when they load; its tabs: shown
  for _, name in ipairs({ "sel", "mainStructure", "otherStructure", "infantry", "vehicles", "aircraft", "navy" }) do
    test.eq(stage:child(name).visible, false, name)
  end
  test.eq(stage:child("tabs").visible, true)
  ui.hide("tacticalhud")
end)

test.case("the power meter (hud/energy.lua): its pips, marker and pulse", function()
  for _, name in ipairs(ui.screens()) do
    ui.hide(name)
  end
  ui.viewport(1365, 768)
  local energy = require("hud.energy")
  local hud = test.ok(ui.show("tacticalhud"))
  local stage = test.ok(hud:find("upperSidebarLayer.upperSidebar.energyMeter"))
  test.ok(stage:loadMovie("tacticalhudenergymeter"))
  test.ok(energy.attach(stage))
  local function shows(production, consumption, seen, green, marker, alert)
    energy.show(production, consumption)
    local st = energy.state()
    test.eq(st.seen, seen, production .. "/" .. consumption .. " seen")
    test.eq(st.green, green, production .. "/" .. consumption .. " green")
    test.near(st.marker, marker, 0.01)
    test.eq(st.alert, alert)
  end
  shows(1500, 500, 29, 29, 45, "_steady")		-- the scale 2000: made at pip 28, used at 9
  shows(500, 1500, 29, 10, 140, "_pulse")
  shows(1000, 1000, 38, 38, 185, "_steady")	-- the scale 1000, both at the last pip
  shows(990, 1000, 38, 37, 185, "_pulse")		-- the same pip, short: one fewer green
  shows(0, 0, 1, 1, 0, "_steady")
  energy.detach()
  ui.hide("tacticalhud")
end)

test.case("a shape without area holds no point (the screens' invisible placeholders)", function()
  for _, name in ipairs(ui.screens()) do
    ui.hide(name)
  end
  ui.viewport(1365, 768)
  local store = test.ok(ui.show("igm_playertechstoredialog"))
  local b = test.ok(store:find("dialog.rows.4.0"))
  test.ok(b:gotoAndStop("locked"))
  -- the locked content: a picture, and over it a 58 x 58 shape of one triangle of a single point
  local shape = nil
  for _, c in ipairs(b:child("content"):children()) do
    if c.kind == "shape" then
      shape = c
    end
  end
  test.ok(shape)
  local x0, y0, x1, y1 = shape:bounds()
  test.eq(shape:hitTest((x0 + x1) / 2, (y0 + y1) / 2), false)
  test.eq(shape:hitTest(x0, y0 - 300), false, "nor anywhere else")
  ui.hide("igm_playertechstoredialog")
end)

test.case("a jump: what is placed again after its depth was emptied is a new instance (as in Flash)", function()
  for _, name in ipairs(ui.screens()) do
    ui.hide(name)
  end
  ui.viewport(1280, 720)
  -- the selection panel's health bar: at its frame 1 a bar its load event hides; from frame 2 on, another one put in
  -- its place (seen), scaled to the health
  local panel = test.ok(ui.show("tacticalhudselectiondetails"))
  test.ok(panel:gotoAndStop("_singleUnit"))
  local bar = test.ok(panel:child("healthBar"))
  local function inner()
    for _, c in ipairs(bar:children()) do
      if c.depth == 1 then
        return c
      end
    end
    return nil
  end
  test.eq(bar.frame, 1)
  test.eq(test.ok(inner()).visible, false, "hidden by its load event")
  test.ok(bar:gotoAndStop(101))
  test.eq(test.ok(inner()).visible, true, "the full bar, a new instance")
  test.ok(bar:gotoAndStop(51))
  test.eq(test.ok(inner()).visible, true, "back half way")
  test.ok(bar:gotoAndStop(1))
  test.eq(test.ok(inner()).visible, false, "and hidden again at its first frame")
  ui.hide("tacticalhudselectiondetails")
end)

test.case("a rendering surface: what the game draws itself in its box", function()
  for _, name in ipairs(ui.screens()) do
    ui.hide(name)
  end
  ui.viewport(1280, 720)
  local radar = test.ok(ui.show("tacticalhudradar"))
  local surface = test.ok(radar:find("panel.terrainSurface"))
  test.eq(surface.surface, nil)
  surface.surface = "radar"
  test.eq(surface.surface, "radar")
  -- its 100 x 100 box, scaled as it is placed (1.96): a square
  local x0, y0, x1, y1 = surface:bounds()
  test.ok(x1 - x0 > 10)
  test.near((x1 - x0) / (y1 - y0), 1, 0.01)
  test.eq(surface:hitTest((x0 + x1) / 2, (y0 + y1) / 2), true)
  surface.surface = nil
  test.eq(surface.surface, nil)
  ui.hide("tacticalhudradar")
end)

test.case("an object's colour multiplier (Color.setRGB on a white frame)", function()
  for _, name in ipairs(ui.screens()) do
    ui.hide(name)
  end
  local s = test.ok(ui.show("tacticalhudspecialpowertimers"))
  local timer = test.ok(s:attach("Timer", "t", 1))
  local frame = test.ok(timer:find("innerFrame"))
  test.eq(frame.color, 0xffffff)
  frame.alpha = 0.5
  frame.color = 0x3366cc
  test.eq(frame.color, 0x3366cc)
  test.near(frame.alpha, 0.5, 0.01, "the alpha stays")
  ui.hide("tacticalhudspecialpowertimers")
end)
