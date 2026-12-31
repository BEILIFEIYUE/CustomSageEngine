-- tests/game/soviet_playtest_parity.lua -- UI, Cursor & Selection parity assertions for Soviet items:
-- S3: Bullfrog EjectPassengers powerLocationValid rejects water coordinates (red cursor) and accepts land coordinates;
--     Bullfrog turns ~180 degrees to face rear ejection target before firing
-- S11: Parachuting infantry ejected from Bullfrog are selectable in mid-air
-- S15: Twinblade killed over water keeps dying/collapse wreck at water surface (z >= 195) instead of falling through water to seabed

local ui = require("ui")
local bar = require("hud.commandbar")

local memo = {}

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local steps = {
  { "TacticalHUD initialized for Soviet UI checks", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      bar.update(0)
      return ui.screen("tacticalhud") ~= nil
    end, 15 },

  { "S3 (water cursor): Bullfrog EjectPassengers rejects open water target (red cursor) and accepts land target", function()
      local bf = unit("bf")
      if not bf or not game.powerLocationValid then
        return false
      end
      -- Open water at (350, 1800) vs flat land near bf
      local waterOk = game.powerLocationValid(bf.id, "RA3_SpecialPower_EjectPassengers", 350, 1800)
      local landOk = game.powerLocationValid(bf.id, "RA3_SpecialPower_EjectPassengers", bf.x + 200, bf.y)
      memo.log = string.format("waterOk=%s landOk=%s", tostring(waterOk), tostring(landOk))
      scenario.log("S3-cursor: " .. memo.log)
      return waterOk == false and landOk == true
    end, 30 },

  { "S15: Twinblade killed over water collides wreck with water surface (does not fall to seabed z < 180)", function()
      if game.frame() < 52 then
        return false
      end
      local found = false
      local minZ = 9999
      for _, id in ipairs(game.objects() or {}) do
        local o = game.object(id)
        if o and o.template and string.find(o.template, "SovietAntiGroundAircraft", 1, true) and o.x and o.x < 600 and o.y and o.y > 2050 then
          found = true
          if o.z and o.z < minZ then
            minZ = o.z
          end
        end
      end
      memo.log = string.format("found=%s minZ=%.1f", tostring(found), minZ)
      if found and minZ >= 195 then
        scenario.log("S15-water-wreck: " .. memo.log)
        return true
      end
      return false
    end, 60 },

  { "S3 (rear turn) & S11 (parachute select): Bullfrog turned to rear (~180 deg) and parachuting Conscript is selectable mid-air", function()
      local bf = unit("bf")
      local cp = unit("c_para")
      if not (bf and cp) then
        return false
      end
      -- Wait until c_para is launched high into the air / parachuting (z > 225)
      if not cp.z or cp.z < 225 then
        memo.log = string.format("waiting for parachute launch z=%.1f", cp.z or -1)
        return false
      end
      game.select({ cp.id }, true)
      local sel = game.selection() or {}
      local selectedOk = (#sel == 1 and sel[1] == cp.id)
      -- bf started at facing 180 deg (west) and ejected to (+250, 0) (0 deg, east): cos(rad(angle)) > 0.85
      local bfCos = bf.angle and math.cos(math.rad(bf.angle)) or -1
      memo.log = string.format("cp.z=%.1f selected=%s(#%d) angle=%.1f bfCos=%.2f",
        cp.z or -1, tostring(selectedOk), #sel, bf.angle or -999, bfCos)
      if selectedOk and bfCos > 0.85 then
        scenario.log("S3-S11-ok: " .. memo.log)
        return true
      end
      return false
    end, 50 },

  { "S7: Twinblade rotated nose from 90 deg to ~0 deg (within 10 deg) to align rockets with target", function()
      local tb = unit("tb_atk")
      if not tb or game.frame() < 150 then
        return false
      end
      local cosF = tb.angle and math.cos(math.rad(tb.angle)) or 0
      memo.log = string.format("angle=%.1f cos=%.3f", tb.angle or -999, cosF)
      scenario.log("S7-facing: " .. memo.log)
      return cosF > 0.98
    end, 100 },
}

local current, since = 1, 0
local EVERY = 2

local function tick()
  if HEADLESS then
    ui.update(EVERY * 1000 / 15)
  end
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
for t = 10, 210, EVERY do
  frames[t] = tick
end
return frames
