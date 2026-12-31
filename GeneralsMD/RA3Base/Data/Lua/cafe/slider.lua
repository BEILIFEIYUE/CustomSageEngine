-- cafe/slider.lua -- CustomSageEngine (R7.7): Red Alert 3's slider (std_mouseSlider, a Cafe2 component): the options screen's
-- volumes, brightness, mouse sensitivity and tooltip delay.
--
-- The screens place it as "std_mouseSliderSymbol" (empty), the content its construct event names (m_contentSymbol:
-- sliderContentSymbol, of std_mouseSlider) attached into it at depth 100: "_disable", "_selected", "_unselected"; in it
-- "arrowLeftMC" and "arrowRightMC" ("_rollover", "_rollout", "_toggle") with their hit regions "decrementArrowHR" and
-- "incrementArrowHR", "center" (23 ticks "tick1" .. "tick23", each "innerMC": "_on" / "_off"; its "hitRegion" the
-- track), "thumb" (its "hitRegion"), "sliderBG", "labelStatesMC.labelMC.labelTF". What its class did, done here: the
-- value shown by the ticks up to it lit and the thumb on the last of them (of 23: (value - min) * 23 / (max - min));
-- the arrows a step down and up; a press on the track moves the thumb half the way to the mouse (all of it when that is
-- less than a step); the thumb dragged follows the mouse along the track (onDrag as it goes, onChange when let go); the
-- wheel a step a notch.
--
-- slider.new(holder [, options]) -> s, or nil and why. options: min, max (0 .. 100), value, step (1), onChange(s,
--   value), onDrag(s, value)
-- s:setRange(min, max, value)  s:setValue(value)  s:value()  s:enable(on)  s.content  s.enabled

local ui = require("ui")

local slider = {}
local Slider = {}
Slider.__index = Slider

local TICKS = 23
local CONTENT_DEPTH = 100
local DRAG_MS = 30

local function clamp(self, v)
  v = math.floor(v + 0.5)
  return math.max(self.min, math.min(self.max, v))
end

-- the ticks lit up to the value, the thumb on the last of them
local function show(self)
  local c = self.content
  if not c.alive then
    return
  end
  local center = c:child("center")
  local range = math.abs(self.max - self.min)
  local lit = math.floor((self.current - self.min) * TICKS / (range == 0 and 1 or range) + 0.5)
  lit = math.max(0, math.min(TICKS, lit))
  self.lit = lit
  if center then
    for k = 1, TICKS do
      local tick = center:child("tick" .. k)
      local inner = tick and tick:child("innerMC")
      if inner then
        inner:gotoAndPlay(k <= lit and "_on" or "_off")
      end
    end
    local at = center:child("tick" .. math.max(lit, 1))
    local thumb = c:child("thumb")
    if at and thumb and not self.dragging then
      thumb.x = at.x + center.x
    end
  end
end

local function state(self)
  local c = self.content
  if c.alive then
    c:gotoAndPlay(self.enabled and "_unselected" or "_disable")
  end
  show(self)
end

