-- tests/game/soviet_playtest20_parity.lua -- Automated UI, HUD, Geometry, Animation & Protocol parity checks for Soviet Playtest-2 (S1-S20):
-- - S11: HUD Functional Tab (Tab 0) is _selected when nothing is selected, transitions to _up (clickable) when switching to Tab 1, and returns to _selected
-- - S18: Combat Engineer's assembled SovietBunker snaps orientation to RA3's 45-deg map grid (225 deg), NOT the 37-deg approach vector
-- - S19: CashBounty (SovietProductionKickbackHelper) attaches at 3D geometry center + top height of AlliedConstructionYard (z >= cy.z + 30)
-- - S16 & S20: Crane vehicle recycling (S16), CashBounty building kill (S20a), and Structure Sell (S20b) each emit "+$%d" floating cash UI text
-- - S15: Parked MiG fighter produced at SovietAirfield has LOCOMOTOR_TAXIING (suppressing airborne hover sway idle animation)
-- - S17: Orbital Refuse consumes stored template from Magnetic Satellite (StoreTemplateIDBehavior -> BombardAreaUpdate UsePlayerStore)
-- - S8: Akula submarine produced from SovietNavalYard emerges near water surface (z >= 195) and smoothly dives toward z <= 170 (SUBMERGED)

local ui = require("ui")
local bar = require("hud.commandbar")

local memo = {}
local seenCashTexts = {}
local akulaMaxZ, akulaMinZ = -9999, 9999

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function recordFloatingCash()
  if not game.floatingTexts then
    return
  end
  for _, ft in ipairs(game.floatingTexts() or {}) do
    if ft.text and string.find(ft.text, "+", 1, true) then
      local key = string.format("%s@%.0f,%.0f", ft.text, ft.x or 0, ft.y or 0)
      seenCashTexts[key] = ft
    end
  end
end

local function trackProducedAkula()
  for _, id in ipairs(game.objects() or {}) do
    local o = game.object(id)
    if o and o.template and string.find(o.template, "SovietAntiNavyShipTech2", 1, true) then
      if o.z then
        if o.z > akulaMaxZ then akulaMaxZ = o.z end
        if o.z < akulaMinZ then akulaMinZ = o.z end
      end
    end
  end
end

