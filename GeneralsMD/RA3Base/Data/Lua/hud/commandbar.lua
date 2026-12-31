-- hud/commandbar.lua -- CustomSageEngine (R7.6): the build bar of the in-game interface, TacticalHUDMainCommandBar, which
-- hud/tactical.lua loads into upperSidebarLayer.upperSidebar.mainCommandBar.
--
-- The movies it is made of, and what their own scripts did (the engine does not run them; it is done here):
--   TacticalHUDMainCommandBar   seven tabs ("tabs": clips named 0..6, tab k shows page k) over seven page stages:
--                               0 sel (the selection), 1 mainStructure, 2 otherStructure, 3 infantry, 4 vehicles,
--                               5 aircraft, 6 navy. A tab's icon clips go to "_" .. its icon ("_Str", "_Inf", ...);
--                               the selected tab is at "_selected", a tab with nothing to build at "_disabled".
--   TacticalHUDBuildQueuePage   loaded into each build page: a "BuildQueuePage" for each producer (construction
--                               yard, factory) at "pagePos"; the producers' sub-tabs ("subTabs.buttons": "TabButton"s
--                               29 apart, each with its number), the selected one at "_selected", outlined.
--   TacticalHUDCommandListBox   loaded into a BuildQueuePage's "commandList": its "buttonStage" takes the buttons
--                               ("CommandListButtonStage"s, 3 to a row, 55 x 52 apart, 3 rows seen; the wheel
--                               scrolls the rest).
--   StandardCommandButton       loaded into each: "_disabled", "_up", "_over", "_down"; "image" ("disabledImage"
--                               when disabled) shows the button's picture (a RenderImage), "timerOverlay0/1" how far
--                               it is (frames 1..101), "numberText" how many are queued, READY or PAUSE;
--                               "RollOverTop" lights up under the mouse.
--
-- What the player does: a tab shows its page, a sub-tab its producer's buttons. A building's button starts it, goes on
-- with it when it is held (left), or holds it, then cancels it (right). A building built: its button, then the ground
-- puts it there (the right button or Esc: not now); until then it is drawn see-through under the mouse, red where it
-- cannot be put down (R7.8). (R10.12) Built, its button is outlined (selectedOverlay) and shows 1, the page's tab and the
-- yard's sub-tab flash (their flashClip); placed, it goes on Red Alert 3's grid (game.snap), the grid shown around it on
-- the ground (game.grid: green or red under it, grey where the player may build, dark red where not). A unit's button
-- queues one (right: holds the one being made, then
-- takes one off the queue). An upgrade's starts researching it (right: holds it, then cancels it). The game hears it
-- all as the player's commands (game.*).
--
-- bar.attach(stage, skin) when the bar is loaded; bar.update(ms) each frame; bar.key(name, down) (Esc); bar.detach();
-- (R11.3) bar.hotKey(slot, down, repeated) -> whether it took Red Alert 3's key (the pages, the buttons: F1 ..).
-- (R10.17) A production building selected shows its page and its sub-tab.
-- For scripts (and tests): bar.select(k), bar.selected(), bar.tab(k), bar.producers(k), bar.selectProducer(k, id),
-- bar.subTab(k, i) -> the sub-tab of the i-th producer, bar.current(k) -> the producer whose buttons the page shows,
-- bar.button(name) -> the button object of that unit or building on the page seen (its bounds: where to click),
-- bar.placing() -> { yard, name, ghost = { x, y, ok, grid } } while a building is being placed (R7.8: ghost, what is
-- drawn under the mouse: game.ghost; R10.12: x, y on the grid, grid what game.grid said of the cells around it).

local ui = require("ui")
local helpbox = require("hud.helpbox")   -- (E182 12-07, the interface package) the buttons' tooltips
local selectionMod = nil

local bar = {}

-- by tab number
local PAGES = {
  [0] = { name = "sel", icon = "Con" },
  { name = "mainStructure", icon = "Str", queue = "MAIN_STRUCTURE" },
  { name = "otherStructure", icon = "Def", queue = "OTHER_STRUCTURE" },
  { name = "infantry", icon = "Inf", queue = "INFANTRY" },
  { name = "vehicles", icon = "Veh", queue = "VEHICLE" },
  { name = "aircraft", icon = "Air", queue = "AIRCRAFT" },
  { name = "navy", icon = "Nav", queue = "WATERCRAFT" },
}
bar.PAGES = PAGES

local ICON_LABELS = { _Con = true, _Str = true, _Def = true, _Inf = true, _Veh = true, _Air = true, _Nav = true }
local COLUMNS, SLOT_WIDTH, SLOT_HEIGHT, VISIBLE_ROWS = 3, 55, 52, 4
local CHOSEN_COLUMNS, CHOSEN_SLOT_WIDTH, CHOSEN_SLOT_HEIGHT, CHOSEN_VISIBLE_ROWS = 4, 52, 52, 5
local SUBTAB_WIDTH, VISIBLE_SUBTABS = 29, 5
local PRODUCERS_EVERY = 250		-- ms between looks for the producers
-- what the button shows besides its picture: hidden until it is wanted
local EXTRAS = { "timerOverlay0", "timerOverlay1", "numberText", "healthBar", "infiltratedOverlay",
                 "amphibiousOverlay", "selectedOverlay" }

local s = nil	-- while the bar is there (bar.attach)

