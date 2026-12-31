-- tests/game/allies_playtest9.lua -- Allied Playtest-9 UI, cursor chain, AttackMove, PathMusic, square rangeBoxes & messageSurface test.
-- Driven by tools/ra3/scenarios/allies_playtest9_parity.txt in both d (new retail) and o (*_OLD=1) modes.

local ui = require("ui")
local aim = require("hud.aim")
local powers = require("hud.powers")
local selection = require("hud.selection")

local HEADLESS = game.launch and game.launch().headless
local memo = {}

local function swNew(name)
  return not game.ruleSwitch or game.ruleSwitch(name)
end

local function unit(name)
  local id = scenario.unit(name)
  return id and game.object(id)
end

local function powerEntry(name)
  for _, p in ipairs(powers.list()) do
    if p.name == name then
      return p
    end
  end
  return nil
end

local function isInvalidCursor(c)
  return c == "GenericInvalid" or c == "RA3_Invalid" or c == "RA3Invalid"
end

local steps = {
  { "TacticalHUD shown and messageSurface anchored at bottom-left", function()
      if not ui.screen("tacticalhud") then
        ui.show("tacticalhud", nil, require("hud.tactical"))
      end
      local mx, my, hidden = game.tacticalMessagePos()
      memo.log = string.format("messageSurface=(%s, %s, hidden=%s)", tostring(mx), tostring(my), tostring(hidden))
      scenario.log("allies_playtest9: " .. memo.log)
      return mx ~= nil and my ~= nil and not hidden and mx >= 0 and mx <= 80 and my >= 400
    end, 120 },

  { "PathMusic Allied SetPlayerAllied + Base decodes valid playable sample", function()
      local ok1 = game.musicEvent and game.musicEvent("SetPlayerAllied")
      local ok2 = game.music and game.music("Base")
      local ms = game.musicState and game.musicState()
      if not ms then
        memo.log = "no musicState"
        return false
      end
      memo.log = string.format("ok1=%s ok2=%s event=%s node=%d sample=%d",
        tostring(ok1), tostring(ok2), tostring(ms.event), ms.node or -1, ms.sample or -1)
      scenario.log("allies_playtest9 music: " .. memo.log)
      if swNew("CSE_RA3_PATHMUSIC_DECODE_OLD") then
        return ms.node >= 0 and ms.sample >= 0 and ms.sample < 732
      end
      return ok1 == true and ok2 == true
    end, 60 },

  { "ConstructionYard buildable range emits 20x20 square placement grid box", function()
      local cy = unit("cy1")
      if not cy or not game.rangeBoxes or not game.ghost then
        return false
      end
      game.ghost("AlliedPowerPlant", cy.x + 120, cy.y)
      local boxes = game.rangeBoxes()
      game.ghost()
      memo.log = "boxes=" .. tostring(#boxes)
      if swNew("CSE_RA3_BUILD_CLOUD_BOX_ADD_OLD") then
        local foundSquare = false
        local dims = {}
        for _, b in ipairs(boxes) do
          local w, h = b.ihi - b.ilo, b.jhi - b.jlo
          dims[#dims + 1] = string.format("%dx%d", w, h)
          if math.abs(w - h) <= 1 and w >= 20 then
            foundSquare = true
          end
        end
        scenario.log("allies_playtest9 rangeBoxes: count=" .. tostring(#boxes) .. " [" .. table.concat(dims, ",") .. "] foundSquare=" .. tostring(foundSquare))
        return #boxes >= 1 and foundSquare
      else
        return #boxes == 0
      end
    end, 40 },

  { "ChronoSwap ready on player power bar", function()
      local swap = powerEntry("RA3_SpecialPowerChronoSwapTeleport")
      memo.log = "swap=" .. tostring(swap and swap.ready)
      return swap ~= nil and (swap.ready or 0) >= 1
    end, 200 },

  { "ChronoSwap step 1 and step 2 cursors with 0 units selected", function()
      if not swNew("CSE_RA3_TACTICAL_CURSOR_CHAIN_OLD") then
        return true
      end
      if #game.selection() ~= 0 then
        memo.log = "waiting for 0 selection, have " .. tostring(#game.selection())
        return false
      end
      local cy = unit("cy1")
      local v1 = unit("cs1")
      local v2 = unit("cs2")
      if not cy or not v1 or not v2 then
        return false
      end
      powers.use(powerEntry("RA3_SpecialPowerChronoSwapTeleport"))
      local curGround1 = game.aimPointer()
      local curStruct1 = game.aimPointer(cy.id)
      local curVeh1 = game.aimPointer(v1.id)
      -- Pick step 1 on v1 -> advances to step 2 (ChronoSwapTeleport)
      aim.at(v1.x, v1.y, { x = v1.x, y = v1.y, object = v1.id })
      local curGround2 = game.aimPointer()
      local curStruct2 = game.aimPointer(cy.id)
      local curVeh2 = game.aimPointer(v2.id)
      aim.cancel()
      local curCleared = game.aimPointer()
      memo.log = string.format("s1(g=%s,st=%s,v=%s) s2(g=%s,st=%s,v=%s) clr=%s",
        tostring(curGround1), tostring(curStruct1), tostring(curVeh1),
        tostring(curGround2), tostring(curStruct2), tostring(curVeh2), tostring(curCleared))
      scenario.log("allies_playtest9 ChronoSwap: " .. memo.log)
      return isInvalidCursor(curGround1) and isInvalidCursor(curStruct1)
        and curVeh1 ~= nil and not isInvalidCursor(curVeh1) and curVeh1 ~= "Arrow"
        and isInvalidCursor(curGround2) and isInvalidCursor(curStruct2)
        and curVeh2 ~= nil and not isInvalidCursor(curVeh2) and curVeh2 ~= "Arrow"
        and curVeh1 ~= curVeh2 and curCleared == nil
    end, 160 },

  { "AttackMove mode: hotkey toggle, button highlight, ForceAttackMove, and execution", function()
      local gt = unit("am1")
      if not gt then
        return false
      end
      if not swNew("CSE_RA3_TACTICAL_CURSOR_CHAIN_OLD") then
        game.select({ gt.id })
        game.attackMove(gt.x + 260, gt.y)
        return true
      end
      local sel = game.selection()
      if #sel ~= 1 or sel[1] ~= gt.id then
        memo.log = "waiting for scenario select am1"
        return false
      end
      local btn = selection.commandButton("attackMoveButton")
      if not btn or selection.commandShown("attackMoveButton") == "Normal_disabled" then
        memo.log = "waiting for selection panel update: shown=" .. tostring(selection.commandShown("attackMoveButton"))
        return false
      end
      -- 1) AttackMove hotkey turns mode ON and highlights button
      selection.key("A", true, false, false, false, "AttackMove")
      selection.key("A", false, false, false, false, "AttackMove")
      selection.update(0)
      local cm1 = game.commandMode()
      local shownOn = selection.commandShown("attackMoveButton")
      if aim.what() ~= "attackMove" or not cm1.attackMove or shownOn ~= "Highlighted_up" then
        memo.log = string.format("on failed: aim=%s cm=%s shown=%s", tostring(aim.what()), tostring(cm1.attackMove), tostring(shownOn))
        return false
      end
      -- 2) Pressing AttackMove again toggles mode OFF
      selection.key("A", true, false, false, false, "AttackMove")
      selection.key("A", false, false, false, false, "AttackMove")
      selection.update(0)
      local cm2 = game.commandMode()
      local shownOff = selection.commandShown("attackMoveButton")
      if aim.what() ~= nil or cm2.attackMove or shownOff ~= "Normal_up" then
        memo.log = string.format("toggle off failed: aim=%s cm=%s shown=%s", tostring(aim.what()), tostring(cm2.attackMove), tostring(shownOff))
        return false
      end
      -- 3) ForceAttackMove (Ctrl+A) keeps forceAttack + attackMove ON even after Ctrl release, then executes
      selection.key("LCTRL", true, false, false, true, "ForceAttack")
      selection.key("A", true, false, false, true, "ForceAttackMove")
      selection.key("A", false, false, false, true, "ForceAttackMove")
      selection.key("LCTRL", false, false, false, false, "ForceAttack")
      local cm3 = game.commandMode()
      local famOk = (aim.what() == "attackMove" and cm3.attackMove == true and cm3.forceAttack == true)
      aim.at(gt.x + 260, gt.y, { x = gt.x + 260, y = gt.y })
      local cm4 = game.commandMode()
      memo.log = string.format("shownOn=%s shownOff=%s famOk=%s after=(am=%s,fa=%s)",
        tostring(shownOn), tostring(shownOff), tostring(famOk), tostring(cm4.attackMove), tostring(cm4.forceAttack))
      scenario.log("allies_playtest9 AttackMove: " .. memo.log)
      return famOk and not cm4.attackMove and not cm4.forceAttack
    end, 260 },
}

local current, since = 1, 0
local EVERY = 2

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
    scenario.expect(false, step[1] .. ": " .. tostring(done))
    current, since, memo.log = current + 1, 0, nil
  elseif done then
    scenario.expect(true, step[1])
    current, since, memo.log = current + 1, 0, nil
  elseif since > step[3] then
    scenario.expect(false, step[1] .. " (not after " .. step[3] .. " frames)" .. (memo.log and (": " .. memo.log) or ""))
    current, since, memo.log = current + 1, 0, nil
  end
end

local frames = {}
for t = 10, 560, EVERY do
  frames[t] = tick
end
return frames
