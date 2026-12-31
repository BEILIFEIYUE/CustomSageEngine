-- tests/shell/engagingload.lua -- CustomSageEngine: automated data, layout, progress-pip, live-load & screenshot verification
-- for feg_m_load + EngagingContent.xml & EngagingContentCommon.xml across:
--   1. Skirmish (DefaultEngagingContentSequence -> BetaEngagingContentGroupPC, 81 items)
--   2. Tutorial (T01..T06 -> EngagingContentGroupPCTips, 17 items + live tutorial map load)
--   3. Campaign Missions (S01..S09, A01..A09, J01..J09 -> mission RequiredContent + faction CampaignContentGroupPC)

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local engagingload = require("shell.engagingload")

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("engagingload_test: " .. (ok and "PASS " or "FAIL ") .. text)
  return ok
end

local function hasNoLeadingWhitespace(str)
  if type(str) ~= "string" or str == "" then
    return false
  end
  if str:match("^%s") then
    return false
  end
  if str:sub(1, 3) == "\227\128\128" then
    return false
  end
  return true
end

-- 1. Immediate C++ EngagingContent.xml & EngagingContentCommon.xml catalog assertions
do
  -- Skirmish map fallback -> DefaultEngagingContentSequence
  local sk = game.engagingContent("data\\maps\\official\\map_mp_4_feasel4\\map_mp_4_feasel4.map", true)
  expect(sk ~= nil and sk.sequence == "DefaultEngagingContentSequence" and sk.matchedByMap == false
         and sk.randomGroup == "BetaEngagingContentGroupPC" and #sk.items == 81,
         "Skirmish map resolves to DefaultEngagingContentSequence (BetaEngagingContentGroupPC, 81 items, got "
         .. tostring(sk and #sk.items) .. ")")
  if sk and #sk.items > 0 then
    local allValid = true
    for _, it in ipairs(sk.items) do
      if not (hasNoLeadingWhitespace(it.title) and hasNoLeadingWhitespace(it.description)
              and type(it.image) == "string" and it.image:find("LoadScreen_", 1, true) == 1) then
        allValid = false
        break
      end
    end
    expect(allValid, "All 81 Skirmish slides have trimmed localized ECS title/description and LoadScreen_* image")
  end

  -- Shuffle check on non-deterministic query
  local skRand1 = game.engagingContent("map_mp_2_feasel1.map", false)
  local skRand2 = game.engagingContent("map_mp_2_feasel1.map", false)
  local differs = false
  if skRand1 and skRand2 and #skRand1.items == #skRand2.items then
    for i = 1, #skRand1.items do
      if skRand1.items[i].id ~= skRand2.items[i].id then
        differs = true
        break
      end
    end
  end
  expect(differs, "RandomContent shuffles slide order across loads")

  -- Tutorial lessons T01..T06 -> EngagingContentGroupPCTips (17 items)
  local lessons = game.tutorials() or {}
  expect(#lessons == 6, "6 tutorial lessons present")
  local tutAllOk = (#lessons == 6)
  for i, l in ipairs(lessons) do
    local wantSeq = string.format("T0%d", i)
    local tc = game.engagingContent(l.map, true)
    if not (tc and tc.matchedByMap and tc.sequence == wantSeq and tc.randomGroup == "EngagingContentGroupPCTips"
            and #tc.items == 17) then
      tutAllOk = false
      print(string.format("engagingload_test: tutorial %d (%s) got seq=%s grp=%s n=%s",
            i, tostring(l.map), tostring(tc and tc.sequence), tostring(tc and tc.randomGroup),
            tostring(tc and #tc.items)))
    end
  end
  expect(tutAllOk, "All 6 Tutorial maps match T01..T06 -> EngagingContentGroupPCTips (17 tip items)")

  -- All 27 Campaign missions (S01..S09, A01..A09, J01..J09)
  local campaigns = game.campaigns() or {}
  local prefixOf = { Soviet = "S", Allies = "A", Japan = "J" }
  local groupOf = {
    Soviet = "SovietCampaignContentGroupPC",
    Allies = "AlliedCampaignContentGroupPC",
    Japan = "JapanCampaignContentGroupPC",
  }
  local campCount = 0
  local campAllOk = true
  for _, cf in ipairs(campaigns) do
    local pfx = prefixOf[cf.faction]
    local wantGrp = groupOf[cf.faction]
    for _, cm in ipairs(cf.missions or {}) do
      campCount = campCount + 1
      local wantSeq = string.format("%s0%d", pfx, cm.index)
      local cc = game.engagingContent(cm.mapName, true)
      if not (cc and cc.matchedByMap and cc.sequence == wantSeq and cc.randomGroup == wantGrp and #cc.items >= 31) then
        campAllOk = false
        print(string.format("engagingload_test: campaign %s #%d (%s) got seq=%s grp=%s n=%s",
              tostring(cf.faction), cm.index, tostring(cm.mapName), tostring(cc and cc.sequence),
              tostring(cc and cc.randomGroup), tostring(cc and #cc.items)))
      end
    end
  end
  expect(campCount == 27 and campAllOk, "All 27 Campaign missions match S01..S09 / A01..A09 / J01..J09 sequences")

  local s01 = game.engagingContent("camp_s01_leningradcanals_rao.map", false)
  local a01 = game.engagingContent("camp_a01_brightonbeach_smith.map", false)
  local j01 = game.engagingContent("camp_j01_russianvillage_white.map", false)
  local s09 = game.engagingContent("camp_s09_newyork_rao.map", true)
  expect(s01 and s01.requiredCount == 1 and s01.items[1].required and s01.items[1].image == "LoadScreen_Soviet_Oleg",
         "S01 RequiredContent puts LoadScreen_Soviet_Oleg first even when RandomContent is shuffled")
  expect(a01 and a01.requiredCount == 1 and a01.items[1].required and a01.items[1].image == "LoadScreen_Allied_Giles",
         "A01 RequiredContent puts LoadScreen_Allied_Giles first")
  expect(j01 and j01.requiredCount == 1 and j01.items[1].required and j01.items[1].image == "LoadScreen_Japan_Shinzo",
         "J01 RequiredContent puts LoadScreen_Japan_Shinzo first")
  expect(s09 and s09.requiredCount == 0 and s09.randomGroup == "SovietCampaignContentGroupPC" and #s09.items == 32,
         "S09 (no RequiredContent) uses SovietCampaignContentGroupPC (32 items)")
end

local memo = {}

local steps = {
  { "wait for initial Main Menu", 10000, function()
      return shell.current() == "main" and not shell.busy()
    end },

  { "Skirmish feg_m_load UI: 64 pips layout, progress 0/50/100/65%, slide rotation & snapshot", 10000, function()
      if not memo.startedSkirmishLoad then
        memo.startedSkirmishLoad = shell.start("engagingload", {
          simulated = true,
          holdAtEnd = true,
          deterministic = true,
          mapName = "map_mp_4_feasel4.map",
          initialProgress = 0,
        })
        memo.skTime = ui.time()
        return false
      end
      if shell.current() ~= "engagingload" then
        return false
      end
      if not memo.checkedSkirmishPips then
        memo.checkedSkirmishPips = true
        local st = engagingload.state()
        local u = engagingload.ui()
        local pips = engagingload.pips()
        expect(st and st.sequence == "DefaultEngagingContentSequence" and st.pipCount == 64 and st.litPips == 0,
               "feg_m_load creates 64 pips (0 lit at 0%)")
        local spacingOk = (#pips == 64)
        for i = 2, #pips do
          if math.abs((pips[i].x - pips[i - 1].x) - 10) > 0.05 or math.abs(pips[i].y - pips[1].y) > 0.05 then
            spacingOk = false
            break
          end
        end
        expect(spacingOk, "pips 1..64 spaced horizontally by 10px at equal y")
        expect(engagingload.setProgress(50) == 32, "50% lights 32 pips")
        expect(engagingload.setProgress(100) == 64, "100% lights all 64 pips")
        engagingload.setProgress(65)
        local firstId = st and st.slideId
        engagingload.nextSlide()
        local st2 = engagingload.state()
        expect(st2 and st2.slideIndex == 2 and st2.slideId ~= firstId,
               "nextSlide() rotates to slide 2 (" .. tostring(st2 and st2.image) .. ")")
        local lx0, ly0, lx1, ly1 = u.imageClip:localBounds()
        expect(lx0 ~= nil and math.abs((lx1 - lx0) - 750) < 2 and math.abs((ly1 - ly0) - 596) < 2,
               "EngagingContentImage local bounds are 750x596")
        expect(ui.screen("feg_m_comlink") == nil, "ComLink overlay hidden on feg_m_load")
        memo.skShotReadyAt = ui.time() + 250
        return false
      end
      if ui.time() < memo.skShotReadyAt then
        return false
      end
      if not memo.skShotTaken then
        memo.skShotTaken = true
        game.snapshot("loadscreen_skirmish")
        memo.skAfterShotAt = ui.time() + 150
        return false
      end
      return ui.time() >= memo.skAfterShotAt
    end },

  { "Tutorial feg_m_load UI: T01 EngagingContentGroupPCTips snapshot", 10000, function()
      if not memo.startedTutorialPreview then
        memo.startedTutorialPreview = shell.start("engagingload", {
          simulated = true,
          holdAtEnd = true,
          deterministic = true,
          mapName = "TUTORIAL_Controls_Smith.map",
          initialProgress = 45,
        })
        memo.tutShotAt = ui.time() + 250
        return false
      end
      if ui.time() < memo.tutShotAt then
        return false
      end
      if not memo.tutShotTaken then
        memo.tutShotTaken = true
        local st = engagingload.state()
        expect(st and st.sequence == "T01" and st.randomGroup == "EngagingContentGroupPCTips" and st.litPips == 28,
               "Tutorial T01 load screen displays EngagingContentGroupPCTips slide & 28/64 pips at 45%")
        game.snapshot("loadscreen_tutorial")
        memo.tutAfterShotAt = ui.time() + 150
        return false
      end
      return ui.time() >= memo.tutAfterShotAt
    end },

  { "Campaign feg_m_load UI: Soviet S01 (Oleg), Allies A01 (Giles), Empire J01 (Shinzo) snapshots", 12000, function()
      if not memo.campStage then
        memo.campStage = 1
        shell.start("engagingload", {
          simulated = true,
          holdAtEnd = true,
          mapName = "camp_s01_leningradcanals_rao.map",
          initialProgress = 55,
        })
        memo.campAt = ui.time() + 250
        return false
      end
      if ui.time() < memo.campAt then
        return false
      end
      if memo.campStage == 1 then
        local st = engagingload.state()
        expect(st and st.sequence == "S01" and st.image == "LoadScreen_Soviet_Oleg",
               "Soviet S01 load screen renders LoadScreen_Soviet_Oleg")
        game.snapshot("loadscreen_campaign_s01")
        memo.campStage = 1.5
        memo.campAt = ui.time() + 150
        return false
      elseif memo.campStage == 1.5 then
        memo.campStage = 2
        shell.start("engagingload", {
          simulated = true,
          holdAtEnd = true,
          mapName = "camp_a01_brightonbeach_smith.map",
          initialProgress = 75,
        })
        memo.campAt = ui.time() + 250
        return false
      elseif memo.campStage == 2 then
        local st = engagingload.state()
        expect(st and st.sequence == "A01" and st.image == "LoadScreen_Allied_Giles",
               "Allies A01 load screen renders LoadScreen_Allied_Giles")
        game.snapshot("loadscreen_campaign_a01")
        memo.campStage = 2.5
        memo.campAt = ui.time() + 150
        return false
      elseif memo.campStage == 2.5 then
        memo.campStage = 3
        shell.start("engagingload", {
          simulated = true,
          holdAtEnd = true,
          mapName = "camp_j01_russianvillage_white.map",
          initialProgress = 90,
        })
        memo.campAt = ui.time() + 250
        return false
      elseif memo.campStage == 3 then
        local st = engagingload.state()
        expect(st and st.sequence == "J01" and st.image == "LoadScreen_Japan_Shinzo",
               "Empire J01 load screen renders LoadScreen_Japan_Shinzo")
        game.snapshot("loadscreen_campaign_j01")
        memo.campStage = 3.5
        memo.campAt = ui.time() + 150
        return false
      else
        shell.start("main")
        return true
      end
    end },

  { "Live Tutorial lesson 1 load enters engagingload (T01) via main.lua and reaches in-game", 45000, function()
      if not memo.launchedLiveTut then
        if game.mode() ~= "shell" or shell.busy() then
          return false
        end
        local ok, why = game.startTutorial(1)
        expect(ok == true, "game.startTutorial(1) started (" .. tostring(why) .. ")")
        memo.launchedLiveTut = true
        return false
      end
      if game.mode() == "loading" and shell.current() == "engagingload" and not memo.sawLiveEngagingLoad then
        local st = engagingload.state()
        if st and st.sequence == "T01" then
          memo.sawLiveEngagingLoad = true
          expect(st.randomGroup == "EngagingContentGroupPCTips",
                 "Live Tutorial 1 load automatically opened feg_m_load with T01 sequence")
        end
      end
      if game.mode() == "game" and game.frame() >= 2 then
        expect(memo.sawLiveEngagingLoad == true, "Saw live feg_m_load screen during Tutorial 1 map load")
        game.exitGame()
        return true
      end
      return false
    end },

  { "returned cleanly to Commander Training screen after Tutorial exit", 15000, function()
      return game.mode() == "shell" and shell.current() == "tutorial" and not shell.busy()
    end },
}

local current, waited = 1, 0
local timerId
timerId = ui.every(50, function()
  local st = steps[current]
  if not st then
    ui.cancel(timerId)
    print(string.format("engagingload_test: %d passed, %d failed", passed, failed))
    ui.quit()
    return
  end
  waited = waited + 50
  local ok, done = pcall(st[3])
  if not ok or done or waited > st[2] then
    expect(ok and done, st[1] .. (ok and "" or (": " .. tostring(done))))
    current, waited = current + 1, 0
  end
end)