-- the child of a clip at a depth (the movies' unnamed clips)
local function atDepth(obj, depth)
  if not obj or not obj.alive then
    return nil
  end
  for _, c in ipairs(obj:children()) do
    if c.depth == depth then
      return c
    end
  end
  return nil
end

-- the icon clips in a tab go to its icon (what "_" + _parent.iconLabel did)
local function icons(clip, icon)
  local want = "_" .. icon
  for _, c in ipairs(clip:children()) do
    if c.kind == "movieclip" then
      local label = c.label
      if label and ICON_LABELS[label] and label ~= want then
        c:gotoAndStop(want)
      end
    end
  end
end

-- a clip to one of its states, once (the mouse's states are the player's: C++ shows them on enabled clips)
local function setState(clip, states, key, want, enabled)
  if states[key] ~= want then
    states[key] = want
    clip:gotoAndPlay(want)
    clip.enabled = enabled
  end
end

-- (R10.12) a tab's flashClip to "_on" (it pulses) or "_off", once; again when the tab's frame has made it anew (what the
-- original's SetTabFlashing did)
local function setFlashing(tab, store, key, on)
  local f = tab and tab.alive and tab:child("flashClip")
  if not f then
    store[key] = nil
    return
  end
  local st = store[key]
  if st and st.id == f.id and st.on == on then
    return
  end
  store[key] = { id = f.id, on = on }
  f:gotoAndPlay(on and "_on" or "_off")
end

-- (R10.12) what is built and waiting to be put down, by page: [k] = { [producer] = true, any = true } (the original
-- flashes the page's tab and the producer's sub-tab: SetBuildQueueTypeTabFlashing, the page's SetTabFlashing)
local function readyToPlace()
  local out = {}
  for k = 1, 6 do
    out[k] = {}
    if PAGES[k].queue == "MAIN_STRUCTURE" or PAGES[k].queue == "OTHER_STRUCTURE" then
      for _, id in ipairs(s.pages[k].producers) do
        local list = game.construction(id)
        for _, e in ipairs(type(list) == "table" and list or {}) do
          if e.ready and e.queue == PAGES[k].queue then
            out[k][id] = true
            out[k].any = true
          end
        end
      end
    end
  end
  return out
end

-- --- the tabs --------------------------------------------------------------------------------------

-- CustomSageEngine (E225 12-11, UI-1: the playtest 12-09 issue 7, Q7; UI6-12) the tabs' and the sub-tabs' boxes: the data's MouseOverHelp
-- (Data/UI/Mouse/Settings.xml: UIMouseTacticalSelectionRefinementTab, UIMouseTacticalBuildQueueTypeTab (by queue),
-- UIMouseTacticalBuildQueueTab (the sub-tabs, by queue); E2), a tab's hot key (UIMouseHUDElementHotKeyGate: the tabs' SideBar..Page,
-- E2; Q7 "(E)", E3); the box at the bar's tabHelpSite / the page's subTabHelpSite (top right, E2)
local TAB_HELP = {
  [0] = { "NAME:ContextualTab", "DESC:ContextualTab", "SideBarSelectionRefinementPage" },
  { "NAME:ProductionStructureTab", "DESC:ProductionStructureTab", "SideBarMainStructurePage" },
  { "NAME:SupportStructureTab", "DESC:SupportStructureTab", "SideBarOtherStructurePage" },
  { "NAME:InfantryTab", "DESC:InfantryTab", "SideBarInfantryPage" },
  { "NAME:VehicleTab", "DESC:VehicleTab", "SideBarVehiclePage" },
  { "NAME:AircraftTab", "DESC:AircraftTab", "SideBarAircraftPage" },
  { "NAME:NavyTab", "DESC:NavyTab", "SideBarWatercraftPage" },
}
local SUBTAB_HELP = {
  { "NAME:ProductionStructureSubTab", "DESC:ProductionStructureSubTab" },
  { "NAME:SupportStructureSubTab", "DESC:SupportStructureSubTab" },
  { "NAME:InfantrySubTab", "DESC:InfantrySubTab" },
  { "NAME:VehicleSubTab", "DESC:VehicleSubTab" },
  { "NAME:AircraftSubTab", "DESC:AircraftSubTab" },
  { "NAME:NavySubTab", "DESC:NavySubTab" },
}

local function tabHelp(k)
  local h = TAB_HELP[k]
  if not s or not h then
    return nil
  end
  local spec = helpbox.panelSpec(h[1], h[2], h[3])
  spec.anchor = helpbox.siteAnchor(s.root:child("tabHelpSite"))
  return spec
end

local function subTabHelp(page)
  local h
  for k = 1, 6 do
    if s and s.pages[k] == page then
      h = SUBTAB_HELP[k]
    end
  end
  if not h or not page.stage or not page.stage.alive then
    return nil
  end
  local spec = helpbox.panelSpec(h[1], h[2])
  spec.anchor = helpbox.siteAnchor(page.stage:child("subTabHelpSite"))
  return spec
end

local TAB_ELEMENTS = {
  [0] = "selectionrefinementtab",
  "mainstructurestab",
  "otherstructurestab",
  "infantrytab",
  "vehicletab",
  "aircrafttab",
  "watercrafttab",
}

local function tabDisabledByTutorial(k)
  local tut = require("hud.tutorial")
  return tut ~= nil and tut.isElementDisabled ~= nil and TAB_ELEMENTS[k] ~= nil and tut.isElementDisabled(TAB_ELEMENTS[k])
end

local function buildDisabledByTutorial(name)
  local tut = require("hud.tutorial")
  return tut ~= nil and tut.isBuildDisabled ~= nil and tut.isBuildDisabled(name)
end

local function contextTabAlwaysOn()
  return not (game.ruleSwitch and not game.ruleSwitch("CSE_RA3_CONTEXT_TAB_ALWAYS_OLD"))
end

local function tabSelectable(k)
  if not s or not s.pages[k] or tabDisabledByTutorial(k) then
    return false
  end
  if k == 0 then
    -- CustomSageEngine (Soviet Playtest-20 S11: retail 0x00AF1860 / 0x00AE56B0 CommandBar::UpdateContextTab):
    -- Tab 0 (SelectionRefinementTab / Functional Tab) is NEVER disabled even when nothing is selected;
    -- it starts at "_selected" (showing an empty SelectionRefinementPage) and goes to "_up" (clickable)
    -- when the player switches to another build tab!
    if contextTabAlwaysOn() then
      return true
    end
    return s.chosen ~= nil and #s.chosen > 0
  end
  return #s.pages[k].producers > 0
end

local function updateTabOutline()
  if not s or not s.tabs or not s.tabs.alive or not contextTabAlwaysOn() then
    return
  end
  local outline = s.tabs:child("tabOutline")
  if outline and outline.alive and s.selected ~= nil and s.lastOutline ~= s.selected then
    s.lastOutline = s.selected
    outline:gotoAndPlay("_" .. tostring(s.selected))
  end
end

local function refreshTabs()
  for k = 0, 6 do
    local page = s.pages[k]
    local tab = page.tab
    if tab and tab.alive then
      local want
      if not tabSelectable(k) then
        want = "_disabled"
      elseif k == s.selected then
        want = "_selected"
      else
        want = "_up"
      end
      setState(tab, s.tabStates, k, want, want == "_up")
      icons(tab, PAGES[k].icon)
      setFlashing(tab, s.tabFlash, k, k ~= 0 and s.ready ~= nil and s.ready[k].any == true)
    end
  end
  updateTabOutline()
end

function bar.select(k)
  if not tabSelectable(k) then
    return false
  end
  local old = s.selected ~= nil and s.pages[s.selected] or nil
  if old and old.stage and old.stage.alive then
    old.stage.visible = false
  end
  s.selected = k
  local page = s.pages[k]
  if page.stage and page.stage.alive then
    page.stage.visible = true
  end
  refreshTabs()
  return true
end

local function reconcileSelectedTab()
  if s.selected ~= nil and tabSelectable(s.selected) then
    return
  end
  local old = s.selected ~= nil and s.pages[s.selected] or nil
  if old and old.stage and old.stage.alive then
    old.stage.visible = false
  end
  s.selected = nil
  if contextTabAlwaysOn() and tabSelectable(0) then
    bar.select(0)
    return
  end
  for k = 1, 6 do
    if tabSelectable(k) then
      bar.select(k)
      return
    end
  end
end

function bar.selected()
  return s and s.selected
end

function bar.tab(k)
  return s and s.pages[k] and s.pages[k].tab
end

-- --- a page's producers: their views and sub-tabs ---------------------------------------------------

local function pageOfQueue(queue)
  for k = 1, 6 do
    if PAGES[k].queue == queue then
      return k
    end
  end
  return nil
end

-- the build queues an object's command set makes things for (by its template); primary: the first of them (the page
-- its upgrades are on)
local function queuesOf(id, template)
  local q = s.queuesOf[template]
  if not q then
    q = {}
    for _, c in ipairs(game.commands(id)) do
      if c.queue and c.kind ~= "upgrade" then
        q[c.queue] = true
        s.primary[template] = s.primary[template] or c.queue
      end
    end
    -- CustomSageEngine (E262 12-14: the tester's report 1; the data, E2: the Soviet and the Japanese construction yards' and the Soviet crane's
    -- command sets begin with the wall piece, an OTHER_STRUCTURE, the Allied ones with the power plant) what builds main structures:
    -- theirs is its page (the original's yard selected shows the main structures: the user's issue 28 and the tester, E3). STAND-IN:
    -- a crane as a yard (the original's E0). game.barYardMain() false (CSE_RA3_BAR_FOLLOW_MAIN_OLD=1): its first command's queue, as
    -- before
    if q.MAIN_STRUCTURE and game.barYardMain and game.barYardMain() then
      s.primary[template] = "MAIN_STRUCTURE"
    end
    s.queuesOf[template] = q
  end
  return q
end

local function scroll(view, rows)
  local count = #view.slots
  local most = math.max(0, math.ceil(count / COLUMNS) - VISIBLE_ROWS)
  view.scroll = math.max(0, math.min(most, view.scroll + rows))
  local stage = view.list and view.list:child("buttonStage")
  if stage then
    stage.y = view.stageY - view.scroll * SLOT_HEIGHT
  end
  for i, slot in ipairs(view.slots) do
    local row = math.floor((i - 1) / COLUMNS)
    if slot.button.alive then
      slot.button.visible = row >= view.scroll and row < view.scroll + VISIBLE_ROWS
    end
  end
end

-- a producer's BuildQueuePage, its list box loaded
local function newView(page, id)
  local v = page.stage:attach("BuildQueuePage", "producer" .. id)
  if not v then
    return nil
  end
  local pos = page.stage:child("pagePos")
  v.x = pos and pos.x or 11
  v.y = pos and pos.y or 21
  local list = v:child("commandList")
  if list then
    list:loadMovie("tacticalhudcommandlistbox")
    s.skin(list)
  end
  local view = { page = v, list = list, slots = {}, producer = id, scroll = 0 }
  local stage = list and list:child("buttonStage")
  view.stageY = stage and stage.y or 8
  if list then
    list:on("wheel", function(_, notches)
      scroll(view, notches > 0 and -1 or 1)
    end)
  end
  return view
end

local function selectProducer(page, id)
  page.current = id
  for vid, view in pairs(page.views) do
    if view.page.alive then
      view.page.visible = vid == id
    end
  end
  page.subTabStates = {}
end

function bar.selectProducer(k, id)
  local page = s and s.pages[k]
  if not page or not page.views[id] then
    return false
  end
  selectProducer(page, id)
  return true
end

function bar.producers(k)
  local page = s and s.pages[k]
  return page and page.producers or {}
end

-- a page's sub-tab for its i-th producer (as bar.producers(k) has them), and the producer whose buttons it shows
function bar.subTab(k, i)
  local page = s and s.pages[k]
  local t = page and page.subTabs[i]
  return t and t.alive and t or nil
end

function bar.current(k)
  local page = s and s.pages[k]
  return page and page.current
end

-- the sub-tabs: one for each producer, its number in it
local function setSubTabs(page)
  for _, t in ipairs(page.subTabs) do
    if t.alive then
      t:remove()
    end
  end
  page.subTabs = {}
  page.subTabStates = {}
  page.subTabFlash = {}
  local row = page.stage:find("subTabs.buttons")
  if not row then
    return
  end
  for i, id in ipairs(page.producers) do
    local t = row:attach("TabButton", "tab" .. i)
    if t then
      t.x = (i - 1) * SUBTAB_WIDTH
      t.visible = i <= VISIBLE_SUBTABS
      page.subTabs[i] = t
      local field = atDepth(atDepth(t, 7), 1)
      if field and field.kind == "text" then
        field.text = tostring(i)
      end
      t:on("click", function()
        selectProducer(page, id)
      end)
      -- (E225 12-11, UI-1) its box (the selected one too: disabled, its enter and leave still)
      t.hoverDisabled = true
      t:on("enter", function()
        helpbox.enter(t, function()
          return subTabHelp(page)
        end)
      end)
      t:on("leave", function()
        helpbox.leave(t)
      end)
    end
  end
end

local function refreshSubTabs(page, k)
  local outline = page.stage:find("subTabs.tabOutline")
  local current = nil
  for i, t in ipairs(page.subTabs) do
    if t.alive then
      local selected = page.producers[i] == page.current
      if selected then
        current = i
      end
      setState(t, page.subTabStates, i, selected and "_selected" or "_up", not selected)
      icons(t, PAGES[k].icon)
      setFlashing(t, page.subTabFlash, i, s.ready ~= nil and s.ready[k][page.producers[i]] == true)
    end
  end
  if outline and page.outlined ~= current then
    page.outlined = current
    if not (current and outline:gotoAndStop("_" .. (current - 1))) then
      outline:gotoAndStop("_none")
    end
  end
end

local function setProducers(page, ids)
  local same = #ids == #page.producers
  for i = 1, #ids do
    same = same and ids[i] == page.producers[i]
  end
  if same then
    return
  end
  local wanted = {}
  for _, id in ipairs(ids) do
    wanted[id] = true
  end
  for id, view in pairs(page.views) do
    if not wanted[id] then
      if view.page.alive then
        view.page:remove()
      end
      page.views[id] = nil
    end
  end
  for _, id in ipairs(ids) do
    if not page.views[id] then
      page.views[id] = newView(page, id)
    end
  end
  page.producers = ids
  setSubTabs(page)
  selectProducer(page, wanted[page.current] and page.current or ids[1])
end

-- CustomSageEngine (E121 11-30, the interface package; r41_result_C-cont2 package D, R41C-3 / KQ-1: AA9A90 / AA3ED0 / 6D4C40 / 6D4C50, E1)
-- the sub-pages in the order the producers were registered: each page a counter, a producer numbered the first time it is seen
-- (being built or sold too: not shown then, as before; R41C-12) and keeping it; a construction yard and its MCV keep their
-- numbers (the original's ProductionUpdateInfo: a yard packed and unpacked comes back where it was; ours by the objects'
-- producer links: what RA3SpecialAbilityUpdate::replaceSelf makes names what it was); one gone or no longer the local player's
-- loses its number (taken back: a new one, the last: AA3ED0). STAND-IN: the yard / MCV link by the producer, for a yard and a
-- unit whose Unpack places one; a refinery not registered (as before: its ore collector from its own panel)
local function number(k, id)
  local order = s.order[k]
  local n = order.of[id]
  if not n then
    local carried = s.carry[id]
    -- (AA9A90, E1) what its ProductionUpdateInfo has, saved with it, first; the counter goes on after it
    n = game.tabPlace and game.tabPlace(id, k) or carried and carried[k]
    if not n then
      order.counter = order.counter + 1
      n = order.counter
    elseif n > order.counter then
      order.counter = n
    end
    if game.tabPlace then
      game.tabPlace(id, k, n)
    end
    order.of[id] = n
  end
  return n
end

-- (E121) a yard and its MCV: the numbers of what it was made from (the producer link) when that is one of them
local function carries(id, o)
  if s.carry[id] ~= nil or not o.producer or o.producer == 0 then
    return
  end
  local from = s.carry[o.producer]
  if not from then
    return
  end
  if s.yards[o.template] then
    s.carry[id] = from
  elseif not o.structure then
    s.carry[id] = false
    for _, a in ipairs(game.abilities(id)) do
      if a.kind == "Unpack" and a.place and s.yards[a.place] then
        s.carry[id] = from
      end
    end
  end
  if s.carry[id] then
    s.live[id] = true
  end
end

-- (E121) each frame: a yard or MCV with numbers gone, what was made from it (its producer link) takes them on at once (an MCV
-- may live less than PRODUCERS_EVERY when the game runs fast)
local function watchCarriers()
  if not s.live then
    return
  end
  local gone = nil
  for id in pairs(s.live) do
    if not game.object(id) then
      s.live[id] = nil
      gone = gone or {}
      gone[id] = true
    end
  end
  if gone then
    for _, id in ipairs(game.objects { owner = game.localPlayer() }) do
      local o = game.object(id)
      if o and o.producer and gone[o.producer] then
        carries(id, o)
      end
    end
  end
end

local function findProducers()
  s.order = s.order or {}
  s.carry = s.carry or {}
  s.yards = s.yards or {}
  s.live = s.live or {}
  local found, seen = {}, {}
  for k = 1, 6 do
    found[k], seen[k] = {}, {}
    s.order[k] = s.order[k] or { counter = 0, of = {} }
  end
  local me = game.localPlayer()
  -- (in the order they came: the first look numbers the ones there by their object numbers, not by the logic's list)
  local ids = game.objects { owner = me }
  table.sort(ids)
  for _, id in ipairs(ids) do
    local o = game.object(id)
    if o then
      carries(id, o)
    end
    -- (R10.11) not a refinery (KindOf REFINERY): its ore collector is made from its own panel (hud/selection.lua), as in
    -- the original, where the build bar has no page for it
    if o and o.structure and not o.refinery then
      local queues = queuesOf(id, o.template)
      if queues.MAIN_STRUCTURE then
        s.yards[o.template] = true
      end
      for queue in pairs(queues) do
        local k = pageOfQueue(queue)
        if k then
          local n = number(k, id)
          seen[k][id] = true
          if queues.MAIN_STRUCTURE then
            s.carry[id] = s.carry[id] or {}
            s.carry[id][k] = n
            s.live[id] = true
          end
          local gateUnpack = not game.ruleSwitch or game.ruleSwitch("CSE_RA3_UNPACK_PROD_GATE_OLD")
          if not o.underConstruction and not o.selling and not (gateUnpack and o.unpacking) then
            table.insert(found[k], id)
          end
        end
      end
    end
  end
  for k = 1, 6 do
    local of = s.order[k].of
    for id in pairs(of) do
      if not seen[k][id] then
        of[id] = nil
        local o = game.object(id)
        if o and o.owner ~= me then
          s.carry[id] = nil
        end
      end
    end
    table.sort(found[k], function(a, b)
      if of[a] ~= of[b] then
        return of[a] < of[b]
      end
      return a < b
    end)
    if s.pages[k].stage then
      setProducers(s.pages[k], found[k])
    end
  end
end

-- (R10.17, the user's issue 28) a production building selected (one of the player's, a page's producer): its page (its
-- first queue's, as for its upgrades) and its sub-tab, as in the original; once for each new selection (then the
-- player's own tab stays), the first producer of the selection
local function multiChosenOn()
  return game and game.uiSelCursorOverlay and game.uiSelCursorOverlay() == true
end

local function refinementFourColsOn()
  return game and game.ghostRallyRefinementGrid and game.ghostRallyRefinementGrid() == true
end

local function followSelection()
  local sel = game.selection()
  local key = table.concat(sel, ",")
  if key == s.selectionKey then
    return
  end
  s.selectionKey = key
  for _, id in ipairs(sel) do
    local o = game.object(id)
    if o and o.structure then
      local queues = queuesOf(id, o.template)
      local k = pageOfQueue(s.primary[o.template])
      if not (k and s.pages[k].views[id]) then
        -- a producer found since the last look (findProducers every PRODUCERS_EVERY)
        findProducers()
      end
      if not (k and s.pages[k].views[id]) then
        k = nil
        for queue in pairs(queues) do
          local q = pageOfQueue(queue)
          if q and s.pages[q].views[id] and (not k or q < k) then
            k = q
          end
        end
      end
      if k and s.pages[k].views[id] then
        bar.select(k)
        selectProducer(s.pages[k], id)
        return
      end
    end
  end
  if multiChosenOn() and #sel > 1 and s.chosen and #s.chosen > 0 then
    bar.select(0)
  end
end

-- --- the buttons -----------------------------------------------------------------------------------

local function rollover(slot, over)
  local top = slot.button.alive and slot.button:child("RollOverTop")
  if top and (not over or slot.button.enabled) then
    top:gotoAndPlay(over and "_show" or "_hide")
  end
end

-- CustomSageEngine (E182 12-07, the interface package no. 6: claude_docs/pkg_ui_1206.md, PT6-C1) a button's tooltip (hud/helpbox.lua): a
-- building's or a unit's (what it needs when the player has not got it, else its cost, red when the money is short, and its
-- time: the screenshots 03 / 04 / 05), an upgrade's (its button's texts, its cost and time); the box's top right at the list's
-- buttonHelpSite, level with the button's top (04 / 05)
local function help(slot)
  local cmd = slot.cmd
  if not cmd or not slot.button.alive then
    return nil
  end
  local spec
  if cmd.kind == "upgrade" then
    spec = helpbox.upgradeSpec(cmd)
  else
    spec = helpbox.objectSpec(cmd.name, { build = true, cost = cmd.cost, producer = slot.view and slot.view.producer })
  end
  if spec then
    local site = slot.view.list and slot.view.list.alive and slot.view.list:child("buttonHelpSite")
    local _, top = slot.button:bounds()
    spec.anchor = helpbox.siteAnchor(site, top)
    if not spec.anchor and top then
      -- (E193 12-07) no site found: the box's right at the list's left (04 / 05: the box's right is the build bar's left)
      local x0 = slot.view.list and slot.view.list.alive and slot.view.list:bounds()
      spec.anchor = x0 and { x = x0, y = top, corner = "topRight" } or nil
    end
  end
  return spec
end

-- (for tests) a button's tooltip as it would show now, by the unit's, building's or upgrade's name (nil: not on the page seen)
function bar.help(name)
  local page = s and s.pages[s.selected]
  local view = page and page.current and page.views[page.current]
  for _, slot in ipairs(view and view.slots or {}) do
    if slot.cmd and slot.cmd.name == name then
      return help(slot)
    end
  end
  return nil
end
local function setSlotCount(view, n)
  local stage = view.list and view.list:child("buttonStage")
  if not stage then
    return
  end
  local changed = #view.slots ~= n
  while #view.slots > n do
    local slot = table.remove(view.slots)
    if slot.button.alive then
      slot.button:remove()
    end
  end
  while #view.slots < n do
    local i = #view.slots
    local b = stage:attach("CommandListButtonStage", "slot" .. i)
    if not b or not b:loadMovie("standardcommandbutton") then
      break
    end
    b.x = (i % COLUMNS) * SLOT_WIDTH
    b.y = math.floor(i / COLUMNS) * SLOT_HEIGHT
    s.skin(b)
    for _, name in ipairs(EXTRAS) do
      local extra = b:child(name)
      if extra then
        extra.visible = false
      end
    end
    local slot = { button = b, index = i + 1, view = view, states = {} }
    b:on("click", function()
      bar.click(slot, false)
    end)
    -- (E225 12-11, UI-1: UI6-16, the playtest 12-09 issues 9 / 12) a grey button's box too (Q9, Q12): disabled, its enter and leave
    b.hoverDisabled = true
    -- (E227 12-11, UI-2: issue 13) its clicks while grey too (the original's StandardCommandButton sends OnClicked when disabled,
    -- E2): bar.click takes them only for what it is making (a building being built: right holds it, then cancels it)
    b.clickDisabled = true
    b:on("rightClick", function()
      bar.click(slot, true)
    end)
    b:on("enter", function()
      rollover(slot, true)
      helpbox.enter(b, function()   -- (E182 12-07)
        return help(slot)
      end)
    end)
    b:on("leave", function()
      rollover(slot, false)
      helpbox.leave(b)   -- (E182 12-07)
    end)
    view.slots[#view.slots + 1] = slot
  end
  if changed then
    scroll(view, 0)
  end
end

-- what a button shows: its picture, enabled or not, how far it is, how many, READY / PAUSE
local function showButton(slot, cmd, m)
  local b = slot.button
  if not b.alive then
    return
  end
  slot.cmd, slot.making = cmd, m
  local tutBlocked = buildDisabledByTutorial(cmd.name)
  local enabled = not tutBlocked and (cmd.available or m ~= nil)
  -- CustomSageEngine (E227 12-11, UI-2: the playtest 12-09 issue 13, Q13 / Q14 E3) a building being built: grey (its disabledImage) under
  -- its clock, as the original's (Q13: the part the clock has not reached grey; the yard's other buttons grey too); held, or built
  -- and waiting: as before (Q14: held, in colour). Grey, it still takes the clicks (clickDisabled); only when RA3Apt honours that
  -- (b.clickDisabled reads true; CSE_RA3_APT_CLICK_DISABLED_OLD=1: as before)
  if m and m.building and not m.ready and not m.held and b.clickDisabled then
    enabled = false
  end
  setState(b, slot.states, "state", enabled and "_up" or "_disabled", enabled)
  -- (R10.12) disabledImage is a RenderImageDisabled clip: the game draws its picture in grey (not faded any more)
  local pic = b:child(enabled and "image" or "disabledImage")
  if pic and cmd.image and pic.image ~= cmd.image then
    pic.image = cmd.image
  end
  -- the clock over it: what is still to do
  local timer = m ~= nil and not m.ready
  for _, name in ipairs({ "timerOverlay0", "timerOverlay1" }) do
    local t = b:child(name)
    if t then
      t.visible = timer
      if timer then
        local f = math.floor((m.progress or 0) * 100 + 0.5) + 1
        if t.frame ~= f then
          t:gotoAndStop(f)
        end
      end
    end
  end
  -- (R10.12) built and waiting to be put down: outlined (its selectedOverlay: white, the button blue), with how many,
  -- as the original's
  local selected = m ~= nil and m.ready == true
  local overlay = b:child("selectedOverlay")
  if overlay and (slot.selected ~= selected or slot.overlay ~= overlay.id) then
    slot.selected, slot.overlay = selected, overlay.id
    overlay.visible = selected
    if selected then
      overlay:gotoAndPlay("_show")
    end
  end
  local text = nil
  if m then
    if m.ready then
      text = tostring(m.count or 1)
    elseif not m.upgrade then
      -- (E227 12-11, UI-2: issues 13 / 14, Q13 / Q14 E3) how many: a building being built or held too ("1"); held, no PAUSE
      text = tostring(m.count or 1)
    end
  end
  local number = b:child("numberText")
  if number then
    number.visible = text ~= nil
    local field = text and atDepth(number, 1)
    if field and field.text ~= text then
      field.text = text
    end
  end
end

-- what a producer is making: [name] = { count, progress, held, ready, building, first }
local function making(id)
  local out = {}
  local holdByType = game.holdByType and game.holdByType()   -- (E227 12-11, UI-2: issue 44)
  for _, e in ipairs(game.construction(id)) do
    if e.name then
      out[e.name] = { count = 1, progress = e.progress, held = e.held, ready = e.ready, building = true }
    end
  end
  local eggUiOn = not game.ruleSwitch or game.ruleSwitch("CSE_RA3_EGG_QUEUE_UI_OLD")
  for i, e in ipairs(game.queue(id)) do
    local m = out[e.name]
    if not m then
      local isStructQueue = eggUiOn and (e.queue == "MAIN_STRUCTURE" or e.queue == "OTHER_STRUCTURE")
      m = { count = 0, progress = 0, held = false, upgrade = e.kind == "upgrade", building = isStructQueue }
      out[e.name] = m
    end
    m.count = m.count + 1
    -- (rules 4, E90 11-29, R42C-9b) any of them on hold (game.holdByType: a button holds and goes on by its type)
    if e.held then
      m.anyHeld = true
    end
    if i == 1 then
      m.progress, m.held, m.first = e.progress, e.held, true
    end
    -- CustomSageEngine (E227 12-11, UI-2: the playtest 12-09 issue 44) rules 4 (game.holdByType: ProductionUpdate makes the first entry not
    -- on hold, 6F4BA0, E2): a type's clock is its first entry not on hold (another type held ahead of it: its own, not the head's)
    if holdByType and not e.held and not m.going then
      m.going = true
      m.progress = e.progress
    end
  end
  return out
end

-- CustomSageEngine (E227 12-11, UI-2: the playtest 12-09 issue 8, Q8 / Q8(2) E3) the selection's page (tab 0, the movie
-- TacticalHUDSelectionRefinementPage: its commandList a TacticalHUDCommandListBox, 52 wide, as its OnContentLoaded sets it, E2):
-- one object of the local player's selected alone: a StandardCommandButton with its picture (its template's ButtonImage) and its
-- health bar (SetHealthBarValue: frame health * 100 + 1, E2); Q8: the construction yard alone, its picture and a full bar. Several
-- selected (or none): as before (the tab disabled, nothing listed; the original's list then E0: the coordinator's 12-11 (2),
-- DEFERRED E227-SEL-PAGE). STAND-IN: a click on the button does nothing; no help box; the page not chosen by itself
local function chosenNow()
  local me = game.localPlayer()
  local sel = game.selection()
  if not multiChosenOn() then
    local o = #sel == 1 and game.object(sel[1]) or nil
    if o and o.owner == me then
      return { sel[1] }
    end
    return {}
  end
  -- Retail RA3 1.12 IDA:
  -- - 0x00AC8A90 builds distinct (ThingTemplate*, transformed) subgroups; 0x00ACDC70 / 0x00ACDB60 / 0x00ACDC00 checks
  --   `(v21 - v20) / 12 == 1` (single distinct unit subgroup selected).
  -- - When `#groups == 1`: calls 0x00ACCC40 -> 0x00ACCB10 -> 0x00ACA3F0 -> 0x00B1E840 -> 0x00B1E680, creating one
  --   StandardCommandButton per individual selected Object* with its individual health bar (0x0052EE40 -> 0x00ADECD0 /
  --   0x00ADECB0), transformed portrait if transformed (0x007E2F50), NO quantity badge (SetQuantityVisibility stays false),
  --   and NO subgroup selectedOverlay highlight.
  -- - When `#groups > 1`: calls 0x00ACCCA0 -> 0x00AC8AF0 -> 0x00B1E890, grouping by subgroup sorted by SubGroupPriority (+380)
  --   with quantity badges shown (0x00AE2B40 + 0x00AE1C30).
  local singleTypeExpandOn = not game.ruleSwitch or game.ruleSwitch("CSE_RA3_REFINEMENT_SINGLE_TYPE_EXPAND_OLD")
  local groups, byKey, owned = {}, {}, {}
  for idx, id in ipairs(sel) do
    local o = game.object(id)
    if o and o.owner == me and o.template then
      owned[#owned + 1] = { id = id, obj = o }
      local key = singleTypeExpandOn and (o.template .. (o.transformed and "\0T" or "\0N")) or o.template
      local g = byKey[key]
      if not g then
        local t = game.template(o.template)
        g = {
          id = id,
          template = o.template,
          image = o.image,
          ids = {},
          health = 0,
          maxHealth = 0,
          priority = t and t.subGroupPriority or 500,
          at = idx,
        }
        byKey[key] = g
        groups[#groups + 1] = g
      end
      g.ids[#g.ids + 1] = id
      g.health = g.health + (o.health or 0)
      g.maxHealth = g.maxHealth + (o.maxHealth or 0)
    end
  end
  if singleTypeExpandOn and #groups == 1 then
    local units = {}
    for _, entry in ipairs(owned) do
      local o = entry.obj
      units[#units + 1] = {
        id = entry.id,
        template = o.template,
        image = o.image,
        ids = { entry.id },
        health = o.health or 0,
        maxHealth = o.maxHealth or 0,
        singleUnit = true,
      }
    end
    return units
  end
  if not game.ruleSwitch or game.ruleSwitch("CSE_RA3_SUBGROUP_SORT_HIGHLIGHT_OLD") then
    table.sort(groups, function(a, b)
      if a.priority ~= b.priority then
        return a.priority < b.priority
      end
      if a.template ~= b.template then
        return a.template < b.template
      end
      return a.at < b.at
    end)
  end
  return groups
end

local function chosenHelp(list, slot)
  if not (slot and slot.template and slot.button and slot.button.alive) then
    return nil
  end
  local spec = helpbox.objectSpec(slot.template)
  if spec then
    local site = list and list.alive and list:child("buttonHelpSite")
    local _, top = slot.button:bounds()
    spec.anchor = helpbox.siteAnchor(site, top)
    if not spec.anchor and top then
      local x0 = list and list.alive and list:bounds()
      spec.anchor = x0 and { x = x0, y = top, corner = "topRight" } or nil
    end
  end
  return spec
end

local function clickChosenSlot(slot, right)
  if not (slot and slot.ids and #slot.ids > 0) then
    return
  end
  if not right then
    game.select(slot.ids)
    return
  end
  local drop = {}
  for _, id in ipairs(slot.ids) do
    drop[id] = true
  end
  local keep = {}
  for _, id in ipairs(game.selection()) do
    if not drop[id] then
      keep[#keep + 1] = id
    end
  end
  game.select(keep)
end

local function scrollChosen(page, rows)
  local cols = refinementFourColsOn() and CHOSEN_COLUMNS or COLUMNS
  local slotH = refinementFourColsOn() and CHOSEN_SLOT_HEIGHT or SLOT_HEIGHT
  local visRows = refinementFourColsOn() and CHOSEN_VISIBLE_ROWS or VISIBLE_ROWS
  local slots = page.chosenSlots or {}
  local most = math.max(0, math.ceil(#slots / cols) - visRows)
  page.chosenScroll = math.max(0, math.min(most, (page.chosenScroll or 0) + rows))
  local stage = page.chosenList and page.chosenList:child("buttonStage")
  if stage then
    stage.y = (page.chosenStageY or 8) - page.chosenScroll * slotH
  end
  for i, slot in ipairs(slots) do
    local row = math.floor((i - 1) / cols)
    if slot.button.alive then
      slot.button.visible = row >= page.chosenScroll and row < page.chosenScroll + visRows
    end
  end
end

local function refreshChosen(page)
  local list = page.chosenList
  if not (list and list.alive) then
    list = page.stage:child("commandList")
    if not list or not list:loadMovie("tacticalhudcommandlistbox") then
      return
    end
    s.skin(list)
    local bstage = list:child("buttonStage")
    page.chosenList, page.chosenSlots, page.chosenScroll = list, {}, 0
    page.chosenStageY = bstage and bstage.y or 8
    list:on("wheel", function(_, notches)
      scrollChosen(page, notches > 0 and -1 or 1)
    end)
  end
  local stage = list:child("buttonStage")
  if not stage then
    return
  end
  if not multiChosenOn() then
    local id = s.chosen and s.chosen[1]
    local slot = page.chosenSlots[1]
    if not id and slot then
      if slot.button.alive then
        slot.button:remove()
      end
      page.chosenSlots = {}
      return
    end
    if id and not (slot and slot.button.alive) then
      local b = stage:attach("CommandListButtonStage", "chosen0")
      if not b or not b:loadMovie("standardcommandbutton") then
        return
      end
      b.x, b.y = 0, 0
      s.skin(b)
      for _, name in ipairs(EXTRAS) do
        local extra = b:child(name)
        if extra then
          extra.visible = false
        end
      end
      slot = { button = b, states = {} }
      page.chosenSlots = { slot }
    end
    local o = id and game.object(id)
    if not o then
      return
    end
    local b = slot.button
    slot.id = id
    setState(b, slot.states, "state", "_up", true)
    s.images = s.images or {}
    local image = s.images[o.template]
    if image == nil then
      local t = game.template(o.template)
      image = t and t.image or false
      s.images[o.template] = image
    end
    local pic = b:child("image")
    if pic and image and pic.image ~= image then
      pic.image = image
    end
    local health = b:child("healthBar")
    if health then
      health.visible = true
      local pct = (o.maxHealth or 0) > 0 and o.health / o.maxHealth * 100 or 0
      local f = math.max(1, math.min(101, math.floor(pct + 0.5) + 1))
      if health.frame ~= f then
        health:gotoAndStop(f)
      end
    end
    return
  end

  local fourCols = refinementFourColsOn()
  local cols = fourCols and CHOSEN_COLUMNS or COLUMNS
  local slotW = fourCols and CHOSEN_SLOT_WIDTH or SLOT_WIDTH
  local slotH = fourCols and CHOSEN_SLOT_HEIGHT or SLOT_HEIGHT
  local groups = s.chosen or {}
  local totalCount = 0
  for _, g in ipairs(groups) do
    totalCount = totalCount + #g.ids
  end
  while #page.chosenSlots > #groups do
    local removed = table.remove(page.chosenSlots)
    if removed.button.alive then
      helpbox.leave(removed.button)
      removed.button:remove()
    end
  end
  while #page.chosenSlots < #groups do
    local i = #page.chosenSlots
    local b = stage:attach("CommandListButtonStage", "chosen" .. i)
    if not b or not b:loadMovie("standardcommandbutton") then
      break
    end
    b.x = (i % cols) * slotW
    b.y = math.floor(i / cols) * slotH
    s.skin(b)
    for _, name in ipairs(EXTRAS) do
      local extra = b:child(name)
      if extra then
        extra.visible = false
      end
    end
    local slot = { button = b, states = {} }
    b:on("click", function()
      clickChosenSlot(slot, false)
    end)
    b:on("rightClick", function()
      clickChosenSlot(slot, true)
    end)
    b:on("enter", function()
      rollover(slot, true)
      helpbox.enter(b, function()
        return chosenHelp(list, slot)
      end)
    end)
    b:on("leave", function()
      rollover(slot, false)
      helpbox.leave(b)
    end)
    page.chosenSlots[#page.chosenSlots + 1] = slot
  end
  s.images = s.images or {}
  for i, g in ipairs(groups) do
    local slot = page.chosenSlots[i]
    if not (slot and slot.button.alive) then
      break
    end
    local b = slot.button
    b.x = ((i - 1) % cols) * slotW
    b.y = math.floor((i - 1) / cols) * slotH
    slot.id, slot.ids, slot.template = g.id, g.ids, g.template
    setState(b, slot.states, "state", "_up", true)
    local image = g.image
    if not image then
      image = s.images[g.template]
      if image == nil then
        local t = game.template(g.template)
        image = t and t.image or false
        s.images[g.template] = image
      end
    end
    local pic = b:child("image")
    if pic and image and pic.image ~= image then
      pic.image = image
    end
    local health = b:child("healthBar")
    if health then
      health.visible = true
      local pct = (g.maxHealth or 0) > 0 and g.health / g.maxHealth * 100 or 0
      local f = math.max(1, math.min(101, math.floor(pct + 0.5) + 1))
      if health.frame ~= f then
        health:gotoAndStop(f)
      end
    end
    local number = b:child("numberText")
    if number then
      local text = (not g.singleUnit and totalCount > 1) and tostring(#g.ids) or nil
      number.visible = text ~= nil
      local field = text and atDepth(number, 1)
      if field and field.text ~= text then
        field.text = text
      end
    end
    local subHighlightOn = not game.ruleSwitch or game.ruleSwitch("CSE_RA3_SUBGROUP_SORT_HIGHLIGHT_OLD")
    if subHighlightOn and not selectionMod then
      selectionMod = require("hud.selection")
    end
    local activeSub = subHighlightOn and selectionMod and selectionMod.activeSubgroup and selectionMod.activeSubgroup() or nil
    local highlighted = (not g.singleUnit) and subHighlightOn and (#groups > 1 or totalCount > 1) and ((activeSub and g.template == activeSub) or (not activeSub and i == 1))
    local overlay = b:child("selectedOverlay")
    if overlay and (slot.selected ~= highlighted or slot.overlay ~= overlay.id) then
      slot.selected, slot.overlay = highlighted, overlay.id
      overlay.visible = highlighted
      if highlighted then
        overlay:gotoAndPlay("_show")
      end
    end
  end
  scrollChosen(page, 0)
end

-- (E227 12-11, tests) the selection's page's buttons, first object IDs, and category counts
function bar.chosen()
  local page = s and s.pages[0]
  local out, ids, counts = {}, {}, {}
  for _, slot in ipairs(page and page.chosenSlots or {}) do
    out[#out + 1] = slot.button
    ids[#ids + 1] = slot.id
    counts[#counts + 1] = slot.ids and #slot.ids or (slot.id and 1 or 0)
  end
  return out, ids, counts
end

local function refreshPage()
  local k = s.selected
  local page = s.pages[k]
  if k == 0 and page and page.stage then   -- (E227 12-11, UI-2: issue 8) the selection's page
    refreshChosen(page)
    return
  end
  if k == 0 or not page or not page.stage then
    return
  end
  refreshSubTabs(page, k)
  local id = page.current
  local view = id and page.views[id]
  if not view then
    return
  end
  local cmds = {}
  local o = game.object(id)
  local upgradesHere = o and s.primary[o.template] == PAGES[k].queue
  for _, c in ipairs(game.commands(id)) do
    if (c.queue == PAGES[k].queue and c.kind ~= "upgrade") or (c.kind == "upgrade" and upgradesHere) then
      cmds[#cmds + 1] = c
    end
  end
  setSlotCount(view, #cmds)
  local busy = making(id)
  for i, slot in ipairs(view.slots) do
    if cmds[i] then
      showButton(slot, cmds[i], busy[cmds[i].name])
    end
  end
end

-- (E225 12-11, tests) a tab's box as it would show now; the first button on the page seen whose command pred(cmd) takes
function bar.tabHelp(k)
  return tabHelp(k)
end

function bar.findButton(pred)
  local page = s and s.pages[s.selected]
  local view = page and page.current and page.views[page.current]
  for _, slot in ipairs(view and view.slots or {}) do
    if slot.cmd and pred(slot.cmd) then
      return slot.button, slot.cmd
    end
  end
  return nil
end

-- the button of a unit or building on the page seen (nil if it is not there)
function bar.button(name)
  local page = s and s.pages[s.selected]
  local view = page and page.current and page.views[page.current]
  for _, slot in ipairs(view and view.slots or {}) do
    if slot.cmd and slot.cmd.name == name then
      return slot.button
    end
  end
  return nil
end

function bar.buttonByNormalized(normName)
  if not normName or normName == "" then
    return nil
  end
  local want = string.lower(normName)
  if want:sub(1, 4) == "ra3_" then
    want = want:sub(5)
  end
  return bar.findButton(function(cmd)
    local cn = string.lower(cmd.name or "")
    if cn:sub(1, 4) == "ra3_" then
      cn = cn:sub(5)
    end
    return cn == want
  end)
end

-- --- placing a building ----------------------------------------------------------------------------

function bar.placing()
  return s and s.placing
end

function bar.cancelPlacing()
  if s and s.placing then
    s.placing = nil
    ui.capture(nil)
  end
  game.ghost()
  if game.wallGhost then
    game.wallGhost()   -- (E229 12-11, UI-3: issue 49) the wall line's pieces with it
  end
  -- (rules 4, base package 1) the placement hints go with it
  if game.placementHints then
    game.placementHints()
  end
end

local function placingLost()
  if s then
    s.placing = nil
  end
  game.ghost()
  if game.wallGhost then
    game.wallGhost()   -- (E229 12-11, UI-3: issue 49) the wall line's pieces with it
  end
  if game.placementHints then
    game.placementHints()
  end
end

-- (R7.8) what is being placed, under the mouse: see-through, red where it cannot be put down (p.ghost: where, and
-- whether it can). (R10.12) On Red Alert 3's grid (game.snap: its footprint over whole cells), the grid shown around it
-- (game.grid: p.ghost.grid, how many cells, how many of them may not be built on)
-- CustomSageEngine (E121 11-30, BTN-1) whether what is being placed may go there, and putting it down: a yard's building (game.canPlace,
-- game.place), a unit's Unpack / AssembleStructure (game.canUnpack, game.power at the place with the angle: the original's 512)
local function canPut(p, x, y, a)
  if p.unit then
    return game.canUnpack(p.unit, p.name, x, y, a)
  end
  return game.canPlace(p.yard, p.name, x, y, a)
end

local function put(p, x, y, a)
  if p.unit then
    return game.power(p.unit, p.power, x, y, a)
  end
  return game.place(p.yard, p.name, x, y, a)
end
local function showGhost(p, x, y)
  local at = x and x >= 0 and game.pick(x, y) or {}
  if not at.x then
    game.ghost()
    p.ghost = nil
    return
  end
  p.mouse = { x = x, y = y }
  -- (IDA round 12: on the original's grid, turned to 45 + 90 n degrees)
  local gx, gy, ga = game.snap(p.name, at.x, at.y, p.angle)
  gx, gy, ga = gx or at.x, gy or at.y, ga or p.angle
  local ok = canPut(p, gx, gy, ga) == true
  game.ghost(p.name, gx, gy, ga, ok)
  p.ghost = { x = gx, y = gy, ok = ok, grid = game.grid(p.yard or p.unit, p.name, gx, gy, ga, ok) }
end

-- (rules 4, base package 1, BASE1-6; the original's B129E0) the building held down and dragged turns toward the mouse's ground
-- point (game.snapRotate: 45 + 90 n degrees, its place on the grid again, a hint within reach takes it), once the mouse has gone
-- DRAG_PIXELS from where it was pressed (STAND-IN: the original's own start of a drag not read); none when game.dragRotate() is
-- false (CSE_RA3_PLACE_DRAGROT_OLD=1)
local DRAG_PIXELS = 6

-- (rules 4, terrain package, BASE1-6: the user's decision of 11-27 23:51; IDA round 40 R40D-14, E2: B129E0 has no distance
-- gate) whether a move of dx, dy pixels from the press turns it (game.dragStarts: any move; CSE_RA3_DRAG_START_OLD=1:
-- DRAG_PIXELS or more, as before), and whether the release turns it once more before the command (the original's B0F0B0)
local function dragStarts(dx, dy)
  if game.dragStarts then
    return game.dragStarts(dx, dy)
  end
  return dx ^ 2 + dy ^ 2 >= DRAG_PIXELS ^ 2, false
end
local function dragTurn(p, x, y)
  local d = p.drag
  if not d.turning and not dragStarts(x - d.mx, y - d.my) then
    return
  end
  local at = game.pick(x, y)
  if not at.x then
    return
  end
  local gx, gy, ga = game.snapRotate(p.name, d.x, d.y, at.x, at.y)
  if not gx then
    return
  end
  d.turning = true
  d.x, d.y, p.angle = gx, gy, ga
  local ok = canPut(p, gx, gy, ga) == true
  game.ghost(p.name, gx, gy, ga, ok)
  p.ghost = { x = gx, y = gy, ok = ok, grid = game.grid(p.yard or p.unit, p.name, gx, gy, ga, ok) }
end

-- CustomSageEngine (E229 12-11, UI-3: the playtest 12-09 issue 49; the user 12-11: "what is missing is drawing a line to put walls down") a
-- wall piece (game.template's wallLine): pressed, dragged, released: its pieces along the line drawn while it is dragged
-- (game.wallGhost: see-through, red where one would not stand), the line given to the yard at the release (game.placeWall: the
-- logic's placeLine, from the pressed point on the grid to the released point; a release where it was pressed: one piece). Not
-- turned by a drag. STAND-IN: the original's line (where it starts, how it snaps, corners, whether the button places at once, its
-- decal) E0: a recording
local function wallLine(p, x, y)
  local l = p.line
  local at = x and x >= 0 and game.pick(x, y) or {}
  if at.x then
    l.tx, l.ty = at.x, at.y
  end
  l.count, l.good = game.wallGhost(p.yard, p.name, l.x, l.y, l.tx, l.ty)
end

local function rmbScrollAllowed()
  return game and game.uiInputCamLetterbox and game.uiInputCamLetterbox() == true
end

local function rmbDragExceeded(rd, x, y)
  if not rd then
    return false
  end
  local tol = (game and game.dragTolerance and game.dragTolerance()) or 25
  local dx, dy = x - rd.x, y - rd.y
  return dx * dx + dy * dy > tol * tol
end

local function wallInput(p, event, x, y)
  if event == "move" then
    if p.rightDown and rmbDragExceeded(p.rightDown, x, y) then
      p.rightDown.dragged = true
    end
    if p.line then
      wallLine(p, x, y)
    else
      showGhost(p, x, y)
    end
    return false
  elseif event == "press" then
    if p.ghost and not p.line then
      p.line = { x = p.ghost.x, y = p.ghost.y, tx = p.ghost.x, ty = p.ghost.y }
      game.ghost()
      wallLine(p, x, y)
    end
    return true
  elseif event == "rightPress" then
    if rmbScrollAllowed() then
      p.rightDown = { x = x, y = y, dragged = false }
      return false
    end
    return true
  elseif event == "rightRelease" then
    if rmbScrollAllowed() then
      local rd = p.rightDown
      p.rightDown = nil
      if not rd or rd.dragged or rmbDragExceeded(rd, x, y) then
        return false
      end
    end
    bar.cancelPlacing()
    return true
  elseif event == "release" then
    local l = p.line
    if l then
      wallLine(p, x, y)
      bar.lastWall = { x = l.x, y = l.y, tx = l.tx, ty = l.ty, count = l.count, good = l.good }
      game.placeWall(p.yard, p.name, l.x, l.y, l.tx, l.ty)
      bar.cancelPlacing()
    end
    return true
  end
  return false
end

local function placingInput(event, x, y)
  local p = s and s.placing
  if not p then
    return false
  end
  if p.wall then
    return wallInput(p, event, x, y)   -- (E229 12-11, UI-3: issue 49) a wall's line
  end
  if event == "move" then
    if p.rightDown and rmbDragExceeded(p.rightDown, x, y) then
      p.rightDown.dragged = true
    end
    if p.drag then
      dragTurn(p, x, y)
    else
      showGhost(p, x, y)
    end
    return false
  elseif event == "press" and game.dragRotate and game.dragRotate() and p.ghost then
    p.drag = { x = p.ghost.x, y = p.ghost.y, mx = x, my = y }
    return true
  elseif event == "press" then
    return true
  elseif event == "rightPress" then
    if rmbScrollAllowed() then
      p.rightDown = { x = x, y = y, dragged = false }
      return false
    end
    return true
  elseif event == "rightRelease" then
    if rmbScrollAllowed() then
      local rd = p.rightDown
      p.rightDown = nil
      if not rd or rd.dragged or rmbDragExceeded(rd, x, y) then
        return false
      end
    end
    bar.cancelPlacing()
    return true
  elseif event == "release" then
    local d = p.drag
    -- (BASE1-6, R40D-14) the original turns it once more at the release (B0F0B0), then gives the command
    local _, again = dragStarts(0, 0)
    if d and d.turning and again then
      dragTurn(p, x, y)
    end
    p.drag = nil
    if d and d.turning then
      local ok, why = canPut(p, d.x, d.y, p.angle)
      if ok then
        put(p, d.x, d.y, p.angle)
        bar.cancelPlacing()
      else
        p.refused = why
      end
      return true
    end
    local at = game.pick(x, y)
    if at.x then
      local gx, gy, ga = game.snap(p.name, at.x, at.y, p.angle)
      gx, gy, ga = gx or at.x, gy or at.y, ga or p.angle
      local ok, why = canPut(p, gx, gy, ga)
      if ok then
        put(p, gx, gy, ga)
        bar.cancelPlacing()
      else
        p.refused = why
      end
    end
    return true
  end
  return false
end

function bar.place(yard, name)
  bar.cancelPlacing()
  -- (R10.12) turned as it stands when it is put down (PlacementViewAngle: along the grid)
  local t = game.template(name)
  s.placing = { yard = yard, name = name, angle = t and t.placementAngle or 0 }
  -- (E229 12-11, UI-3: issue 49) a wall piece: drawn as a line (wallInput; game.template's wallLine, false under CSE_RA3_WALL_DRAG_OLD=1)
  s.placing.wall = t and t.wallLine or nil
  -- (rules 4, base package 1 / M-43; the original's AA31C0) while placing, the placement hints (the ore mines' refinery
  -- spots, see-through, facing the mine); game.snap snaps a refinery to one within its SnappingDistance (none under
  -- CSE_RA3_ASSIST_PLACE_OLD=1)
  if game.placementHints then
    game.placementHints(name)
  end
  ui.capture(placingInput, placingLost)
  if ui.hover() == nil then
    showGhost(s.placing, ui.mouse())
  end
end

-- CustomSageEngine (E121 11-30, the interface package BTN-1; r43_result_A-cont 8-1, R43A-12: AD7020 / AD7130 -> the placing handler
-- B14760 / B147C0, the assisted placement's; E1) a unit's Unpack / AssembleStructure ability places its building as a yard's
-- building is placed (the ghost, the grid, game.snap's 30 grid and 45 + 90 n degrees, a drag turning it): whether it may stand
-- there by game.canUnpack (the unit the builder; where its player does not see, all but the shroud fine), put down:
-- game.power(unit, power, x, y, degrees) (refused there: nothing sent, the ghost red). The angle it starts at: the building's
-- PlacementViewAngle (STAND-IN: the original's start E0). False when the bar is not there
function bar.placeFrom(unit, name, power)
  if not s then
    return false
  end
  bar.cancelPlacing()
  local t = game.template(name)
  s.placing = { unit = unit, power = power, name = name, angle = t and t.placementAngle or 0 }
  if game.placementHints then
    game.placementHints(name)
  end
  ui.capture(placingInput, placingLost)
  if ui.hover() == nil then
    showGhost(s.placing, ui.mouse())
  end
  return true
end

-- (E121 11-30) for scripts (tests): what is being placed put down at the map's x, y as a click there would (snapped, checked)
-- -> whether it was, why not, where and how turned
function bar.putDownAt(x, y)
  local p = s and s.placing
  if not p then
    return false, "nothing being placed"
  end
  local gx, gy, ga = game.snap(p.name, x, y, p.angle)
  gx, gy, ga = gx or x, gy or y, ga or p.angle
  local ok, why = canPut(p, gx, gy, ga)
  if ok then
    put(p, gx, gy, ga)
    bar.cancelPlacing()
    return true, nil, gx, gy, ga
  end
  p.refused = why
  return false, why, gx, gy, ga
end
-- --- clicks ----------------------------------------------------------------------------------------

function bar.click(slot, right)
  local cmd, m = slot.cmd, slot.making
  local page = s and s.pages[s.selected]
  local id = page and page.current
  if not cmd or not id or buildDisabledByTutorial(cmd.name) then
    return
  end
  -- (E227 12-11, UI-2: issue 13) a grey button's click (clickDisabled): only for what it is making (a building being built: held,
  -- cancelled); nothing else (the original's engine on a grey one's OnClicked: E0)
  if not slot.button.enabled and not m then
    if not right and (not game.ruleSwitch or game.ruleSwitch("CSE_RA3_STORE_FLASH_OLD")) then
      ui.sound("GuiFixedButtonClick")
    end
    return
  end
  if cmd.kind == "upgrade" then
    -- (rules 4, E90 11-29, R42C-9b; 6F49F0 / 6F4A60) an upgrade held by its entry wherever it is in the queue, not only as
    -- the first of the queue: right holds it, then cancels it; left goes on with it
    if game.holdByType and game.holdByType() then
      if right then
        if m and not m.anyHeld then
          game.hold(id, cmd.name, true)
        elseif m then
          game.cancelResearch(id, cmd.name)
        end
      elseif m and m.anyHeld then
        game.hold(id, cmd.name, false)
      elseif not m then
        game.research(id, cmd.name)
      end
      return
    end
    -- research: left starts it (or goes on with it), right holds it, then cancels it
    if right then
      if m and m.first and not m.held then
        game.hold(id, cmd.name, true)
      elseif m then
        game.cancelResearch(id, cmd.name)
      end
    elseif m and m.held then
      game.hold(id, cmd.name, false)
    elseif not m then
      game.research(id, cmd.name)
    end
  elseif cmd.kind == "building" then
    if right then
      if m and not m.ready and not m.held then
        game.hold(id, cmd.name, true)
      elseif m then
        bar.cancelPlacing()
        game.cancelBuild(id, cmd.name)
      end
    elseif m and m.ready then
      bar.place(id, cmd.name)
    elseif m and m.held then
      game.hold(id, cmd.name, false)
    elseif not m then
      game.build(id, cmd.name)
      -- CustomSageEngine (Allied Playtest-17 #1, CSE_RA3_INSTANT_BUILD_PLACE_OLD: 0x723F50 / 0x70F440, E1 + E2)
      -- BuildTime <= 0 buildings (WallPiece, Soviet structures) enter placement mode on 1 click.
      if game.ruleSwitch and game.ruleSwitch("CSE_RA3_INSTANT_BUILD_PLACE_OLD") then
        local t = game.template(cmd.name)
        if t and (t.buildTime or 1) <= 0 then
          bar.place(id, cmd.name)
          if s and s.placing then
            s.placing.pendingFrames = 3
          end
        end
      end
    end
  else
    -- Retail RA3 1.12 BuildButton::onLeftClick (0x00AB72A0 -> 0x00ABFCF0 -> 0x00ABBB10 -> 0x00AB75D0 -> 0x006DA800) &
    -- BuildButton::onRightClick (0x00AB7310 -> 0x00ABBA00 -> 0x00AB7570 -> 0x006DA780):
    -- Holding Shift queues up to QuantityModifier (5) units on Left-click (unless on hold, where 0x00ABBB10 unholds only,
    -- or KINDOF_STRUCTURE, where 0x00ABBB10 forces single count) and cancels up to 5 queued units on Right-click.
    local shiftFiveOn = not game.ruleSwitch or game.ruleSwitch("CSE_RA3_SHIFT_PRODUCE_FIVE_OLD")
    local shiftHeld = shiftFiveOn and ui.input and ui.input.shift == true
    local batchCount = shiftHeld and 5 or 1
    -- (rules 4, E90 11-29, R42C-9b; the original's 6DA800 / 6DA780 / 757C10) a unit by its type, the game deciding: right
    -- holds every one of them not done or, none left to hold, takes the last off; left sets those on hold going first (none
    -- queued then), else queues one (or 5 with Shift)
    if game.holdByType and game.holdByType() then
      if right and m then
        if shiftHeld then
          game.cancelProduce(id, cmd.name, batchCount)
        else
          game.hold(id, cmd.name, true)
        end
      elseif not right then
        game.produce(id, cmd.name, batchCount)
      end
      return
    end
    if right then
      if shiftHeld and m then
        game.cancelProduce(id, cmd.name, batchCount)
      elseif m and m.first and not m.held then
        game.hold(id, cmd.name, true)
      elseif m then
        game.cancelProduce(id, cmd.name, 1)
      end
    elseif m and m.first and m.held then
      game.hold(id, cmd.name, false)
    else
      game.produce(id, cmd.name, batchCount)
    end
  end
end

-- --- the bar ---------------------------------------------------------------------------------------

-- stage: TacticalHUDMainCommandBar loaded; skin(obj): the faction's frames for what is loaded into it
function bar.attach(stage, skin)
  bar.detach()
  s = { root = stage, skin = skin or function() end, tabs = stage:child("tabs"), selected = nil, tabStates = {},
        tabFlash = {}, pages = {}, since = PRODUCERS_EVERY, queuesOf = {}, primary = {} }
  for k = 0, 6 do
    local page = { stage = stage:child(PAGES[k].name), producers = {}, views = {}, subTabs = {}, subTabStates = {},
                   subTabFlash = {} }
    s.pages[k] = page
    if page.stage then
      local movie = k == 0 and "tacticalhudselectionrefinementpage" or "tacticalhudbuildqueuepage"
      if page.stage:loadMovie(movie) then
        s.skin(page.stage)
        for _, name in ipairs({ "subTabs.spinLeftButton", "subTabs.spinRightButton" }) do
          local spin = page.stage:find(name)
          if spin then
            spin:gotoAndStop("_disabled")
            spin.enabled = false
          end
        end
      else
        page.stage = nil
      end
      if page.stage then
        page.stage.visible = false
      end
    end
    page.tab = s.tabs and s.tabs:child(tostring(k))
    -- CustomSageEngine (E225 12-11, UI-1: issue 7, Q7) the tab's box (the selected or empty one too: disabled, its enter and leave still)
    if page.tab then
      local tab = page.tab
      tab.hoverDisabled = true
      tab:on("enter", function()
        helpbox.enter(tab, function()
          return tabHelp(k)
        end)
      end)
      tab:on("leave", function()
        helpbox.leave(tab)
      end)
    end
    if page.tab then
      page.tab:on("click", function()
        bar.select(k)
      end)
    end
  end
  if contextTabAlwaysOn() and tabSelectable(0) then
    bar.select(0)
  else
    refreshTabs()
  end
end

function bar.detach()
  bar.cancelPlacing()
  s = nil
end

function bar.update(ms)
  if not s then
    return
  end
  if not s.root.alive then
    bar.detach()
    return
  end
  if not game.inGame() then
    return
  end
  watchCarriers()   -- (E121 11-30, 8-4)
  s.since = s.since + (ms or 0)
  if s.since >= PRODUCERS_EVERY then
    s.since = 0
    findProducers()
  end
  s.chosen = chosenNow()   -- (E227 12-11, UI-2: issue 8; Playtest-19 #21: compute before followSelection)
  followSelection()
  s.ready = readyToPlace()
  reconcileSelectedTab()
  refreshTabs()
  refreshPage()
  -- placing: only while it is still built and waiting; (R10.12) the ghost and the grid again where the mouse was last
  -- (what is around it changes: what is built, what moves in the way)
  local p = s.placing
  if p then
    local ready = false
    if p.unit then
      -- (E121 11-30, BTN-1) a unit's building: while the unit is there and its ability ready
      for _, a in ipairs(game.abilities(p.unit)) do
        ready = ready or (a.power == p.power and (a.ready or 0) >= 1 and a.usable ~= false)
      end
    else
      for _, e in ipairs(game.construction(p.yard)) do
        ready = ready or (e.name == p.name and e.ready)
      end
    end
    if not ready then
      if p.pendingFrames and p.pendingFrames > 0 then
        p.pendingFrames = p.pendingFrames - 1
      else
        bar.cancelPlacing()
      end
    else
      p.pendingFrames = nil
      if p.mouse and not (p.drag and p.drag.turning) then	-- (BASE1-6: a turned one stays)
        showGhost(p, p.mouse.x, p.mouse.y)
      end
    end
  end
end

-- (R11.3) Red Alert 3's keys: a page's (E, R, T, Y, U, I: SideBarMainStructurePage ..) shows it, again the next
-- producer's buttons (its next sub-tab); SideBarButtonSlot<n> (F1 ..) is a left click on the n-th button seen on the
-- page (the rows scrolled by the wheel count from the first one seen)
local PAGE_SLOTS = { SideBarSelectionRefinementPage = 0, SideBarMainStructurePage = 1, SideBarOtherStructurePage = 2,
                     SideBarInfantryPage = 3, SideBarVehiclePage = 4, SideBarAircraftPage = 5,
                     SideBarWatercraftPage = 6 }

function bar.hotKey(slot, down, repeated)
  if not s or not slot then
    return false
  end
  local k = PAGE_SLOTS[slot]
  if k then
    local page = s.pages[k]
    if down and not repeated and page and page.stage and k == 0 and tabSelectable(0) then
      bar.select(0)   -- (E227 12-11, UI-2: issue 8; S11) the selection's page by its key (SelectionRefinementPageSlot, E2)
    elseif down and not repeated and page and page.stage and k ~= 0 and #page.producers > 0 then
      if s.selected == k and #page.producers > 1 then
        local at = 1
        for i, id in ipairs(page.producers) do
          if id == page.current then
            at = i
          end
        end
        bar.selectProducer(k, page.producers[at % #page.producers + 1])
      else
        bar.select(k)
      end
    end
    return true
  end
  local n = tonumber(slot:match("^SideBarButtonSlot(%d+)$"))
  if n then
    if down and not repeated then
      local page = s.pages[s.selected]
      local view = page and page.current and page.views[page.current]
      local b = view and view.slots[view.scroll * COLUMNS + n]
      if b and b.button.alive and b.button.visible and b.button.enabled then
        bar.click(b, false)
      end
    end
    return true
  end
  return false
end

function bar.key(name, down)
  if s and s.placing and name == "ESC" then
    if down then
      bar.cancelPlacing()
    end
    return true
  end
  return false
end

return bar
