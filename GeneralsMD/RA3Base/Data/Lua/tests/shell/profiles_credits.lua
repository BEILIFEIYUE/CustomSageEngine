-- tests/shell/profiles_credits.lua -- CustomSageEngine: end-to-end UI & screenshot test for:
--   1. OPTIONS > Credits (feg_m_mainMenu3D creditMC, Credits:RA3Credits surface scroll, CreditsTrack)
--   2. PROFILES > Manage Profiles (feg_m_profileManager: create, validate, switch, delete)
--   3. PROFILES > Statistics (feg_m_profileStats + careerStatsComponent: Overall & Online sub-tabs)
--   4. PROFILES > Video Archive (feg_m_filmArchiveTheatre: Soviet/Allies/Japan tabs, VP6 PLAY & PLAY ALL, ESC cancel)

local ui = require("ui")
require("main")
local shell = require("shell.shell")
local mainmenu = require("shell.mainmenu")
local profiles = require("shell.profiles")
local profilestats = require("shell.profilestats")
local filmarchive = require("shell.filmarchive")
local messagebox = require("shell.messagebox")

local passed, failed = 0, 0
local function expect(ok, text)
  if ok then
    passed = passed + 1
  else
    failed = failed + 1
  end
  print("profiles_credits: " .. (ok and "PASS " or "FAIL ") .. text)
  return ok
end

local function click(obj)
  if not obj or not obj.alive then
    return false
  end
  local x0, y0, x1, y1 = obj:bounds()
  if not x0 then
    return false
  end
  local x, y = (x0 + x1) / 2, (y0 + y1) / 2
  ui.input.move(x, y)
  local h = ui.hover()
  while h and h.id ~= obj.id do
    h = h.parent
  end
  if not h then
    return false
  end
  ui.input.click(x, y)
  return true
end

local function resetTestProfiles()
  game.addProfile("Player", true)
  game.setCurrentProfile("Player", true)
  for _, name in ipairs(game.profiles(true)) do
    if name:lower() ~= "player" then
      game.deleteProfile(name, true)
    end
  end
end

resetTestProfiles()

local memo = {}

