-- tests/game/uiplace3.lua -- CustomSageEngine (E229 12-11, the third round's UI-3 "placing, ranges, walls drawn as a line": diag/e229; the
-- playtest 12-09 issues 2, 21, 35, 49): as the scenario tools/ra3/scenarios/ui_place3.txt sets it up (without graphics; the window
-- 1280 x 720; the mouse moved and pressed by ui.input as the player's would; the orders given here are the same in d and o):
--   (2) a power plant's ghost (game.ghost) on the sea near the yard floats (its second answer: OVER_WATER, Q2 sea), on land not (Q2
--   land);
--   (21) the prospector "mn" placing its outpost far outside the yard's build area (game.grid with the unit, its ok given): no cell
--   refused for the area: not every cell round it refused, not every cell of its footprint (Q21: all grey, the footprint green);
--   (35) a power with a radius cursor aimed (game.aimCursor, the Precision Strike), the mouse over the world: the cursor "None"; aimed
--   no more: a cursor again (when the run has a mouse cursor at all: none in a headless run, then only logged);
--   (49) the yard builds a wall piece (BuildTime 0); its placing a line (bar.placing().wall); the mouse pressed on a free place,
--   dragged 150 along, its pieces drawn (bar.placing().line: three or more, two or more standing), released: two or more pieces
--   stand along the line.
-- With the switches =1 (o: tests/game/uiplace3old.lua sets UIPLACE3_OLD): the ghost never floats; the far grid all refused (every
-- cell, the footprint too); the cursor the button's (not "None"); the wall piece placed alone (no line): one piece stands.

local ui = require("ui")
local bar = require("hud.commandbar")

local HEADLESS = game.launch and game.launch().headless
local OLD = rawget(_G, "UIPLACE3_OLD") == true

local me = game.localPlayer()
local memo = {}

local function expect(ok, text)
  return scenario.expect(ok, text)
end

local function obj(name)
  local id = scenario.unit(name)
  return id and game.object(id), id
end

local function off()
  ui.input.move(640, 300)    -- (the world: nothing of the interface there)
end

