-- shell/comlink.lua -- CustomSageEngine (R10.7): the ComLink's button (feg_m_comLink), the controller of the screen
-- "feg_m_comlink", which the front end shows over its screens (shell/shell.lua): the star at the top right of the main
-- menu, the skirmish's setup and the settings, as in Red Alert 3.
--
-- The screen (its class put the button and the notifications at 1100, 10): "expandButton" (a std_MouseButton holding
-- comLinkButtonContentMCSymbol: "onlineStateMC" -- "_offLine", the star in its ring, or "_onLine" --, "gameInviteStateMC"
-- and "friendOnlineStateMC", what is waiting: "_off"), which opened the panel of friends, messages and the online
-- account ("panelMC", sliding in: "_maximize" .. "_max"), "notificationMC" (what arrived) and "buttonGuard" (the screen
-- dimmed under the open panel). There are no online services here: the button is shown as it is offline (nothing
-- waiting) and opens nothing; the panel, the notifications and the guard stay hidden.
--
-- For scripts (tests): comlink.button() -> the button (cafe/button.lua), or nil.

local button = require("cafe.button")

local comlink = {}

local HIDDEN = { "buttonGuard", "panelMC", "notificationMC" }
-- (where its class put the button and the notifications: COMLINK_BUTTON_WIDE_SCREEN_X_POS, _Y_POS)
local BUTTON_X, BUTTON_Y = 1100, 10

local s = nil

function comlink.onShow(screen)
  s = { screen = screen }
  for _, name in ipairs(HIDDEN) do
    local o = screen:child(name)
    if o then
      o.visible = false
    end
  end
  for _, name in ipairs({ "expandButton", "notificationMC" }) do
    local o = screen:child(name)
    if o then
      o.x, o.y = BUTTON_X, BUTTON_Y
    end
  end
  local holder = screen:child("expandButton")
  if holder then
    s.button = button.make(holder, "", nil,
      { content = "feg_m_comlink:comLinkButtonContentMCSymbol", states = false, click = "", rollover = "" })
    local content = s.button and s.button.content
    local online = content and content:child("onlineStateMC")
    if online then
      online:gotoAndStop("_offLine")
    end
  end
end

function comlink.onHide(screen)
  s = nil
end

function comlink.button()
  return s and s.button
end

return comlink