-- the mouse's x in the content's coordinates (the track: "center"'s rectangle there and in the window)
local function mouseX(self)
  local center = self.content:child("center")
  local hit = center and center:child("hitRegion")
  if not hit then
    return nil
  end
  local mx = ui.mouse()
  local wx0, _, wx1 = hit:bounds()
  local lx0, _, lx1 = hit:localBounds()
  if not wx0 or not lx0 or wx1 <= wx0 then
    return nil
  end
  -- (the hit region's rectangle in the content: the center's x added)
  return center.x + lx0 + (mx - wx0) * (lx1 - lx0) / (wx1 - wx0), center.x + lx0, center.x + lx1
end

local function positionToValue(self, position, width)
  position = math.max(0, math.min(width, position))
  return (self.max - self.min) / width * position + self.min
end

local function change(self, v, callback)
  v = clamp(self, v)
  if v == self.current then
    return false
  end
  self.current = v
  show(self)
  if callback and self.onChange then
    self.onChange(self, v)
  end
  return true
end

local function stepBy(self, direction)
  if not self.enabled then
    return
  end
  if change(self, self.current + direction * self.step, true) then
    local arrow = self.content:child(direction < 0 and "arrowLeftMC" or "arrowRightMC")
    if arrow then
      arrow:gotoAndPlay("_toggle")
    end
  end
end

local function stopDrag(self)
  if self.dragging then
    ui.cancel(self.dragging)
    self.dragging = nil
    local x, left, right = mouseX(self)
    if x then
      self.current = clamp(self, positionToValue(self, x - left, right - left))
    end
    show(self)
    if self.onChange then
      self.onChange(self, self.current)
    end
  end
end

local function drag(self)
  local x, left, right = mouseX(self)
  if not x then
    return
  end
  local thumb = self.content:child("thumb")
  if thumb then
    thumb.x = math.max(left, math.min(x, right))
  end
  local v = clamp(self, positionToValue(self, x - left, right - left))
  if v ~= self.current then
    self.current = v
    show(self)
    if self.onDrag then
      self.onDrag(self, v)
    end
  end
end

local function arrow(self, part, hitName, direction)
  local hit = self.content:child(hitName)
  if not hit then
    return
  end
  hit:on("enter", function()
    if self.enabled and part then
      part:gotoAndPlay("_rollover")
    end
  end)
  hit:on("leave", function()
    if self.enabled and part then
      part:gotoAndPlay("_rollout")
    end
  end)
  hit:on("press", function()
    stepBy(self, direction)
  end)
end

function Slider:setRange(min, max, value)
  self.min, self.max = min, max
  self.current = clamp(self, value or self.current)
  show(self)
end

function Slider:setValue(v)
  self.current = clamp(self, v)
  show(self)
end

function Slider:value()
  return self.current
end

function Slider:enable(on)
  self.enabled = on and true or false
  if not self.enabled and self.dragging then
    ui.cancel(self.dragging)
    self.dragging = nil
  end
  state(self)
end

function slider.new(holder, options)
  if not holder or not holder.alive then
    return nil, "no slider"
  end
  options = options or {}
  local params = holder:params() or {}
  local symbol = params.m_contentSymbol or "sliderContentSymbol"
  local content, why = holder:attach("std_mouseslider:" .. symbol, "contentClip", CONTENT_DEPTH)
  if not content then
    return nil, why
  end
  local self = setmetatable({
    holder = holder, content = content, enabled = true,
    min = options.min or tonumber(params.m_nMin) or 0, max = options.max or tonumber(params.m_nMax) or 100,
    step = options.step or tonumber(params.m_nStep) or 1, current = 0,
    onChange = options.onChange, onDrag = options.onDrag,
  }, Slider)
  self.current = clamp(self, options.value or tonumber(params.m_nValue) or self.min)
  local label = content:find("labelStatesMC.labelMC.labelTF")
  if label and label.kind == "text" then
    label.text = ""
  end
  arrow(self, content:child("arrowLeftMC"), "decrementArrowHR", -1)
  arrow(self, content:child("arrowRightMC"), "incrementArrowHR", 1)
  local center = content:child("center")
  local track = center and center:child("hitRegion")
  if track then
    track:on("press", function()
      if not self.enabled then
        return
      end
      local x, left, right = mouseX(self)
      if not x then
        return
      end
      local width = right - left
      local thumb = content:child("thumb")
      local here = x - left
      local was = (thumb and thumb.x or left) - left
      -- (half the way to the mouse; all of it when that is less than a step)
      local position = (here - was) / 2 + was
      local stepWidth = width * self.step / math.max(1, self.max - self.min)
      if math.abs(position - here) < stepWidth then
        position = here
      end
      change(self, positionToValue(self, position, width), true)
    end)
  end
  local thumb = content:child("thumb")
  local thumbHit = thumb and thumb:child("hitRegion")
  if thumbHit then
    thumbHit:on("press", function()
      if self.enabled and not self.dragging then
        self.dragging = ui.every(DRAG_MS, function()
          drag(self)
        end)
      end
    end)
    thumbHit:on("click", function()
      stopDrag(self)
    end)
    thumbHit:on("releaseOutside", function()
      stopDrag(self)
    end)
  end
  content:on("wheel", function(_, notches)
    stepBy(self, notches > 0 and 1 or -1)
  end)
  state(self)
  return self
end

return slider
