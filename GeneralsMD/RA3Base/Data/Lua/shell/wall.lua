-- shell/wall.lua -- CustomSageEngine (R7.7): the main menu's wall (the scene of fe_shared_mainMenuLib, in the main menu's
-- wallMC): its bombs and airships, what their factories' classes (bombAnimationFactory, blimpAnimationFactory, of
-- main_mouse) did, done here. Each factory is a movie clip of the scene, its parameters those of its placement
-- (m_maxBombs, m_scale, m_exploding, m_stepSize, m_contentMC; m_maxBlimps, m_type).
--
-- Bombs (FarBackBombFactoryMC, BackBombFactoryMC, bombFactoryMC): one more every 10 frames up to the factory's
-- number, each a copy of its bomb ("bomb" .. i at depth 100 - i; the front one's frontBombMC, the others' the clip
-- m_contentMC names) made smaller (m_scale), above the wall (x anywhere across one and a half widths of the screen, y
-- -100 to -200); each frame they fall (x and y m_stepSize further, turning a degree more, up to 45) until y 860, then
-- start above again; the front ones (m_exploding) explode there first ("_fire" of their timeline, whose last frame
-- had the factory start it above again).
-- Airships (farBlimps, midBlimps, blimpFactoryMC): a copy of the factory's airship (m_type: 0 frontBlimpMC, 1
-- midBlimpMC, 2 farBlimpMC; "blimp_" .. i at depth 10 + number - i), smaller, at its x and a y from 0 to 200, the
-- first at once, the next 600 frames later once the one before is two of its widths across; each frame they move
-- m_stepSize to the right, back to where they started past x 2400.
--
-- wall.start(screen) -> the number of factories found   wall.stop()   wall.state() -> { bombs, blimps, exploded, fronts }

local ui = require("ui")

local wall = {}

