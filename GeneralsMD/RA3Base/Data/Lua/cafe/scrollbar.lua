-- cafe/scrollbar.lua -- CustomSageEngine (R7.7): Red Alert 3's scroll bar (std_mouseScrollbar, a Cafe2 component), as the list
-- boxes use it (cafe/listbox.lua).
--
-- The movie (std_mouseScrollbarSymbol) and what its class did (done here): "arrowTopMC", "arrowBottomMC" (each with
-- "hitRegion"; "_disable", "_highlight", "_unhighlight", "_toggle"), "TrackTop", "TrackMiddle", "TrackBottom" (the track,
-- its middle stretched to the bar's length), "thumbMC" (its "hitRegion"; dragged along the track, between the arrows
-- and a margin as high as an arrow). An arrow held scrolls a step every frame; the thumb, or the track, dragged scrolls
-- to where it is.
--
-- scrollbar.new(clip [, length]) -> bar, or nil and why
-- bar:setSize(length)   bar:setInfo(min, max, value)   bar:visible(on)   bar:enable(on)   bar:width()
-- bar.onDelta(direction) (0: up, 1: down: an arrow)   bar.onThumb(percent) (the thumb dragged: 0..100)

local ui = require("ui")

local scrollbar = {}
local Bar = {}
Bar.__index = Bar

local STEP_MS = 33

local function height(obj)
  local x0, y0, x1, y1 = obj:localBounds()
  return x0 and (y1 - y0) or 0
end

function Bar:width()
  local middle = self.trackMiddle
  if not middle then
    return 0
  end
  local x0, _, x1 = middle:localBounds()
  return x0 and (x1 - x0) or 0
end

local function place(self)
  local span = self.max - self.min
  local zone = self.zone
  local per = span ~= 0 and zone / span or zone
  if self.thumb and not self.dragging then
    self.thumb.y = self.arrowHeight + self.margin + math.floor((self.value - self.min) * per)
  end
end

function Bar:setSize(length)
  self.length = length
  local top, bottom = self.arrowTop, self.arrowBottom
  self.arrowHeight = top and height(top) or 23
  self.margin = self.arrowHeight
  self.zone = length - self.arrowHeight - (bottom and height(bottom) or 23) - 2 * self.margin
  if bottom then
    bottom.y = length - height(bottom)
  end
  if self.trackBottom and bottom then
    self.trackBottom.y = bottom.y - height(self.trackBottom)
  end
  if self.trackMiddle and self.trackTop and self.trackBottom then
    self.trackMiddle.y = self.trackTop.y + height(self.trackTop)
    local want = self.trackBottom.y - self.trackTop.y - height(self.trackTop)
    local now = height(self.trackMiddle)
    if now > 0 and want > 0 then
      self.trackMiddle.scaleY = self.trackMiddle.scaleY * want / now
    end
  end
  self.minThumb = (top and top.y or 0) + self.arrowHeight + self.margin
  self.maxThumb = self.minThumb + self.zone
  place(self)
end

function Bar:setInfo(min, max, value)
  self.min, self.max = min or 0, max or 0
  self.value = math.max(self.min, math.min(value or 0, self.max))
  place(self)
end

function Bar:visible(on)
  self.clip.visible = on and true or false
end

function Bar:enable(on)
  self.enabled = on and true or false
  local label = self.enabled and "_unhighlight" or "_disable"
  for _, part in ipairs({ self.arrowTop, self.arrowBottom, self.thumb }) do
    if part then
      part:gotoAndPlay(label)
    end
  end
end

local function stopRepeat(self)
  if self.repeating then
    ui.cancel(self.repeating)
    self.repeating = nil
  end
end

