-- hud/timers.lua -- CustomSageEngine (R7.6): the superweapons' timers of the in-game interface, TacticalHUDSpecialPowerTimers,
-- which hud/tactical.lua loads into main.specialPowerTimerDisplay.
--
-- The movie, and what its scripts did (done here): a stack of "Timer"s for each player whose powers have their
-- countdown shown to all (the superweapons: every player's, the enemies' too), 42 apart from the left in the order
-- they came; in a stack each timer is attached in the "childStage" of the one below it. A Timer (42 x 42, its bottom
-- at 0): "image" its power's picture (a RenderImage: the power's TimerImage), "timerText.timeField" the time left
-- ("m:ss"; "READY", APT:READY, once it is ready), "innerFrame" a white frame in its player's colour, and over it all an
-- invisible button (at depth 7) that takes the mouse. Its childStage is 21 up (the timers above it half over it); the
-- mouse over a stack opens it ("_down": 42 up), off it closes it again ("_up"). A click on a timer moves the view to
-- its superweapon.
--
-- timers.attach(stage); timers.update(ms); timers.detach().
-- For scripts (tests): timers.list() -> { { object, owner, power, text, color, clip }, ... } the timers shown, stack
-- by stack, each from the bottom up.

local ui = require("ui")

local timers = {}

local STACK_WIDTH = 42
local REFRESH_EVERY = 250	-- ms between looks at the game's timers

local s = nil

local function readyText()
  if not s.ready then
    s.ready = ui.string("APT:READY") or "READY"
  end
  return s.ready
end

local function timeText(t)
  if (t.ready or 0) >= 1 then
    if not game.ruleSwitch or game.ruleSwitch("CSE_RA3_TIMER_ZERO_TEXT_OLD") then
      return "0:00"
    end
    return readyText()
  end
  local secs = math.max(0, math.ceil(t.seconds or 0))
  return string.format("%d:%02d", math.floor(secs / 60), secs % 60)
end

-- the colours of the players (they do not change in a game)
local function colorOf(owner)
  local c = s.colors[owner]
  if c == nil then
    local p = game.player(owner)
    c = p and p.color and (p.color % 0x1000000) or 0xffffff
    s.colors[owner] = c
  end
  return c
end

local function find(clip, path)
  return clip and clip.alive and clip:find(path) or nil
end

-- a stack's timers open (the mouse over it) or closed
local function openStack(stack, open)
  if stack.open == open then
    return
  end
  stack.open = open
  for _, t in ipairs(stack.timers) do
    if t.clip.alive then
      t.clip:gotoAndPlay(open and "_down" or "_up")
    end
  end
end

local function atDepth(obj, depth)
  for _, c in ipairs(obj:children()) do
    if c.depth == depth then
      return c
    end
  end
  return nil
end

local function newTimer(stack, holder, name, depth)
  local clip = holder:attach("tacticalhudspecialpowertimers:Timer", name, depth)
  if not clip then
    return nil
  end
  local t = { clip = clip, button = atDepth(clip, 7) }
  if t.button then
    t.button:on("click", function()
      local o = t.data and game.object(t.data.object)
      if o then
        game.lookAt(o.x, o.y)
      end
    end)
  end
  local frame = find(clip, "innerFrame")
  if frame then
    frame.color = stack.color
  end
  return t
end

-- a player's stack, made again from its timers' data (in their order)
local function build(stack)
  if stack.bottom and stack.bottom.alive then
    stack.bottom:remove()
  end
  stack.timers, stack.bottom, stack.open = {}, nil, false
  s.nextId = s.nextId + 1
  local below = nil
  for i, data in ipairs(stack.data) do
    local holder = below and find(below.clip, "childStage") or s.root
    local t = newTimer(stack, holder, i == 1 and ("Stack" .. s.nextId) or "child", i == 1 and s.nextId or 3)
    if not t then
      break
    end
    if i == 1 then
      stack.bottom = t.clip
    end
    t.data = data
    stack.timers[#stack.timers + 1] = t
    below = t
  end
end

local function show(t)
  local d = t.data
  local text = timeText(d)
  if t.text ~= text then
    t.text = text
    local field = find(t.clip, "timerText.timeField")
    if field then
      field.text = text
    end
  end
  local image = find(t.clip, "image")
  if image and d.image and image.image ~= d.image then
    image.image = d.image
  end
end

local function refresh()
  -- the game's timers, by player, in the order they came
  local byOwner = {}
  for _, d in ipairs(game.timers()) do
    local list = byOwner[d.owner]
    if not list then
      list = {}
      byOwner[d.owner] = list
    end
    list[#list + 1] = d
  end
  -- the stacks gone, those to make again (a timer gone or come), the new ones
  local kept = {}
  for _, stack in ipairs(s.stacks) do
    local now = byOwner[stack.owner]
    if now then
      -- (the old order, then what is new)
      local data = {}
      local have = {}
      for _, d in ipairs(now) do
        have[d.object .. "/" .. d.power] = d
      end
      local same = true
      for _, d in ipairs(stack.data) do
        local k = d.object .. "/" .. d.power
        if have[k] then
          data[#data + 1] = have[k]
          have[k] = nil
        else
          same = false
        end
      end
      for _, d in ipairs(now) do
        local k = d.object .. "/" .. d.power
        if have[k] then
          data[#data + 1] = d
          same = false
        end
      end
      stack.data = data
      stack.dirty = not same
      kept[#kept + 1] = stack
      byOwner[stack.owner] = nil
    elseif stack.bottom and stack.bottom.alive then
      stack.bottom:remove()
    end
  end
  for owner, list in pairs(byOwner) do
    kept[#kept + 1] = { owner = owner, color = colorOf(owner), data = list, timers = {}, dirty = true }
  end
  s.stacks = kept
  for i, stack in ipairs(s.stacks) do
    if stack.dirty then
      build(stack)
      stack.dirty = false
    else
      for k, t in ipairs(stack.timers) do
        t.data = stack.data[k]
      end
    end
    if stack.bottom and stack.bottom.alive then
      stack.bottom.x = (i - 1) * STACK_WIDTH
    end
    for _, t in ipairs(stack.timers) do
      if t.clip.alive and t.data then
        show(t)
      end
    end
  end
end

function timers.attach(stage)
  timers.detach()
  if not stage then
    return false
  end
  s = { root = stage, stacks = {}, colors = {}, nextId = 0, since = REFRESH_EVERY }
  return true
end

function timers.detach()
  s = nil
end

-- the stack the mouse is over (its timers' buttons): open; the others closed
local function hovered()
  local h = ui.hover()
  for _, stack in ipairs(s.stacks) do
    local over = false
    for _, t in ipairs(stack.timers) do
      over = over or (h ~= nil and t.button ~= nil and t.button.alive and h.id == t.button.id)
    end
    openStack(stack, over)
  end
end

function timers.update(ms)
  if not s or not s.root.alive or not game.inGame() then
    return
  end
  hovered()
  s.since = s.since + (ms or 0)
  if s.since < REFRESH_EVERY then
    return
  end
  s.since = 0
  refresh()
end

function timers.list()
  local out = {}
  for _, stack in ipairs(s and s.stacks or {}) do
    for _, t in ipairs(stack.timers) do
      if t.data then
        out[#out + 1] = { object = t.data.object, owner = t.data.owner, power = t.data.power, text = t.text,
                          color = stack.color, clip = t.clip }
      end
    end
  end
  return out
end

return timers