local FRAME_MS = 33		-- (30 frames a second, the screens' rate)

local BOMB = { CYCLES = 10, MAX_Y = 860, ANGLE = 45, WIDTH = 1365, FIRE_FRAMES = 15 }
local FIRE_FIRST = 3	-- (the front bomb's timeline: frames 1-3 the bomb, 4-8 its explosion, "_fire")
local BLIMP = { CYCLES = 600, MAX_X = 2400, Y_RANGE = 200, LEVEL = 10 }
local BLIMP_TEMPLATES = { [0] = "frontBlimpMC", [1] = "midBlimpMC", [2] = "farBlimpMC" }

-- the factories and their placements' parameters (as fe_shared_mainMenuLib gives them, when the placement has none)
local FACTORIES = {
  FarBackBombFactoryMC = { bombs = true, m_maxBombs = 10, m_scale = 0.1, m_exploding = false, m_stepSize = 1,
                           m_contentMC = "farBombMC" },
  BackBombFactoryMC = { bombs = true, m_maxBombs = 40, m_scale = 0.25, m_exploding = false, m_stepSize = 4,
                        m_contentMC = "farBombMC" },
  bombFactoryMC = { bombs = true, m_maxBombs = 10, m_scale = 0.5, m_exploding = true, m_stepSize = 8,
                    m_contentMC = "frontBombMC" },
  farBlimps = { m_scale = 0.1, m_maxBlimps = 3, m_type = 2, m_stepSize = 0.25 },
  midBlimps = { m_scale = 0.3, m_maxBlimps = 2, m_type = 2, m_stepSize = 0.5 },
  blimpFactoryMC = { m_scale = 0.75, m_maxBlimps = 2, m_type = 0, m_stepSize = 1 },
}

local s = nil

local function number(params, defaults, key)
  return tonumber(params[key]) or defaults[key]
end

local function flag(params, defaults, key)
  local v = params[key]
  if v == nil then
    return defaults[key]
  end
  return v == "true" or v == "1"
end

-- the factories under an object (by name, at any depth)
local function findFactories(obj, out, depth)
  if depth > 12 then
    return
  end
  for _, c in ipairs(obj:children() or {}) do
    if c.kind == "movieclip" then
      if FACTORIES[c.name] then
        out[#out + 1] = c
      else
        findFactories(c, out, depth + 1)
      end
    end
  end
end

local function width(obj)
  local x0, _, x1 = obj:localBounds()
  return x0 and (x1 - x0) or 0
end

local function newX()
  return BOMB.WIDTH * 1.5 * math.random() - BOMB.WIDTH / 2
end

local function scaled(copy, scale)
  copy.scaleX = copy.scaleX * scale
  copy.scaleY = copy.scaleY * scale
end

-- bombs -------------------------------------------------------------------------------------------------------------

-- (R10.10: declared before addBomb, whose explosion's last frame calls it: it was a global there, nil, so a bomb that had
-- exploded lay on the ground, level, until the fallback below put it above again)
local resetBomb

local function addBomb(f)
  local index = #f.items
  local copy = f.template:duplicate("bomb" .. index, 100 - index)
  if not copy then
    f.max = index
    return
  end
  local b = { clip = copy, state = "ready" }
  if f.exploding then
    -- (the explosion's last frame: _parent.reset(this.mID); R10.10: its last frame goes back to "_reset" itself, so the
    -- frame entered after it is the first: the explosion's frames seen, then one of the bomb's)
    copy:on("frame", function(_, n)
      if b.state == "fire" then
        if n > FIRE_FIRST then
          b.burning = true
        elseif b.burning then
          resetBomb(b)
        end
      end
    end)
  end
  copy.x = newX()
  scaled(copy, f.scale)
  copy.y = -100 * (1 + math.random())
  copy.alpha = 1
  f.items[#f.items + 1] = b
end

resetBomb = function(b)
  b.burning = nil
  b.state = "ready"
  b.fired = nil
  b.clip.x = newX()
  b.clip.y = -100 * (1 + math.random())
  b.clip.rotation = 0
  b.clip.alpha = 1
end

local function bombFrame(f)
  if #f.items < f.max then
    if f.cycle >= BOMB.CYCLES then
      addBomb(f)
      f.cycle = 0
    else
      f.cycle = f.cycle + 1
    end
  end
  for _, b in ipairs(f.items) do
    local c = b.clip
    if c.alive then
      local y = c.y
      if y > BOMB.MAX_Y and f.exploding then
        if b.state == "ready" then
          b.state = "fire"
          b.fired = 0
          c.rotation = 0
          c:gotoAndPlay("_fire")
          s.exploded = s.exploded + 1
        elseif b.state == "fire" then
          -- (R10.10) its explosion over: the timeline back at "_reset" (its frames 1-3, the bomb itself; "_fire" is 4-8,
          -- its last frame going back there) -- above again at once, not lying on the ground, level, until the fallback
          local fr = c.frame
          if fr and fr > FIRE_FIRST then
            b.burning = true
          elseif b.burning then
            resetBomb(b)
          end
          -- (should its last frame pass unseen)
          if b.state == "fire" then
            b.fired = b.fired + 1
            if b.fired > BOMB.FIRE_FRAMES then
              resetBomb(b)
            end
          end
        end
      elseif y < BOMB.MAX_Y then
        c.x = c.x + f.step
        c.y = y + f.step
        c.rotation = math.min(c.rotation + 1, BOMB.ANGLE)
      else
        resetBomb(b)
      end
    end
  end
end

-- airships ----------------------------------------------------------------------------------------------------------

local function addBlimp(f)
  local index = #f.items
  local copy = f.template:duplicate("blimp_" .. index, BLIMP.LEVEL + f.max - index)
  if not copy then
    f.max = index
    return
  end
  scaled(copy, f.scale)
  local b = { clip = copy, origin = copy.x }
  copy.y = math.random() * BLIMP.Y_RANGE
  copy.alpha = 1
  f.items[#f.items + 1] = b
end

local function lastBlimpClear(f)
  local last = f.items[#f.items]
  return not last or not last.clip.alive or last.clip.x > 2 * width(last.clip)
end

local function blimpFrame(f)
  if #f.items < f.max then
    if f.cycle < BLIMP.CYCLES then
      f.cycle = f.cycle + 1
    elseif lastBlimpClear(f) then
      f.cycle = 0
      addBlimp(f)
    end
  end
  for _, b in ipairs(f.items) do
    local c = b.clip
    if c.alive then
      if c.x > BLIMP.MAX_X then
        c.x = b.origin
      else
        c.x = c.x + f.step
      end
    end
  end
end

-- -------------------------------------------------------------------------------------------------------------------

local function frame()
  if not s then
    return
  end
  for _, f in ipairs(s.factories) do
    if f.factory.alive then
      if f.bombs then
        bombFrame(f)
      else
        blimpFrame(f)
      end
    end
  end
end

function wall.start(screen)
  wall.stop()
  local found = {}
  findFactories(screen, found, 0)
  s = { factories = {}, exploded = 0 }
  for _, factory in ipairs(found) do
    local defaults = FACTORIES[factory.name]
    local params = factory:params() or {}
    local f = { factory = factory, name = factory.name, bombs = defaults.bombs, items = {}, cycle = 0,
                scale = number(params, defaults, "m_scale"), step = number(params, defaults, "m_stepSize") }
    if f.bombs then
      f.max = number(params, defaults, "m_maxBombs")
      f.exploding = flag(params, defaults, "m_exploding")
      f.template = factory:child(f.exploding and "frontBombMC" or (params.m_contentMC or defaults.m_contentMC))
    else
      f.max = number(params, defaults, "m_maxBlimps")
      f.template = factory:child(BLIMP_TEMPLATES[number(params, defaults, "m_type")] or "farBlimpMC")
    end
    if f.template then
      s.factories[#s.factories + 1] = f
      if f.bombs then
        addBomb(f)
      else
        f.cycle = math.random() * BLIMP.CYCLES
        addBlimp(f)
      end
    end
  end
  s.timer = ui.every(FRAME_MS, frame)
  return #s.factories
end

function wall.stop()
  if s and s.timer then
    ui.cancel(s.timer)
  end
  s = nil
end

function wall.state()
  if not s then
    return nil
  end
  local bombs, blimps = 0, 0
  for _, f in ipairs(s.factories) do
    if f.bombs then
      bombs = bombs + #f.items
    else
      blimps = blimps + #f.items
    end
  end
  -- (R10.10) the front (exploding) bombs: their state, timeline frame and place on the screen (tests/window/bombs.lua)
  local fronts = {}
  for _, f in ipairs(s.factories) do
    if f.bombs and f.exploding then
      for _, b in ipairs(f.items) do
        if b.clip.alive then
          local x0, y0, x1, y1 = b.clip:bounds()
          fronts[#fronts + 1] = { state = b.state, frame = b.clip.frame, x0 = x0, y0 = y0, x1 = x1, y1 = y1,
                                  y = b.clip.y, rotation = b.clip.rotation }
        end
      end
    end
  end
  return { factories = #s.factories, bombs = bombs, blimps = blimps, exploded = s.exploded, fronts = fronts }
end

return wall