-- the mouse's y in the bar's own coordinates
local function mouseY(self)
  local _, my = ui.mouse()
  local x0, y0, x1, y1 = self.clip:bounds()
  local lx0, ly0, lx1, ly1 = self.clip:localBounds()
  if not y0 or not ly0 or y1 <= y0 then
    return nil
  end
  -- (the bar is not turned: its own height over the window's)
  local scale = (ly1 - ly0) / self.clip.scaleY / (y1 - y0)
  local top = (ly0 - self.clip.y) / self.clip.scaleY
  return top + (my - y0) * scale
end

local function drag(self)
  local y = mouseY(self)
  if not y then
    return
  end
  y = math.max(self.minThumb, math.min(y, self.maxThumb))
  if self.thumb then
    self.thumb.y = y
  end
  local fraction = self.maxThumb > self.minThumb and (y - self.minThumb) / (self.maxThumb - self.minThumb) or 0
  self.value = self.min + math.floor((self.max - self.min) * fraction + 0.5)
  if self.onThumb then
    self.onThumb(fraction * 100)
  end
end

local function stopDrag(self)
  if self.dragging then
    ui.cancel(self.dragging)
    self.dragging = nil
    place(self)
  end
end

local function arrow(self, part, direction)
  local hit = part and part:child("hitRegion")
  if not hit then
    return
  end
  local step = function()
    -- (what it scrolls sets the bar again: setInfo)
    if self.onDelta then
      self.onDelta(direction)
    end
    part:gotoAndPlay("_toggle")
  end
  hit:on("enter", function()
    if self.enabled then
      part:gotoAndPlay("_highlight")
    end
  end)
  hit:on("leave", function()
    stopRepeat(self)
    if self.enabled then
      part:gotoAndPlay("_unhighlight")
    end
  end)
  hit:on("press", function()
    if not self.enabled then
      return
    end
    stopRepeat(self)
    step()
    self.repeating = ui.every(STEP_MS, step)
  end)
  hit:on("click", function()
    stopRepeat(self)
  end)
  hit:on("releaseOutside", function()
    stopRepeat(self)
  end)
end

function scrollbar.new(clip, length)
  if not clip or not clip.alive then
    return nil, "no scroll bar"
  end
  local self = setmetatable({
    clip = clip,
    arrowTop = clip:child("arrowTopMC"),
    arrowBottom = clip:child("arrowBottomMC"),
    thumb = clip:child("thumbMC"),
    trackTop = clip:child("TrackTop"),
    trackMiddle = clip:child("TrackMiddle"),
    trackBottom = clip:child("TrackBottom"),
    min = 0, max = 0, value = 0,
    enabled = true,
  }, Bar)
  local params = clip:params() or {}
  self:setSize(length or tonumber(params.m_nLength) or 100)
  arrow(self, self.arrowTop, 0)
  arrow(self, self.arrowBottom, 1)
  local thumbHit = self.thumb and self.thumb:child("hitRegion")
  if thumbHit then
    thumbHit:on("enter", function()
      if self.enabled and not self.dragging then
        self.thumb:gotoAndPlay("_highlight")
      end
    end)
    thumbHit:on("leave", function()
      if self.enabled and not self.dragging then
        self.thumb:gotoAndPlay("_unhighlight")
      end
    end)
    thumbHit:on("press", function()
      if self.enabled and not self.dragging then
        self.dragging = ui.every(STEP_MS, function()
          drag(self)
        end)
      end
    end)
    thumbHit:on("click", function()
      stopDrag(self)
    end)
    thumbHit:on("releaseOutside", function()
      stopDrag(self)
      self.thumb:gotoAndPlay("_unhighlight")
    end)
  end
  local trackHit = self.trackMiddle and self.trackMiddle:child("hitRegion")
  if trackHit then
    trackHit:on("press", function()
      if self.enabled and not self.dragging then
        drag(self)
        self.dragging = ui.every(STEP_MS, function()
          drag(self)
        end)
      end
    end)
    trackHit:on("click", function()
      stopDrag(self)
    end)
    trackHit:on("releaseOutside", function()
      stopDrag(self)
    end)
  end
  self:enable(true)
  return self
end

return scrollbar