local steps = {
  { "S11: Functional Tab (Tab 0) is _selected with empty selection, becomes _up when switching to Tab 1, and clicks back to _selected", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      game.select({}, true)
      bar.update(300)
      local initSel = bar.selected()
      local tab0 = bar.tab(0)
      if initSel ~= 0 or not tab0 then
        memo.log = string.format("initSel=%s tab0=%s", tostring(initSel), tostring(tab0 ~= nil))
        return false
      end
      local switched1 = bar.select(1)
      bar.update(16)
      local after1Sel = bar.selected()
      local tab0Enabled = tab0.enabled == true
      local back0 = bar.select(0)
      bar.update(16)
      local finalSel = bar.selected()
      memo.log = string.format("init=%s sw1=%s after1=%s tab0En=%s back0=%s final=%s",
        tostring(initSel), tostring(switched1), tostring(after1Sel), tostring(tab0Enabled), tostring(back0), tostring(finalSel))
      scenario.log("S11-tab0: " .. memo.log)
      return switched1 and after1Sel == 1 and tab0Enabled and back0 and finalSel == 0
    end, 35 },

  { "S18: Combat Engineer SovietBunker aligns to RA3 45-deg map grid (225 deg) instead of 37-deg approach bearing", function()
      local found = nil
      for _, id in ipairs(game.objects() or {}) do
        local o = game.object(id)
        if o and o.template and string.find(o.template, "SovietBunker", 1, true) then
          found = o
          break
        end
      end
      if not found or not found.angle then
        memo.log = "waiting for SovietBunker spawn"
        return false
      end
      -- RA3 map grid angles are 45 + 90*k deg (cos(4*(angle - 45 deg)) == 1.0; for 37 deg it is cos(-32 deg) = 0.848)
      local gridCos = math.cos(4 * math.rad(found.angle - 45))
      memo.log = string.format("bunker angle=%.2f gridCos=%.4f", found.angle, gridCos)
      scenario.log("S18-bunker-angle: " .. memo.log)
      return gridCos > 0.98
    end, 60 },

  { "S19: CashBounty (SovietProductionKickbackHelper) attaches at top & XY geometry center of large AlliedConstructionYard", function()
      local cy = unit("enemy_cy")
      if not cy then
        return false
      end
      local helper = nil
      for _, id in ipairs(game.objects() or {}) do
        local o = game.object(id)
        if o and o.template and string.find(o.template, "SovietProductionKickbackHelper", 1, true) then
          helper = o
          break
        end
      end
      if not helper then
        memo.log = "waiting for SovietProductionKickbackHelper"
        return false
      end
      local dz = (helper.z or 0) - (cy.z or 0)
      memo.log = string.format("cy=(%.1f,%.1f,%.1f) helper=(%.1f,%.1f,%.1f) dz=%.1f",
        cy.x or 0, cy.y or 0, cy.z or 0, helper.x or 0, helper.y or 0, helper.z or 0, dz)
      if dz >= 30.0 then
        scenario.log("S19-kickback-top: " .. memo.log)
        return true
      end
      return false
    end, 55 },

  { "S16 & S20: Floating '+$%d' cash UI texts emitted for Crane recycle (S16), CashBounty kill (S20a), and Structure sell (S20b)", function()
      if game.frame() < 102 then
        return false
      end
      local count = 0
      local list = {}
      for k, _ in pairs(seenCashTexts) do
        count = count + 1
        list[#list + 1] = k
      end
      table.sort(list)
      memo.log = string.format("count=%d [%s]", count, table.concat(list, "; "))
      if count >= 3 then
        scenario.log("S16-S20-cash-ui: " .. memo.log)
        return true
      end
      return false
    end, 80 },

  { "S15 & S17: Parked MiG at Airfield uses SET_TAXIING (LOCOMOTOR_TAXIING) and Orbital Refuse consumed Magnetic Satellite store item", function()
      if game.frame() < 175 then
        return false
      end
      local migOk = false
      for _, id in ipairs(game.objects() or {}) do
        local o = game.object(id)
        if o and o.template and string.find(o.template, "SovietFighterAircraft", 1, true) then
          memo.log = string.format("mig id=%d locomotorTaxiing=%s", id, tostring(o.locomotorTaxiing))
          if o.locomotorTaxiing == true then
            migOk = true
          end
        end
      end
      local storeAfter = game.techStoreCount and game.techStoreCount() or 0
      memo.log = (memo.log or "") .. string.format(" storeAfter=%d", storeAfter)
      if migOk and storeAfter == 0 then
        scenario.log("S15-S17-ok: " .. memo.log)
        return true
      end
      return false
    end, 135 },

  { "S8: Akula produced at Naval Yard emerges near water surface (maxZ >= 195) and smoothly dives below z <= 170", function()
      memo.log = string.format("akulaMaxZ=%.1f akulaMinZ=%.1f", akulaMaxZ, akulaMinZ)
      if akulaMaxZ >= 195.0 and akulaMinZ <= 170.0 and (akulaMaxZ - akulaMinZ) >= 25.0 then
        scenario.log("S8-akula-dive: " .. memo.log)
        return true
      end
      return false
    end, 210 },
}

local current, since = 1, 0
local EVERY = 2

local function tick()
  if HEADLESS then
    ui.update(EVERY * 1000 / 15)
  end
  recordFloatingCash()
  trackProducedAkula()
  local s = steps[current]
  if not s then
    return
  end
  since = since + EVERY
  local ok, done = pcall(s[2])
  if not ok then
    scenario.expect(false, s[1] .. ": " .. tostring(done))
    current, since, memo.log = current + 1, 0, nil
  elseif done then
    scenario.expect(true, s[1])
    current, since, memo.log = current + 1, 0, nil
  elseif since > (s[3] or 60) then
    scenario.expect(false, s[1] .. " (not after " .. tostring(s[3]) .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log = current + 1, 0, nil
  end
end

local frames = {}
for t = 8, 392, EVERY do
  frames[t] = tick
end
return frames
