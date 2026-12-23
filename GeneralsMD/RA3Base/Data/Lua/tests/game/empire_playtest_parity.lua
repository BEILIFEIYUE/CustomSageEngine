-- tests/game/empire_playtest_parity.lua -- UI & CommandBar parity assertions for Empire items:
-- E2: ReplaceSelfSpecialAbility remains clickable (available == true) while approaching first unpack target
-- E18: JapanConstructionYard exposes MAIN_STRUCTURE overhead production bar while producing JapanPowerPlantEgg
-- E19: JapanConstructionYard greys out sibling MAIN_STRUCTURE egg buttons ("its queue is busy") while OTHER_STRUCTURE stays available

local ui = require("ui")
local bar = require("hud.commandbar")

local memo = {}

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function findPower(obj, name)
  for _, p in ipairs((obj and obj.powers) or {}) do
    if p.name == name then
      return p
    end
  end
  return nil
end

local function barRows(obj, kind)
  local out = {}
  for _, r in ipairs((obj and obj.bars) or {}) do
    if not kind or r.kind == kind then
      out[#out + 1] = r
    end
  end
  return out
end

local steps = {
  { "TacticalHUD initialized for Empire UI checks", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      bar.update(0)
      return ui.screen("tacticalhud") ~= nil
    end, 12 },

  { "E2: egg_land UnpackReplaceSelf power stays clickable (running == false, usable == true) while approaching first unpack spot", function()
      local egg = unit("egg_land")
      if not egg or game.frame() < 10 then
        return false
      end
      local p = findPower(egg, "RA3_SpecialPower_UnpackReplaceSelf")
      memo.log = string.format("egg=%d usable=%s running=%s ready=%s",
        egg.id, tostring(p and p.usable), tostring(p and p.running), tostring(p and p.ready))
      if p and p.usable == true and p.running == false and (p.ready or 0) >= 1 then
        scenario.log("E2-ui: " .. memo.log)
        return true
      end
      return false
    end, 16 },

  { "E18 & E19: JapanConstructionYard producing Nanocore shows MAIN_STRUCTURE bar and marks sibling MAIN_STRUCTURE busy", function()
      local jcy = unit("jcy")
      if not jcy then
        return false
      end
      local q = game.queue(jcy.id) or {}
      if not (q[1] and q[1].progress and q[1].progress >= 0.05) then
        memo.log = "waiting for egg progress >= 5%"
        return false
      end
      local findCmd = function(objId, name)
        for _, c in ipairs(game.commands(objId) or {}) do
          if c.name == name then
            return c
          end
        end
        return nil
      end
      local pRows = barRows(jcy, "production")
      local ppCmd = findCmd(jcy.id, "JapanPowerPlantEgg")
      local barCmd = findCmd(jcy.id, "JapanBarracksEgg")
      local wallCmd = findCmd(jcy.id, "JapanWallPiece")
      memo.log = string.format("qQueue=%s mainBar=%.2f otherBar=%.2f barAvail=%s(%s) wallAvail=%s",
        tostring(q[1].queue),
        pRows[1] and pRows[1].ratio or -1,
        pRows[2] and pRows[2].ratio or -1,
        tostring(barCmd and barCmd.available), tostring(barCmd and barCmd.why),
        tostring(wallCmd and wallCmd.available))
      scenario.log("E18-E19-ui: " .. memo.log)
      return q[1].queue == "MAIN_STRUCTURE"
        and #pRows == 2 and pRows[1].queue == "MAIN_STRUCTURE" and pRows[1].ratio >= 0.05 and pRows[1].ratio < 1
        and pRows[2].queue == "OTHER_STRUCTURE" and pRows[2].ratio == 0
        and ppCmd ~= nil
        and barCmd ~= nil and barCmd.available == false and barCmd.why == "queue full"
        and wallCmd ~= nil and wallCmd.available == true
    end, 45 },

  { "E14: Shogun Battleship hull stayed facing 90 deg (north) while rear turret fired south", function()
      local shogun = unit("shogun")
      if not shogun or game.frame() < 155 then
        return false
      end
      local sinF = shogun.angle and math.sin(math.rad(shogun.angle)) or 0
      memo.log = string.format("angle=%.1f sin=%.3f", shogun.angle or -999, sinF)
      scenario.log("E14-facing: " .. memo.log)
      return sinF > 0.99
    end, 160 },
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
