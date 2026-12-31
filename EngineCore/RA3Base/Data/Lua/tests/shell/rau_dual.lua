-- tests/shell/rau_dual.lua -- CustomSageEngine: Switch 2 (Dual RA3 + RAU front-end & faction badges) test:
--
--   customsageengine.exe ... -ra3game <RA3 dir> -raugame <RAU dir> -win -xres 1280 -yres 720 -ra3ui tests/shell/rau_dual
--
-- Verifies 6 playable factions (3 RA3 + 3 RAU), RAU visual flag badges ("rauflag:..."), localized RAU faction labels,
-- AI personality choices for RAU sides, and combined RA3 + RAU map list.

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local skirmish = require("shell.skirmish")

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("rau_dual: " .. (ok and "PASS " or "FAIL ") .. text)
  return ok
end

local function finish()
  print(string.format("rau_dual: %d passed, %d failed", passed, failed))
  ui.quit()
end

ui.after(250, function()
  expect(game.uprisingMode() == "dual", "game.uprisingMode() is 'dual'")
  local factions = game.factions()
  local ra3Count, rauCount, rauBadged, rauLabeled = 0, 0, 0, 0
  local rauSovietTemplate = nil
  for _, f in ipairs(factions) do
    if f.template >= 0 then
      if f.origin == "rau" then
        rauCount = rauCount + 1
        if f.image and f.image:sub(1, 8) == "rauflag:" then
          rauBadged = rauBadged + 1
        end
        if f.label and (f.label:find("起义", 1, true) or f.label:find("(RAU)", 1, true)) then
          rauLabeled = rauLabeled + 1
        end
        if f.side == "RAUSoviet" then
          rauSovietTemplate = f.template
        end
      elseif f.origin == "ra3" then
        ra3Count = ra3Count + 1
      end
    end
  end
  expect(ra3Count == 3 and rauCount == 3, "6 playable factions: 3 RA3 + 3 RAU (" .. ra3Count .. " + " .. rauCount .. ")")
  expect(rauBadged == 3, "all 3 RAU factions have rauflag: visual badge image")
  expect(rauLabeled == 3, "all 3 RAU factions have localized RAU suffix in label")

  expect(shell.go("skirmish"), "navigate to skirmish screen")
  ui.after(450, function()
    expect(shell.current() == "skirmish", "skirmish screen shown")
    local hasRa3Map, hasEp1Map = false, false
    for _, m in ipairs(skirmish.maps() or {}) do
      local nm = (m.name or ""):lower()
      if nm:find("_ep1", 1, true) then
        hasEp1Map = true
      elseif nm:sub(1, 6) == "map_mp" then
        hasRa3Map = true
      end
    end
    expect(hasRa3Map and hasEp1Map, "both RA3 and Uprising *_ep1 maps listed in dual mode")

    local sui = skirmish.ui()
    local fMenu1 = sui and sui.slots and sui.slots[1] and sui.slots[1].faction
    local fMenu2 = sui and sui.slots and sui.slots[2] and sui.slots[2].faction
    local pMenu2 = sui and sui.slots and sui.slots[2] and sui.slots[2].personality
    expect(fMenu1 ~= nil and #fMenu1.shown == 8, "slot 1 faction dropdown has 8 entries (Random + 6 factions + Observer)")
    expect(fMenu2 ~= nil and #fMenu2.shown == 7, "AI slot 2 faction dropdown has 7 entries (Random + 6 factions)")

    -- Select RAUSoviet on AI slot 2 and open slot 1's faction dropdown so all 6 flags + RAU badges render!
    if fMenu2 and rauSovietTemplate then
      for idx, val in ipairs(fMenu2.values) do
        if val == rauSovietTemplate then
          fMenu2:select(idx)
          if fMenu2.onChange then
            fMenu2.onChange(fMenu2, idx, val)
          end
          break
        end
      end
    end
    expect(pMenu2 ~= nil and #pMenu2.shown >= 4,
           "AI slot 2 with RAUSoviet populates Uprising AI personalities (" .. tostring(pMenu2 and #pMenu2.shown) .. ")")

    if fMenu1 then
      fMenu1.entries = 8
      fMenu1:setData(fMenu1.shown, fMenu1.values)
      fMenu1:open()
    end
    ui.after(150, finish)
  end)
end)
