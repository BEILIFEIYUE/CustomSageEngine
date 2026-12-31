-- tests/game/play.lua -- CustomSageEngine (R7.6, its acceptance): a whole game won through the in-game interface. Everything
-- the player does goes through the interface as the player does it, with the mouse (ui.input: the interface's buttons,
-- the ground, the radar; the game's own mouse for a box and a right click on the enemy, ui.input.gameDrag and
-- gameClick); game.* only reads the game (what the player sees) and never gives an order. The scenario
-- tools/ra3/scenarios/hud_play.txt sets up the enemy's base (as lua_allies.txt: no army) and runs it, windowed:
--   the base: a power plant, a refinery and a war factory built from the build bar and put down around the yard, the
--   yard's security clearance researched (the Guardian tank needs it);
--   six Guardian tanks queued from the vehicles tab (the war factory's sub-tab: the refinery makes miners there too);
--   the tanks selected with a box, an attack move (its button, then a click on the radar) to the enemy's base;
--   there each of the enemy's buildings attacked with a right click on it (the sentry gun first), until none is left;
--   the game won: the end of the game shows VICTORIOUS, loops, fades out and goes.
-- The view moves as the player moves it: a click on the radar. A button is clicked only when the mouse at its middle
-- is over it; the ground and the enemy only where the interface does not cover them. What it checks goes to
-- scenario.expect; each step waits for the game (a step that never comes fails); at the end it quits the scenario.

local ui = require("ui")
local bar = require("hud.commandbar")
local selection = require("hud.selection")
local radar = require("hud.radar")
local aim = require("hud.aim")
local endgame = require("hud.endgame")

local TANK, TANKS = "AlliedAntiVehicleVehicleTech1", 6
local TECH2 = "RA3_Upgrade_AlliedTech2"
local RE_ATTACK = 450		-- frames: the right click on a target again while it stands

local me = game.localPlayer()
local cy = nil
local spot = {}			-- where each building goes
local memo = {}
local ghost = {}		-- (R7.8) what was drawn under the mouse while placing: red over the yard, then fine there

local function expect(ok, text)
  return scenario.expect(ok, text)
end

-- --- the mouse ------------------------------------------------------------------------------------

-- whether the mouse at a window point is over that object of the interface (or, obj nil: over none of it)
local function over(obj, x, y)
  ui.input.move(x, y)
  local h = ui.hover()
  if obj == nil then
    return h == nil
  end
  while h and h.id ~= obj.id do
    h = h.parent
  end
  return h ~= nil
end

-- a click on an object of the interface at a point of it (its middle), as the player clicks: only when the mouse there
-- is over it (it is shown and nothing covers it)
local function clickAt(obj, x, y, right)
  if not obj or not obj.alive or not over(obj, x, y) then
    return false
  end
  if right then
    ui.input.rightClick(x, y)
  else
    ui.input.click(x, y)
  end
  return true
end

local function click(obj, right)
  if not obj or not obj.alive then
    return false
  end
  local x0, y0, x1, y1 = obj:bounds()
  return clickAt(obj, (x0 + x1) / 2, (y0 + y1) / 2, right)
end

-- a click of the game's own mouse (on the ground, on a unit): only where the interface does not cover it
local function gameClick(x, y, right)
  if not over(nil, x, y) then
    return false
  end
  ui.input.gameClick(x, y, right)
  return true
end

-- --- the view: a click on the radar ---------------------------------------------------------------

-- the window point of the radar over a place of the map (its picture is the map scaled: two points of it say how)
local function radarPoint(wx, wy)
  local surface = radar.surface()
  if not surface then
    return nil
  end
  local x0, y0, x1, y1 = surface:bounds()
  local cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
  local ax, ay = radar.toWorld(cx, cy)
  local bx, by = radar.toWorld(cx + 10, cy + 10)
  if not ax or not bx or bx == ax or by == ay then
    return nil
  end
  return cx + (wx - ax) * 10 / (bx - ax), cy + (wy - ay) * 10 / (by - ay)
end

-- true once a place is near the middle of the view; else a click on the radar there (when it is open)
local function view(x, y)
  local w, h = ui.viewport()
  local sx, sy = game.toScreen(x, y)
  if sx and math.abs(sx - w / 2) < w * 0.2 and math.abs(sy - h / 2) < h * 0.2 then
    return true
  end
  if radar.isOpen() then
    local rx, ry = radarPoint(x, y)
    if rx then
      clickAt(radar.surface(), rx, ry)
    end
  end
  return false
end

-- --- what the player sees ------------------------------------------------------------------------

local function entry(name)
  for _, e in ipairs(game.construction(cy)) do
    if e.name == name then
      return e
    end
  end
  return nil
end

local function mine(template)
  return game.objects { template = template, owner = me }
end

local function buttonText(name)
  local b = bar.button(name)
  local number = b and b:child("numberText")
  if not number or not number.visible then
    return nil
  end
  for _, c in ipairs(number:children()) do
    if c.kind == "text" then
      return c.text
    end
  end
  return nil
end

-- a place around the yard where a building may go (from rmin out)
local function findSpot(what, rmin)
  local o = game.object(cy)
  for r = rmin or 220, 900, 40 do
    for a = 0, 345, 15 do
      local x = o.x + r * math.cos(math.rad(a))
      local y = o.y + r * math.sin(math.rad(a))
      -- (R10.12: where the bar puts it, on the grid, turned as it stands)
      local angle = game.template(what).placementAngle
      x, y = game.snap(what, x, y, angle)
      if game.canPlace(cy, what, x, y, angle) then
        return x, y
      end
    end
  end
  return nil
end

local function enemy()
  for _, p in ipairs(game.players()) do
    if p.index ~= me and not p.observer then
      return p.index
    end
  end
  return nil
end

-- the enemy's buildings and units (not what only holds their powers)
local function theirs()
  local out = {}
  for _, id in ipairs(game.objects { owner = enemy() }) do
    local o = game.object(id)
    if o and (o.structure or o.infantry or o.vehicle or o.aircraft or o.ship) then
      out[#out + 1] = o
    end
  end
  return out
end

local function middle(ids)
  local x, y, n = 0, 0, 0
  for _, id in ipairs(ids) do
    local o = game.object(id)
    if o then
      x, y, n = x + o.x, y + o.y, n + 1
    end
  end
  if n == 0 then
    return nil
  end
  return x / n, y / n
end

-- --- the steps: { name, fn (true: done), frames it may take } ------------------------------------

-- a building from the build bar: started, built, picked up, put down where the yard may build (in view)
local function building(name, key, rmin, frames)
  return {
    { "click: the " .. key .. " (" .. name .. "); it is being built", function()
        if entry(name) then
          return true
        end
        local b = bar.button(name)
        if b and b.enabled then
          click(b)
        end
        return false
      end, 900 },
    { "the " .. key .. " is built (READY)", function()
        local e = entry(name)
        return e ~= nil and e.ready and buttonText(name) ~= nil
      end, frames },
    { "click: picked up; a place for it in view; drawn see-through under the mouse (red over the yard); click the "
      .. "ground there", function()
        if not bar.placing() then
          click(bar.button(name))
          return false
        end
        if not spot[key] then
          local x, y = findSpot(name, rmin)
          if not x then
            return false
          end
          spot[key] = { x = x, y = y }
        end
        if not view(spot[key].x, spot[key].y) then
          return false
        end
        local sx, sy = game.toScreen(spot[key].x, spot[key].y)
        if sx and over(nil, sx, sy) then
          -- (R7.8) the mouse over the yard first (it cannot go there: red), then over the place (it can)
          local yard = game.object(cy)
          local yx, yy = game.toScreen(yard.x, yard.y, yard.z)
          if yx and over(nil, yx, yy) then
            ui.input.move(yx, yy)
            local g = bar.placing().ghost
            ghost[key] = { refused = g ~= nil and not g.ok }
          end
          ui.input.move(sx, sy)
          local g = bar.placing().ghost
          ghost[key] = ghost[key] or {}
          ghost[key].fine = g ~= nil and g.ok and math.abs(g.x - spot[key].x) < 30 and math.abs(g.y - spot[key].y) < 30
          ghost[key].at = g and string.format("%.0f,%.0f %s for %.0f,%.0f", g.x, g.y, tostring(g.ok), spot[key].x,
                                              spot[key].y)
          ui.input.click(sx, sy)
          return true
        end
        return false
      end, 300 },
    { "the " .. key .. " is there (and was drawn under the mouse: red over the yard, then fine)", function()
        -- (the yard out of view: not looked at)
        if not (ghost[key] and ghost[key].refused ~= false and ghost[key].fine) then
          memo.log = ghost[key] and string.format("refused over the yard %s, fine there %s (%s)", tostring(ghost[key].refused),
                                                  tostring(ghost[key].fine), tostring(ghost[key].at)) or "no ghost"
          return false
        end
        local at = game.objects { template = name, owner = me, x = spot[key].x, y = spot[key].y, radius = 40 }
        if #at > 0 and bar.placing() == nil and entry(name) == nil then
          memo[key] = at[1]
          return true
        end
        return false
      end, 120 },
  }
end

local steps = {
  { "the interface is shown, the radar open", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      cy = scenario.unit("cy")
      local ey = scenario.unit("ey") and game.object(scenario.unit("ey"))
      memo.enemyAt = ey and { ey.x, ey.y }
      -- (12-27: 0xAF1860, the bar starts on the selection's tab; the structures' is opened by a click)
      if cy ~= nil and bar.selected() ~= 1 then
        click(bar.tab(1))
        return false
      end
      return cy ~= nil and ey ~= nil and bar.selected() == 1 and bar.button("AlliedPowerPlant") ~= nil and radar.isOpen()
    end, 300 },
}

local function add(list)
  for _, s in ipairs(list) do
    steps[#steps + 1] = s
  end
end

add(building("AlliedPowerPlant", "power plant", 220, 900))
add(building("AlliedRefinery", "refinery", 260, 1200))
add({
  { "click: the security clearance (the yard's research: the Guardian needs it)", function()
      for _, e in ipairs(game.queue(cy)) do
        if e.name == TECH2 then
          return true
        end
      end
      local b = bar.button(TECH2)
      if b and b.enabled then
        click(b)
      end
      return false
    end, 300 },
  { "it is researched", function()
      return game.hasUpgrade(cy, TECH2)
    end, 900 },
})
add(building("AlliedWarFactory", "war factory", 300, 1200))

add({
  { "the war factory is up: the vehicles tab has it (and the refinery: its miners)", function()
      local o = game.object(memo["war factory"])
      memo.log = "producers " .. table.concat(bar.producers(4), " ")
      for i, id in ipairs(bar.producers(4)) do
        if id == memo["war factory"] then
          memo.subTab = i
        end
      end
      return o and not o.underConstruction and memo.subTab ~= nil
    end, 900 },
  { "click: the vehicles tab, the war factory's sub-tab", function()
      if bar.selected() ~= 4 then
        click(bar.tab(4))
        return false
      end
      if bar.current(4) ~= memo["war factory"] then
        click(bar.subTab(4, memo.subTab))
        return false
      end
      return bar.button(TANK) ~= nil
    end, 60 },
  { "click: Guardian tanks, one at a time as the money allows, till six are queued or made", function()
      local wf = memo["war factory"]
      local q, made = #game.queue(wf), #mine(TANK)
      local text = buttonText(TANK)
      if q >= 2 and text == tostring(q) then
        memo.counted = true		-- the button says how many are queued
      end
      memo.log = string.format("queue %d, made %d, says %s, money %d", q, made, tostring(text), game.player().money)
      if q + made >= TANKS then
        return memo.counted == true
      end
      -- one click at a time: the next once the game has it (or after a while: the money was short)
      if memo.clicked == q + made and game.frame() - memo.clickFrame < 60 then
        return false
      end
      local b = bar.button(TANK)
      if b and b.enabled and click(b) then
        memo.clicked, memo.clickFrame = q + made, game.frame()
      end
      if b and not b.enabled then
        for _, c in ipairs(game.commands(wf)) do
          if c.name == TANK then
            memo.log = memo.log .. "; the button disabled: " .. tostring(c.why)
          end
        end
      end
      return false
    end, 1800 },
  { "the six tanks are made", function()
      memo.log = #mine(TANK) .. " tanks, money " .. game.player().money
      return #mine(TANK) >= TANKS and #game.queue(memo["war factory"]) == 0
    end, 3600 },
  { "back to the structures tab", function()
      click(bar.tab(1))
      return bar.selected() == 1
    end, 30 },

  -- the army
  { "the tanks in view (they wait by the war factory)", function()
      memo.tanks = mine(TANK)
      local x, y = middle(memo.tanks)
      memo.boxAt = nil
      return x ~= nil and view(x, y)
    end, 300 },
  { "a box around them with the mouse: the six selected, nothing else", function()
      local sel = game.selection()
      local selected = {}
      for _, id in ipairs(sel) do
        selected[id] = true
      end
      local all = true
      for _, id in ipairs(memo.tanks) do
        all = all and selected[id] == true
      end
      if all and #sel == #memo.tanks then
        return selection.state() == "_multiUnitSingleType"
      end
      memo.wait = (memo.wait or 0) - 3
      if memo.wait > 0 then
        return false
      end
      memo.wait = 30
      local x0, y0, x1, y1 = 1e9, 1e9, -1e9, -1e9
      for _, id in ipairs(memo.tanks) do
        local o = game.object(id)
        local sx, sy = game.toScreen(o.x, o.y, o.z)
        if not sx then
          view(middle(memo.tanks))
          return false
        end
        x0, y0, x1, y1 = math.min(x0, sx), math.min(y0, sy), math.max(x1, sx), math.max(y1, sy)
      end
      x0, y0, x1, y1 = x0 - 30, y0 - 40, x1 + 30, y1 + 25
      memo.log = string.format("box %d,%d - %d,%d: %d selected", x0, y0, x1, y1, #sel)
      if over(nil, x0, y0) and over(nil, x1, y1) then
        ui.input.gameDrag(x0, y0, x1, y1)
      end
      return false
    end, 300 },
  { "click: attack move, then the enemy's base on the radar; they go", function()
      if not memo.attackMoved then
        if aim.what() ~= "attackMove" then
          click(selection.commandButton("attackMoveButton"))
          return false
        end
        local tx, ty = memo.enemyAt[1] - 300, memo.enemyAt[2] + 300
        if not view(tx, ty) then
          if aim.what() == nil then
            memo.attackMoved = true
          end
          return false
        end
        local sx, sy = game.toScreen(tx, ty)
        if sx and over(nil, sx, sy) then
          if game.tacticalCmdModes and game.tacticalCmdModes() then
            ui.input.rightClick(sx, sy)
          else
            ui.input.click(sx, sy)
          end
          memo.attackMoved = true
        end
        return false
      end
      return aim.what() == nil
    end, 120 },
  { "they get to the enemy's base", function()
      local x, y = middle(mine(TANK))
      if not x then
        return false
      end
      local d = math.sqrt((x - memo.enemyAt[1]) ^ 2 + (y - memo.enemyAt[2]) ^ 2)
      memo.log = string.format("the tanks %.0f away", d)
      return d < 900
    end, 3600 },

  -- the enemy's buildings: each attacked with a right click on it, the sentry gun first
  { "right clicks on the enemy's buildings, one after another: none is left", function()
      local left = theirs()
      memo.log = #left .. " of theirs left, " .. #mine(TANK) .. " tanks"
      if #left == 0 then
        return true
      end
      table.sort(left, function(a, b)
        local da = a.template == "SovietBaseDefenseGround" and 0 or 1
        local db = b.template == "SovietBaseDefenseGround" and 0 or 1
        if da ~= db then
          return da < db
        end
        return a.id < b.id
      end)
      local t = left[1]
      memo.again = (memo.again or 0) - 3
      if memo.target == t.id and memo.again > 0 then
        return false
      end
      if not view(t.x, t.y) then
        return false
      end
      -- (where the game picks it)
      local sx, sy = game.toScreen(t.x, t.y, t.z)
      for _, dy in ipairs({ 0, -15, -30, -45, 15 }) do
        local at = sx and game.pick(sx, sy + dy)
        if at and at.object == t.id and gameClick(sx, sy + dy, true) then
          if memo.target ~= t.id then
            memo.attacked = (memo.attacked or 0) + 1
            scenario.log(string.format("attacking %s (%d) at frame %d", t.template, t.id, game.frame()))
          end
          memo.target, memo.again = t.id, RE_ATTACK
          return false
        end
      end
      return false
    end, 12000 },

  -- the end
  { "the game is won", function()
      memo.log = "result " .. tostring(game.result())
      return game.result() == "victory"
    end, 300 },
  { "the end of the game is shown: VICTORIOUS", function()
      local st = endgame.state()
      local screen = ui.screen("tacticalendgamedialog")
      if not st or not st.shown or not screen then
        return false
      end
      local panel = screen:child("panel")
      local texts = {}
      for _, c in ipairs(panel:children()) do
        if c.depth == 5 then
          for _, f in ipairs(c:children()) do
            if f.kind == "text" then
              texts[#texts + 1] = f.text
            end
          end
        end
      end
      memo.log = string.format("panel frame %d, texts %s", panel.frame, table.concat(texts, "/"))
      return panel.frame >= 11 and panel.frame <= 20 and #texts == 2 and texts[1] == ui.string("APT:Victorious")
    end, 300 },
  { "it fades out and goes; the game goes on", function()
      local st = endgame.state()
      return st ~= nil and st.closed and not ui.screen("tacticalendgamedialog") and game.inGame()
    end, 4500 },
  { "what it took: the tanks left, the money; a building drawn red over the yard", function()
      local p = game.player()
      local red = 0
      for _, g in pairs(ghost) do
        if g.refused then
          red = red + 1
        end
      end
      scenario.log(string.format("won at frame %d: %d tanks left, %d buildings attacked, money %d, %d drawn red",
                                 game.frame(), #mine(TANK), memo.attacked or 0, p.money, red))
      return p.active and not p.defeated and red > 0
    end, 10 },
})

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
  elseif since > (step[3] <= 60 and 4 * step[3] or step[3]) then
    expect(false, step[1] .. " (not after " .. step[3] .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log = current + 1, 0, nil
  end
  if current > #steps and not memo.reported then
    memo.reported = true
    scenario.log("all steps done at frame " .. t)
    scenario.quit()
  end
end

local frames = {}
for t = 30, 29970, EVERY do
  frames[t] = tick
end
return frames