local steps = {
  { "main menu shown with PROFILES (Manage, Stats, Video Archive) and OPTIONS > Credits enabled", 15000, function()
      local menu = mainmenu.menu()
      if shell.current() ~= "main" or shell.busy() or not menu then
        return false
      end
      local profItems = mainmenu.HEADINGS[4].items
      local optItems = mainmenu.HEADINGS[5].items
      return profItems[1].enabled and profItems[2].enabled and profItems[3].enabled and optItems[2].enabled
    end },

  { "click OPTIONS > Credits -> opens creditMC over 3D room, plays CreditsTrack, scrolls RA3Credits", 10000, function()
      local menu = mainmenu.menu()
      if not mainmenu.creditsOpen() then
        if not menu:isOpen(5) then
          if not memo.clickedOptions then
            memo.clickedOptions = click(menu:hitRegion(5))
          end
          return false
        end
        if not memo.clickedCredits and menu:item(5, 2).visible then
          memo.clickedCredits = click(menu:hitRegion(5, 2))
        end
        return false
      end
      local cr = game.credits()
      local mus = game.musicState()
      if not memo.initialCreditOffset and cr.active then
        memo.initialCreditOffset = cr.offset
        return false
      end
      local scrolled = cr.active and cr.lineCount > 500 and cr.offset > (memo.initialCreditOffset or 0) + 8
      if scrolled and not memo.snapCredits then
        memo.snapCredits = true
        game.scrollCredits(210)
        game.snapshot("credits_open")
        return false
      end
      return scrolled and mus.event == "CreditsTrack"
    end },

  { "press ESC in Credits -> closes creditMC, restores mainMenuUI and MenuTrack", 6000, function()
      if mainmenu.creditsOpen() and not memo.escCredits then
        memo.escCredits = true
        ui.input.key("ESC", true)
        ui.input.key("ESC", false)
        return false
      end
      local screen = ui.screen("feg_m_mainmenu3d")
      local menuUI = screen and screen:child("mainMenuUI")
      return not mainmenu.creditsOpen() and not game.credits().active
             and menuUI ~= nil and menuUI.visible
             and game.musicState().event == "MenuTrack"
    end },

  { "click PROFILES > Manage Profiles -> opens feg_m_profilemanager with Player active", 10000, function()
      if shell.current() == "main" and not shell.busy() then
        local menu = mainmenu.menu()
        if not menu:isOpen(4) then
          if not memo.clickedProfiles1 then
            memo.clickedProfiles1 = click(menu:hitRegion(4))
          end
          return false
        end
        if not memo.clickedManage and menu:item(4, 1).visible then
          memo.clickedManage = click(menu:hitRegion(4, 1))
        end
        return false
      end
      local st = profiles.state()
      local u = profiles.ui()
      return shell.current() == "profiles" and not shell.busy()
             and st ~= nil and st.current == "Player"
             and u ~= nil and not u.delete.enabled and not u.accept.enabled
    end },

  { "click NEW, reject invalid & duplicate profile names via messagebox, then create Commander", 12000, function()
      local st = profiles.state()
      local u = profiles.ui()
      if not st or not u then
        return false
      end
      if not memo.openedNew then
        memo.openedNew = click(u.new.content)
        return false
      end
      if not memo.snapEmptyNew then
        memo.snapEmptyNew = true
        local tfMC = u.field and u.field.content and u.field.content:child("TextFieldMC")
        local mid = tfMC and tfMC:child("BGImgMiddle")
        local dataTF = tfMC and tfMC:child("dataTF")
        expect(mid ~= nil and math.abs(mid.x - 9.5) < 0.01 and dataTF ~= nil and dataTF.fontHeight == 16,
               "New Profile textinput BGImgMiddle seamlessly abuts BGImgLeft at x=9.5 with size-16 font")
        game.snapshot("profile_new_empty")
        return false
      end
      if not memo.testedInvalid then
        memo.testedInvalid = true
        profiles.confirmNew("Bad/Name")
        return false
      end
      if not memo.closedInvalid then
        if not messagebox.isOpen() then
          return false
        end
        memo.closedInvalid = click(messagebox.buttons()[1].content)
        return false
      end
      if not memo.testedDup then
        memo.testedDup = true
        profiles.confirmNew("player")
        return false
      end
      if not memo.closedDup then
        if not messagebox.isOpen() then
          return false
        end
        memo.closedDup = click(messagebox.buttons()[1].content)
        return false
      end
      if not memo.typedCommander then
        memo.typedCommander = true
        u.field:setText("")
        u.field:focus(true)
        for i = 1, #"Commander" do
          local ch = ("Commander"):sub(i, i)
          ui.input.key(ch:upper(), true, false, ch == ch:upper(), false)
          ui.input.key(ch:upper(), false, false, false, false)
        end
        game.snapshot("profile_new")
        return false
      end
      if st.creating and not memo.confirmedCommander then
        if profiles.state().input ~= "Commander" then
          return false
        end
        memo.confirmedCommander = click(u.newConfirm.content)
        return false
      end
      local after = profiles.state()
      if after and not after.creating and after.current == "Commander" and not memo.snapProfileMgr then
        memo.snapProfileMgr = true
        profiles.select("Player")
        game.snapshot("profile_manager")
        return false
      end
      local u2 = profiles.ui()
      return after and not after.creating and after.current == "Commander"
             and after.selectedName == "Player" and u2.delete.enabled and u2.accept.enabled
    end },

  { "create TempDel, delete TempDel via confirmation dialog, keep Commander active and return to Main Menu", 12000, function()
      if memo.backFromProfiles then
        return shell.current() == "main" and not shell.busy()
      end
      if not memo.addedTemp then
        memo.addedTemp = true
        game.addProfile("TempDel", true)
        game.setCurrentProfile("Commander", true)
        shell.start("profiles")
        return false
      end
      if shell.current() ~= "profiles" or shell.busy() then
        return false
      end
      local st = profiles.state()
      local u = profiles.ui()
      if not memo.selectedTemp then
        memo.selectedTemp = profiles.select("TempDel")
        return false
      end
      if not memo.clickedDelete then
        memo.clickedDelete = click(u.delete.content)
        return false
      end
      if not memo.confirmedDelete then
        if not messagebox.isOpen() then
          return false
        end
        memo.confirmedDelete = click(messagebox.buttons()[1].content)
        return false
      end
      if #st.names ~= 2 then
        return false
      end
      if not memo.backFromProfiles then
        memo.backFromProfiles = click(u.back.content)
        return false
      end
      return true
    end },

  { "record matches for Commander and open PROFILES > Statistics (Overall & Online tabs)", 15000, function()
      if memo.backFromStats then
        return shell.current() == "main" and not shell.busy()
      end
      if shell.current() ~= "main" and shell.current() ~= "stats" then
        return false
      end
      if shell.busy() then
        return false
      end
      if not memo.seededStats then
        memo.seededStats = true
        game.recordCareerMatch({
          bucket = "skirmish", side = "Soviet", won = true, seconds = 300,
          structuresBuilt = 6, structuresDestroyed = 8, unitsBuilt = 24, unitsLost = 4, unitsKilled = 30,
          resourcesGathered = 15000, resourcesSpent = 12000,
        }, true)
        game.recordCareerMatch({
          bucket = "unranked", side = "Allies", won = true, seconds = 420,
          structuresBuilt = 8, structuresDestroyed = 10, unitsBuilt = 32, unitsLost = 6, unitsKilled = 40,
          resourcesGathered = 21000, resourcesSpent = 18000,
        }, true)
        game.recordCareerMatch({
          bucket = "unranked", side = "Japan", won = false, seconds = 180,
          structuresBuilt = 4, structuresLost = 4, unitsBuilt = 12, unitsLost = 10, unitsKilled = 5,
          resourcesGathered = 6000, resourcesSpent = 6000,
        }, true)
        return false
      end
      if shell.current() == "main" then
        local menu = mainmenu.menu()
        if not menu:isOpen(4) then
          if not memo.clickedProfiles2 then
            memo.clickedProfiles2 = click(menu:hitRegion(4))
          end
          return false
        end
        if not memo.clickedStats and menu:item(4, 2).visible then
          memo.clickedStats = click(menu:hitRegion(4, 2))
        end
        return false
      end
      local st = profilestats.state()
      local u = profilestats.ui()
      if not st or not u then
        return false
      end
      if st.tab == "overall" and not memo.checkedOverall then
        local byKey = {}
        for _, r in ipairs(st.rows) do
          byKey[r.labelKey] = r
        end
        local mp = byKey["STAT:TOTAL_MATCHES_PLAYED"]
        local wl = byKey["STAT:WIN_LOSS_RATIO"]
        local avg = byKey["STAT:AVG_GAME_LENGTH"]
        expect(st.profile == "Commander" and #st.rows == 34
               and mp and mp.summary == "3" and mp.soviet == "1" and mp.allies == "1" and mp.japan == "1"
               and wl and wl.summary == "2.00"
               and avg and avg.summary == "00:05:00",
               "Overall career stats computed accurately (3 matches, W/L 2.00, avg 00:05:00)")
        local sbClip = u.lbOverall and u.lbOverall.scrollbar and u.lbOverall.scrollbar.clip
        expect(u.lbOverall and u.lbOverall.width == 955 and u.lbOverall.height == 396
               and sbClip and sbClip.x + u.lbOverall.scrollbar:width() <= u.lbOverall.clip.x + u.lbOverall.width + 0.5,
               "Overall stats list fits within 955x396 gold border with inset scrollbar")
        memo.checkedOverall = true
        game.snapshot("profile_stats_overall")
        return false
      end
      if not memo.clickedOnlineTab then
        memo.clickedOnlineTab = click(u.radOnline.content:child("hitRegion"))
        return false
      end
      if st.tab == "online" and st.onlineMode == "summary" and not memo.clickedUnranked then
        expect(#st.rows == 33 and st.rows[1].summary == "2", "Online Summary tab shows 2 online matches")
        memo.clickedUnranked = click(u.onlineRadios.unranked.content:child("hitRegion"))
        return false
      end
      if st.tab == "online" and st.onlineMode == "unranked" and not memo.snapOnline then
        memo.snapOnline = true
        expect(#st.rows == 37 and st.rows[3].labelKey == "STAT:LONGEST_WIN_STREAK" and st.rows[3].allies == "1",
               "Online Unranked sub-tab includes streak rows")
        game.snapshot("profile_stats_online")
        return false
      end
      if not memo.backFromStats then
        memo.backFromStats = click(u.back.content)
        return false
      end
      return true
    end },

  { "click PROFILES > Video Archive -> verify Soviet/Allies/Japan tabs, SFS00a->SFS00, PLAY & PLAY ALL & ESC", 20000, function()
      if memo.backFromArchive then
        return shell.current() == "main" and not shell.busy()
      end
      if shell.busy() then
        return false
      end
      if shell.current() == "main" then
        local menu = mainmenu.menu()
        if not menu:isOpen(4) then
          if not memo.clickedProfiles3 then
            memo.clickedProfiles3 = click(menu:hitRegion(4))
          end
          return false
        end
        if not memo.clickedArchive and menu:item(4, 3).visible then
          memo.clickedArchive = click(menu:hitRegion(4, 3))
        end
        return false
      end
      if shell.current() ~= "filmarchive" then
        return false
      end
      local st = filmarchive.state()
      local u = filmarchive.ui()
      if not st or not u then
        return false
      end
      if not memo.checkedSoviet then
        memo.checkedSoviet = true
        expect(st.faction == "Soviet" and #st.movies == 13
               and st.selectedMovie and st.selectedMovie.fileName == "SFS00a" and st.selectedMovie.file == "SFS00",
               "Soviet archive tab loaded 13 movies and resolved SFS00a -> SFS00")
        local sbClip = u.list and u.list.scrollbar and u.list.scrollbar.clip
        expect(u.list and sbClip and sbClip.x + u.list.scrollbar:width() <= u.list.clip.x + u.list.width + 0.5,
               "Film archive scrollbar sits inside lbMovieList right border without overlapping preview panel")
        game.snapshot("film_archive_soviet")
        return false
      end
      if not memo.clickedAlliesTab then
        memo.clickedAlliesTab = click(u.tabs.Allies.content:child("hitRegion"))
        return false
      end
      if st.faction == "Allies" and not memo.snapAllies then
        memo.snapAllies = true
        expect(#st.movies == 13 and st.selectedMovie and st.selectedMovie.file == "AFS01",
               "Allies archive tab loaded 13 movies (AFS01)")
        game.snapshot("film_archive_allies")
        return false
      end
      if not memo.clickedJapanTab then
        memo.clickedJapanTab = click(u.tabs.Japan.content:child("hitRegion"))
        return false
      end
      if st.faction == "Japan" and not memo.snapJapan then
        memo.snapJapan = true
        expect(#st.movies == 11 and st.selectedMovie and st.selectedMovie.file == "JFS01",
               "Empire archive tab loaded 11 movies (JFS01)")
        game.snapshot("film_archive_japan")
        return false
      end
      if not memo.clickedPlay then
        filmarchive.selectMovie(4) -- J03MM01 (live-action intermission, bright from frame 1)
        memo.clickedPlay = click(u.play.content)
        memo.playStartTime = ui.time()
        return false
      end
      if not memo.checkedPlaying then
        if ui.time() - (memo.playStartTime or 0) < 2600 then
          return false
        end
        memo.checkedPlaying = true
        local mv = game.movie()
        expect(st.playing and mv ~= nil and mv.name == "J03MM01" and ui.screen("feg_m_comlink") == nil,
               "Full-screen VP6 movie J03MM01 playing with comlink hidden")
        game.snapshot("film_archive_playing")
        return false
      end
      if st.playing and not memo.escPlay then
        if ui.time() - (memo.playStartTime or 0) < 2900 then
          return false
        end
        memo.escPlay = true
        ui.input.key("ESC", true)
        ui.input.key("ESC", false)
        return false
      end
      if not memo.clickedPlayAll then
        expect(not st.playing and ui.screen("feg_m_comlink") ~= nil and game.musicState().event == "MenuTrack",
               "ESC stops movie playback and restores Video Archive UI + MenuTrack")
        memo.clickedPlayAll = click(u.playAll.content)
        return false
      end
      if not memo.escPlayAll then
        expect(st.playing and st.playAllMode and st.queueLength == 11, "PLAY ALL queued all 11 Empire movies")
        memo.escPlayAll = true
        ui.input.key("ESC", true)
        ui.input.key("ESC", false)
        return false
      end
      if not memo.backFromArchive then
        memo.backFromArchive = click(u.back.content)
        return false
      end
      return true
    end },

  { "returned cleanly to 3D Main Menu", 10000, function()
      return shell.current() == "main" and not shell.busy() and ui.screen("feg_m_mainmenu3d") ~= nil
    end },
}

local current, waited = 1, 0
local timerId
timerId = ui.every(100, function()
  local st = steps[current]
  if not st then
    ui.cancel(timerId)
    resetTestProfiles()
    print(string.format("profiles_credits: %d passed, %d failed", passed, failed))
    local menu = mainmenu.menu()
    if not (menu and click(menu:hitRegion(6))) then
      ui.quit()
    end
    return
  end
  waited = waited + 100
  local ok, done = pcall(st[3])
  if not ok or done or waited > st[2] then
    expect(ok and done, st[1] .. (ok and "" or (": " .. tostring(done))))
    current, waited = current + 1, 0
  end
end)