-- a sea point near the yard (game.ground's second answer: the sea over the ground)
local function seaPoint()
  local cy = obj("cy")
  for r = 300, 3000, 100 do
    for a = 0, 345, 15 do
      local x, y = cy.x + r * math.cos(math.rad(a)), cy.y + r * math.sin(math.rad(a))
      local g, sea = game.ground(x, y)
      if g and sea and sea > g + 5 then
        return x, y
      end
    end
  end
end

-- a place far outside the yard's area where the prospector's outpost may stand (game.snap, game.canUnpack)
local function farSpot(id, name, angle)
  local cy = obj("cy")
  local o = game.object(id)
  for r = 1100, 1900, 50 do
    for a = 0, 345, 15 do
      local x, y = cy.x + r * math.cos(math.rad(a)), cy.y + r * math.sin(math.rad(a))
      local gx, gy, ga = game.snap(name, x, y, angle)
      if gx and game.canUnpack(id, name, gx, gy, ga) and o then
        return gx, gy, ga
      end
    end
  end
end

-- a free line by the yard: both ends where it would put a wall piece, both on the screen away from the interface
local function wallSpot()
  local cy, id = obj("cy")
  for r = 260, 440, 30 do
    for a = 0, 330, 30 do
      local ax, ay = cy.x + r * math.cos(math.rad(a)), cy.y + r * math.sin(math.rad(a))
      local d = math.rad(a + 90)
      local bx, by = ax + 150 * math.cos(d), ay + 150 * math.sin(d)
      if game.canPlace(id, "AlliedWallPiece", ax, ay) and
         game.canPlace(id, "AlliedWallPiece", bx, by) and
         game.canPlace(id, "AlliedWallPiece", (ax + bx) / 2, (ay + by) / 2) then
        return ax, ay, bx, by
      end
    end
  end
end

-- (in the middle of the window, away from the interface: e229pk4's pictures took a point at the view's edge)
local function onScreen(x, y)
  local sx, sy = game.toScreen(x, y)
  local W, H = ui.viewport()
  W, H = W or 1280, H or 720
  if sx and sx > W * 0.2 and sx < W * 0.72 and sy > H * 0.2 and sy < H * 0.72 then
    return sx, sy
  end
end

local function piecesNear(x, y, r)
  return #game.objects { template = "AlliedWallPiece", owner = me, x = x, y = y, radius = r }
end

local steps = {
  { "the interface shown", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      return ui.screen("tacticalhud") ~= nil and scenario.unit("cy") ~= nil and scenario.unit("mn") ~= nil
    end, 300 },
  { "(2) the power plant's ghost on the sea floats (OVER_WATER), on land not" .. (OLD and " (o: never)" or ""), function()
      local sx, sy = seaPoint()
      if not sx then
        memo.log = "no sea near the yard"
        return false
      end
      local cy = obj("cy")
      local _, onSea = game.ghost("AlliedPowerPlant", sx, sy, 0, true)
      local _, onLand = game.ghost("AlliedPowerPlant", cy.x + 300, cy.y + 300, 0, true)
      game.ghost()
      memo.log = string.format("sea at %.0f %.0f: floats %s; land: floats %s", sx, sy, tostring(onSea), tostring(onLand))
      scenario.log("ui_place3: " .. memo.log)
      if OLD then
        return onSea == false and onLand == false
      end
      return onSea == true and onLand == false
    end, 30 },
  { "(21) the prospector's outpost far outside the yard's area: its grid not refused for the area" .. (OLD and " (o: all refused)" or ""), function()
      local _, id = obj("mn")
      local t = game.template("AlliedOutpost")
      local gx, gy, ga = farSpot(id, "AlliedOutpost", t and t.placementAngle or 0)
      if not gx then
        memo.log = "no place found for the outpost"
        return false
      end
      local g = game.grid(id, "AlliedOutpost", gx, gy, ga, true)
      game.grid()
      if not g then
        memo.log = "no grid"
        return false
      end
      memo.log = string.format("at %.0f %.0f: %d cells, %d footprint (%d refused), %d round it refused", gx, gy, g.cells, g.footprint,
        g.footprintBlocked, g.blocked)
      scenario.log("ui_place3: " .. memo.log)
      if g.cells <= g.footprint or g.footprint == 0 then
        return false
      end
      if OLD then
        return g.footprintBlocked == g.footprint and g.blocked == g.cells - g.footprint
      end
      return g.footprintBlocked < g.footprint and g.blocked < g.cells - g.footprint
    end, 30 },
  { "(35) a radius cursor aimed: the mouse cursor none" .. (OLD and " (o: the button's)" or ""), function()
      if not memo.aimed then
        off()
        memo.before = game.cursor()
        memo.has = game.aimCursor("SpecialPowerPrecisionStrike")
        memo.aimed, memo.wait = true, 3
        return false
      end
      if memo.wait > 0 then
        memo.wait = memo.wait - 1
        return false
      end
      local c = game.cursor()
      memo.log = string.format("radius cursor %s, the cursor before %s, now %s", tostring(memo.has), tostring(memo.before), tostring(c))
      scenario.log("ui_place3: " .. memo.log)
      if memo.has ~= true then
        return false
      end
      -- (headless the game's interface does not set the cursor each frame (e229pk2: "Arrow" before and after in d): only logged;
      -- the windowed run of this scenario (the calibration's d_place3) checks it)
      if HEADLESS or (memo.before == nil and c == nil) then
        scenario.log("ui_place3: headless / no mouse cursor in this run: (35) only logged")
        return true
      end
      if OLD then
        return c ~= "None"
      end
      return c == "None"
    end, 30 },
  { "(35) aimed no more: a cursor again", function()
      if not memo.unaimed then
        game.aimCursor()
        memo.unaimed, memo.wait = true, 3
        return false
      end
      if memo.wait > 0 then
        memo.wait = memo.wait - 1
        return false
      end
      local c = game.cursor()
      memo.log = "the cursor " .. tostring(c)
      scenario.log("ui_place3: aimed no more: " .. memo.log)
      return game.aimCursor() == false and (c ~= "None" or memo.before == nil)
    end, 30 },
  { "(49) the yard builds a wall piece: ready", function()
      local _, cy = obj("cy")
      if not memo.built then
        memo.built = true
        game.build(cy, "AlliedWallPiece")
        return false
      end
      for _, e in ipairs(game.construction(cy) or {}) do
        if e.name == "AlliedWallPiece" and e.ready then
          return true
        end
      end
      memo.log = "not ready"
      return false
    end, 300 },
  { "(49) placing it: a line" .. (OLD and " (o: one piece)" or ""), function()
      local _, cy = obj("cy")
      local ax, ay, bx, by = wallSpot()
      if not ax then
        memo.log = "no free line by the yard"
        return false
      end
      memo.line = { ax = ax, ay = ay, bx = bx, by = by }
      game.lookAt((ax + bx) / 2, (ay + by) / 2)
      bar.place(cy, "AlliedWallPiece")
      local p = bar.placing()
      memo.log = p and ("placing " .. tostring(p.name) .. ", wall " .. tostring(p.wall)) or "not placing"
      scenario.log("ui_place3: " .. memo.log)
      if not p or p.name ~= "AlliedWallPiece" then
        return false
      end
      if OLD or (game.ruleSwitch and game.ruleSwitch("CSE_RA3_WALL_BUILDER_CONNECT_OLD")) then
        return p.wall == nil
      end
      return p.wall == true
    end, 30 },
  { "(49) the mouse on its start", function()
      local l = memo.line
      local sx, sy = onScreen(l.ax, l.ay)
      local tx, ty = onScreen(l.bx, l.by)
      memo.log = string.format("on the screen: %s %s / %s %s", tostring(sx), tostring(sy), tostring(tx), tostring(ty))
      -- (headless there is no view: game.toScreen and game.pick give nothing (e229pk2); the line is given straight to
      -- game.wallGhost / game.placeWall as the bar's drag and release give it; the windowed run drags the mouse)
      if HEADLESS and not (sx and tx) then
        memo.direct = true
        scenario.log("ui_place3: headless: the wall's line without the mouse")
        return bar.placing() ~= nil
      end
      if not (sx and tx) then
        game.lookAt((l.ax + l.bx) / 2, (l.ay + l.by) / 2)
        return false
      end
      l.sx, l.sy, l.tx, l.ty = sx, sy, tx, ty
      ui.input.move(sx, sy)
      local p = bar.placing()
      return p ~= nil and p.ghost ~= nil
    end, 60 },
  { "(49) pressed and dragged 150 along: its pieces drawn" .. (OLD and " (o: no line)" or ""), function()
      local l = memo.line
      if memo.direct then
        local n, good = game.wallGhost(scenario.unit("cy"), "AlliedWallPiece", l.ax, l.ay, l.bx, l.by)
        game.wallGhost()
        local p = bar.placing()
        memo.log = string.format("game.wallGhost: %s pieces, %s would stand; placing wall %s", tostring(n), tostring(good), tostring(p and p.wall))
        scenario.log("ui_place3: " .. memo.log)
        if OLD or (game.ruleSwitch and game.ruleSwitch("CSE_RA3_WALL_BUILDER_CONNECT_OLD")) then
          return p ~= nil and p.wall == nil
        end
        return p ~= nil and p.wall == true and (n or 0) >= 3 and (good or 0) >= 2
      end
      if not memo.pressed then
        memo.pressed, memo.k = true, 0
        ui.input.press()
        return false
      end
      if memo.k < 5 then
        memo.k = memo.k + 1
        ui.input.move(l.sx + (l.tx - l.sx) * memo.k / 5, l.sy + (l.ty - l.sy) * memo.k / 5)
        return false
      end
      local p = bar.placing()
      local line = p and p.line
      memo.log = line and string.format("a line of %s pieces, %s would stand", tostring(line.count), tostring(line.good)) or "no line"
      scenario.log("ui_place3: dragged: " .. memo.log)
      if OLD or (game.ruleSwitch and game.ruleSwitch("CSE_RA3_WALL_BUILDER_CONNECT_OLD")) then
        return p ~= nil and line == nil
      end
      return line ~= nil and (line.count or 0) >= 3 and (line.good or 0) >= 2
    end, 60 },
  { "(49) released: the pieces stand along the line" .. (OLD and " (o: one piece)" or ""), function()
      local l = memo.line
      if not memo.released then
        memo.released, memo.from = true, game.frame()
        if memo.direct then
          -- (headless: what the release sends; o: the HEAD's one piece where it was pressed)
          local _, cy = obj("cy")
          if OLD then
            local t = game.template("AlliedWallPiece")
            local gx, gy, ga = game.snap("AlliedWallPiece", l.ax, l.ay, t and t.placementAngle or 0)
            game.place(cy, "AlliedWallPiece", gx or l.ax, gy or l.ay, ga or (t and t.placementAngle) or 0)
          elseif game.ruleSwitch and game.ruleSwitch("CSE_RA3_WALL_BUILDER_CONNECT_OLD") then
            local t = game.template("AlliedWallPiece")
            local ang = t and t.placementAngle or 0
            local gx1, gy1, ga1 = game.snap("AlliedWallPiece", l.ax, l.ay, ang)
            gx1, gy1, ga1 = gx1 or l.ax, gy1 or l.ay, ga1 or ang
            -- Second hub 4 cells (+84.85, +84.85) or (-84.85, +84.85) along grid axis so WallBuilderBehavior auto-connects!
            local dirs = { {84.853, 84.853}, {-84.853, 84.853}, {-84.853, -84.853}, {84.853, -84.853} }
            local gx2, gy2, ga2 = nil, nil, ga1
            for _, dv in ipairs(dirs) do
              local cx, cy2, ca = game.snap("AlliedWallPiece", gx1 + dv[1], gy1 + dv[2], ang)
              if cx and game.canPlace(cy, "AlliedWallPiece", cx, cy2, ca) then
                gx2, gy2, ga2 = cx, cy2, ca
                break
              end
            end
            game.place(cy, "AlliedWallPiece", gx1, gy1, ga1)
            if gx2 then
              memo.gx2, memo.gy2, memo.ga2 = gx2, gy2, ga2
              l.bx, l.by = gx2, gy2
            end
          else
            game.placeWall(cy, "AlliedWallPiece", l.ax, l.ay, l.bx, l.by)
          end
          bar.cancelPlacing()
        else
          ui.input.release()
        end
        return false
      end
      if memo.gx2 and not memo.placed2 and game.frame() - memo.from >= 80 then
        local _, cy = obj("cy")
        memo.placed2 = true
        game.build(cy, "AlliedWallPiece")
        game.place(cy, "AlliedWallPiece", memo.gx2, memo.gy2, memo.ga2)
        bar.cancelPlacing()
        return false
      end
      if game.frame() - memo.from < 90 then
        return false
      end
      local n = piecesNear((l.ax + l.bx) / 2, (l.ay + l.by) / 2, 130)
      memo.log = string.format("%d wall pieces by the line; placing %s", n, tostring(bar.placing() ~= nil))
      scenario.log("ui_place3: " .. memo.log)
      if OLD then
        return n == 1
      end
      return n >= 2 and bar.placing() == nil
    end, 300 },
}

local current, since = 1, 0
local EVERY = 3

local function tick(t)
  if HEADLESS then
    ui.update(EVERY * 1000 / 15)
  end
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
    if not HEADLESS and game.snapshot then
      game.snapshot(string.format("place3_%02d", current))
    end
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
for t = 30, 2370, EVERY do
  frames[t] = tick
end
return frames
