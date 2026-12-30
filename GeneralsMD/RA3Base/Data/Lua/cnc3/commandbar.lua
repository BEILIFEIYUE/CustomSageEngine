-- cnc3/commandbar.lua -- C&C3: Tiberium Wars & Kane's Wrath Main Command Bar (TacticalHUDMainCommandBar).
--
-- Exact CC3/KW layout verified from TacticalHUDMainCommandBar.tac, TacticalHUDBuildQueuePage.tac,
-- TacticalHUDCommandListBox.tac, and StandardCommandButton.tac:
--   - 6 tabs (0..5): 0 sel (_Con), 1 mainStructure (_Str), 2 otherStructure (_Def),
--                    3 infantry (_Inf), 4 vehicles (_Veh), 5 aircraft (_Air); active glow on tabs.TabButtonGlow (_0.._5)
--   - 3 x 4 visible grid of 64 x 64 StandardCommandButton slots (COLUMNS = 3, SLOT_WIDTH = 64, SLOT_HEIGHT = 64)
--   - Sub-tabs: 31 units apart, 5 visible at once, with spinLeftButton / spinRightButton scrolling

local ui = require("ui")
local helpbox = require("cnc3.helpbox")
local objectives = require("cnc3.objectives")

local bar = {}

local PAGES = {
  [0] = { name = "sel", icon = "Con" },
  [1] = { name = "mainStructure",  icon = "Str", queue = "MAIN_STRUCTURE" },
  [2] = { name = "otherStructure", icon = "Def", queue = "OTHER_STRUCTURE" },
  [3] = { name = "infantry",       icon = "Inf", queue = "INFANTRY" },
  [4] = { name = "vehicles",       icon = "Veh", queue = "VEHICLE" },
  [5] = { name = "aircraft",       icon = "Air", queue = "AIRCRAFT" },
}
bar.PAGES = PAGES

local MAX_TAB = 5
local ICON_LABELS = { _Con = true, _Str = true, _Def = true, _Inf = true, _Veh = true, _Air = true }
local COLUMNS, SLOT_WIDTH, SLOT_HEIGHT, VISIBLE_ROWS = 3, 64, 64, 4
local SUBTAB_WIDTH, VISIBLE_SUBTABS = 31, 5
local PRODUCERS_EVERY = 250
local EXTRAS = { "timerOverlay0", "timerOverlay1", "numberText", "healthBar", "selectedOverlay", "OnLoadOverlay" }

local TAB_HELP = {
  [0] = { "NAME:ContextualTab",          "DESC:ContextualTab",          "SideBarSelectionRefinementPage", "Selection" },
  [1] = { "NAME:ProductionStructureTab", "DESC:ProductionStructureTab", "SideBarMainStructurePage",       "Structures" },
  [2] = { "NAME:SupportStructureTab",    "DESC:SupportStructureTab",    "SideBarOtherStructurePage",      "Support Structures" },
  [3] = { "NAME:InfantryTab",            "DESC:InfantryTab",            "SideBarInfantryPage",            "Infantry" },
  [4] = { "NAME:VehicleTab",             "DESC:VehicleTab",             "SideBarVehiclePage",             "Vehicles" },
  [5] = { "NAME:AircraftTab",            "DESC:AircraftTab",            "SideBarAircraftPage",            "Aircraft" },
}

local SUBTAB_HELP = {
  [1] = { "NAME:ProductionStructureSubTab", "DESC:ProductionStructureSubTab", "Structure Queue" },
  [2] = { "NAME:SupportStructureSubTab",    "DESC:SupportStructureSubTab",    "Support Queue" },
  [3] = { "NAME:InfantrySubTab",            "DESC:InfantrySubTab",            "Barracks Queue" },
  [4] = { "NAME:VehicleSubTab",             "DESC:VehicleSubTab",             "War Factory Queue" },
  [5] = { "NAME:AircraftSubTab",            "DESC:AircraftSubTab",            "Airfield Queue" },
}

local PAGE_SLOTS = {
  SideBarSelectionRefinementPage = 0,
  SideBarMainStructurePage       = 1,
  SideBarOtherStructurePage      = 2,
  SideBarInfantryPage            = 3,
  SideBarVehiclePage             = 4,
  SideBarAircraftPage            = 5,
}

local TAB_ELEMENTS = {
  [0] = "selection_refinement_tab",
  [1] = "main_structure_tab",
  [2] = "other_structure_tab",
  [3] = "infantry_tab",
  [4] = "vehicle_tab",
  [5] = "aircraft_tab",
}

local s = nil

local function setAllDescendantText(clip, text)
  if not clip or not clip.alive then
    return
  end
  if clip.kind == "text" then
    if clip.text ~= text then
      clip.text = text
    end
    return
  end
  if clip.kind == "movieclip" then
    for _, ch in ipairs(clip:children()) do
      setAllDescendantText(ch, text)
    end
  end
end

local function syncIcons(clip, icon)
  if not clip or not clip.alive then
    return
  end
  local want = "_" .. icon
  for _, c in ipairs(clip:children()) do
    if c.kind == "movieclip" then
      local lbl = c.label
      if lbl and ICON_LABELS[lbl] and lbl ~= want then
        c:gotoAndStop(want)
      end
    end
  end
end

local function setState(clip, states, key, want, enabled)
  if states[key] ~= want then
    states[key] = want
    clip:gotoAndStop(want)
    clip.enabled = enabled
    if s and s.skin then
      s.skin(clip)
    end
  end
end

local function setFlashing(tab, store, key, on)
  if not tab or not tab.alive then
    store[key] = nil
    return
  end
  local clips = {}
  local ids = {}
  for _, c in ipairs(tab:children()) do
    if c.kind == "movieclip" and c.name == "flashClip" then
      clips[#clips + 1] = c
      ids[#ids + 1] = tostring(c.id)
    end
  end
  if #clips == 0 then
    store[key] = nil
    return
  end
  local sig = table.concat(ids, ",")
  local st = store[key]
  if st and st.sig == sig and st.on == on then
    return
  end
  store[key] = { sig = sig, on = on }
  for _, f in ipairs(clips) do
    if on then
      f:gotoAndPlay("_on")
    else
      f:gotoAndStop("_off")
    end
  end
end

local function pageOfQueue(queue)
  for k = 1, MAX_TAB do
    if PAGES[k].queue == queue then
      return k
    end
  end
  return nil
end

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
    if q.MAIN_STRUCTURE then
      s.primary[template] = "MAIN_STRUCTURE"
    end
    s.queuesOf[template] = q
  end
  return q
end

local function readyToPlace()
  local out = {}
  for k = 1, MAX_TAB do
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

local function tabSelectable(k)
  if not s or not s.pages[k] or not s.pages[k].stage then
    return false
  end
  if TAB_ELEMENTS[k] and objectives.isElementDisabled(TAB_ELEMENTS[k]) then
    return false
  end
  if k == 0 then
    return s.chosen ~= nil and #s.chosen > 0
  end
  return #s.pages[k].producers > 0
end

local function tabHelp(k)
  local h = TAB_HELP[k]
  if not s or not h then
    return nil
  end
  local spec = helpbox.panelSpec(h[1], h[2], h[3], h[4])
  spec.anchor = helpbox.siteAnchor(s.root:child("tabHelpSite"))
  return spec
end

local function subTabHelp(k, page)
  local h = SUBTAB_HELP[k]
  if not h or not page or not page.stage or not page.stage.alive then
    return nil
  end
  local spec = helpbox.panelSpec(h[1], h[2], nil, h[3])
  spec.anchor = helpbox.siteAnchor(page.stage:child("subTabHelpSite"))
  return spec
end

local function refreshTabs()
  for k = 0, MAX_TAB do
    local page = s.pages[k]
    local tab = page and page.tab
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
      syncIcons(tab, PAGES[k].icon)
      setFlashing(tab, s.tabFlash, k, k ~= 0 and s.ready ~= nil and s.ready[k] and s.ready[k].any == true)
    end
  end
  local glow = s.tabs and s.tabs.alive and s.tabs:child("TabButtonGlow")
  if glow and glow.alive then
    if s.selected ~= nil then
      glow.visible = true
      if s.lastGlow ~= s.selected then
        s.lastGlow = s.selected
        glow:gotoAndStop("_" .. tostring(s.selected))
        s.skin(glow)
      end
    else
      glow.visible = false
      s.lastGlow = nil
    end
  end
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
  for k = 1, MAX_TAB do
    if tabSelectable(k) then
      bar.select(k)
      return
    end
  end
  if tabSelectable(0) then
    bar.select(0)
  end
end

function bar.selected()
  return s and s.selected
end

function bar.tab(k)
  return s and s.pages[k] and s.pages[k].tab
end

function bar.selectQueue(queueName)
  if not s or not queueName or queueName == "" then
    return false
  end
  local want = string.upper(tostring(queueName))
  for k = 1, MAX_TAB do
    if PAGES[k].queue == want then
      return bar.select(k)
    end
  end
  return false
end

local function hideListScrollPlaceholder(list)
  if not list or not list.alive then
    return
  end
  for _, nm in ipairs({ "scrollBarPlaceholder", "scrollBar" }) do
    local c = list:child(nm)
    if c then
      c.visible = false
    end
  end
end

local function scrollView(view, rows)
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

local function newView(page, id)
  local v = page.stage:attach("BuildQueuePage", "producer" .. id)
  if not v then
    return nil
  end
  local pos = page.stage:child("pagePos")
  v.x = pos and pos.x or -0.2
  v.y = pos and pos.y or 23
  local list = v:child("commandList")
  if list then
    list:loadMovie("tacticalhudcommandlistbox")
    hideListScrollPlaceholder(list)
    s.skin(list)
  end
  local view = { page = v, list = list, slots = {}, producer = id, scroll = 0 }
  local stage = list and list:child("buttonStage")
  view.stageY = stage and stage.y or 0
  if list then
    list:on("wheel", function(_, notches)
      scrollView(view, notches > 0 and -1 or 1)
    end)
  end
  return view
end

local function updateSubTabScroll(page)
  local row = page.stage and page.stage:find("subTabs.buttons")
  if not row then
    return
  end
  page.subTabBaseX = page.subTabBaseX or row.x
  local maxScroll = math.max(0, #page.subTabs - VISIBLE_SUBTABS)
  page.subScroll = math.max(0, math.min(maxScroll, page.subScroll or 0))
  row.x = page.subTabBaseX - page.subScroll * SUBTAB_WIDTH
  for i, t in ipairs(page.subTabs) do
    if t.alive then
      t.visible = (i - 1) >= page.subScroll and (i - 1) < page.subScroll + VISIBLE_SUBTABS
    end
  end
  local spinL = page.stage:find("subTabs.spinLeftButton")
  local spinR = page.stage:find("subTabs.spinRightButton")
  if spinL then
    local canL = page.subScroll > 0
    spinL.visible = #page.subTabs > VISIBLE_SUBTABS
    spinL.enabled = canL
    spinL:gotoAndStop(canL and "_up" or "_disabled")
    s.skin(spinL)
  end
  if spinR then
    local canR = page.subScroll < maxScroll
    spinR.visible = #page.subTabs > VISIBLE_SUBTABS
    spinR.enabled = canR
    spinR:gotoAndStop(canR and "_up" or "_disabled")
    s.skin(spinR)
  end
end

local function selectProducer(page, id)
  page.current = id
  for vid, view in pairs(page.views) do
    if view.page.alive then
      view.page.visible = (vid == id)
    end
  end
  for i, pid in ipairs(page.producers) do
    if pid == id then
      local idx0 = i - 1
      if idx0 < (page.subScroll or 0) then
        page.subScroll = idx0
      elseif idx0 >= (page.subScroll or 0) + VISIBLE_SUBTABS then
        page.subScroll = idx0 - VISIBLE_SUBTABS + 1
      end
      break
    end
  end
  page.subTabStates = {}
  updateSubTabScroll(page)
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

function bar.current(k)
  local page = s and s.pages[k]
  return page and page.current
end

local function setSubTabs(k, page)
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
  page.subTabBaseX = page.subTabBaseX or row.x
  for i, id in ipairs(page.producers) do
    local t = row:attach("TabButton", "tab" .. i)
    if t then
      t.x = (i - 1) * SUBTAB_WIDTH
      s.skin(t)
      setAllDescendantText(t, tostring(i))
      page.subTabs[i] = t
      t:on("click", function()
        selectProducer(page, id)
      end)
      t.hoverDisabled = true
      t:on("enter", function()
        helpbox.enter(t, function()
          return subTabHelp(k, page)
        end)
      end)
      t:on("leave", function()
        helpbox.leave(t)
      end)
    end
  end
  updateSubTabScroll(page)
end

local function refreshSubTabs(page, k)
  for i, t in ipairs(page.subTabs) do
    if t.alive then
      local selected = (page.producers[i] == page.current)
      local want = selected and "_selected" or "_up"
      if page.subTabStates[i] ~= want then
        setState(t, page.subTabStates, i, want, not selected)
        setAllDescendantText(t, tostring(i))
      end
      syncIcons(t, PAGES[k].icon)
      setFlashing(t, page.subTabFlash, i, s.ready ~= nil and s.ready[k] and s.ready[k][page.producers[i]] == true)
    end
  end
end

local function setProducers(k, page, ids)
  local same = (#ids == #page.producers)
  for i = 1, #ids do
    same = same and (ids[i] == page.producers[i])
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
  setSubTabs(k, page)
  selectProducer(page, wanted[page.current] and page.current or ids[1])
end

local function numberProducer(k, id)
  local order = s.order[k]
  local n = order.of[id]
  if not n then
    local carried = s.carry[id]
    n = (game.tabPlace and game.tabPlace(id, k)) or (carried and carried[k])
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
    for _, id in ipairs(game.objects({ owner = game.localPlayer() })) do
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
  for k = 1, MAX_TAB do
    found[k], seen[k] = {}, {}
    s.order[k] = s.order[k] or { counter = 0, of = {} }
  end
  local me = game.localPlayer()
  local ids = game.objects({ owner = me })
  table.sort(ids)
  for _, id in ipairs(ids) do
    local o = game.object(id)
    if o then
      carries(id, o)
    end
    if o and o.structure and not o.refinery then
      local queues = queuesOf(id, o.template)
      if queues.MAIN_STRUCTURE then
        s.yards[o.template] = true
      end
      for queue in pairs(queues) do
        local k = pageOfQueue(queue)
        if k then
          local n = numberProducer(k, id)
          seen[k][id] = true
          if queues.MAIN_STRUCTURE then
            s.carry[id] = s.carry[id] or {}
            s.carry[id][k] = n
            s.live[id] = true
          end
          if not o.underConstruction and not o.selling and not o.unpacking then
            table.insert(found[k], id)
          end
        end
      end
    end
  end
  for k = 1, MAX_TAB do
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
      setProducers(k, s.pages[k], found[k])
    end
  end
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
    if o and o.structure and o.owner == game.localPlayer() then
      local queues = queuesOf(id, o.template)
      local k = pageOfQueue(s.primary[o.template])
      if not (k and s.pages[k].views[id]) then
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
  if #sel > 1 and s.chosen and #s.chosen > 0 then
    bar.select(0)
  end
end

local function rollover(slot, over)
  local b = slot.button
  if not b or not b.alive then
    return
  end
  for _, nm in ipairs({ "RollOver", "RollOverTop" }) do
    local r = b:child(nm)
    if r and (not over or b.enabled) then
      r:gotoAndPlay(over and "_show" or "_hide")
    end
  end
end

local function slotHelp(slot)
  local cmd = slot.cmd
  if not cmd or not slot.button.alive then
    return nil
  end
  local hotSlot = slot.index <= 12 and ("SideBarButtonSlot" .. tostring(slot.index)) or nil
  local spec
  if cmd.kind == "upgrade" then
    spec = helpbox.upgradeSpec(cmd, hotSlot)
  else
    spec = helpbox.objectSpec(cmd.name, {
      build = true,
      available = cmd.available,
      cost = cmd.cost,
      producer = slot.view and slot.view.producer,
      hotKeySlot = hotSlot,
    })
  end
  if spec then
    local _, top = slot.button:bounds()
    local x0 = slot.view.list and slot.view.list.alive and slot.view.list:bounds()
    if x0 and top then
      spec.anchor = { x = x0 - 4, y = top, corner = "topRight", horz = "right", vert = "top" }
    end
  end
  return spec
end

local function initButtonExtras(b)
  for _, name in ipairs(EXTRAS) do
    local extra = b:child(name)
    if extra then
      extra.visible = false
    end
  end
end

local function setSlotCount(view, n)
  local stage = view.list and view.list:child("buttonStage")
  if not stage then
    return
  end
  local changed = (#view.slots ~= n)
  while #view.slots > n do
    local slot = table.remove(view.slots)
    if slot.button.alive then
      helpbox.leave(slot.button)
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
    initButtonExtras(b)
    local slot = { button = b, index = i + 1, view = view, states = {} }
    b.hoverDisabled = true
    b.clickDisabled = true
    b:on("click", function()
      bar.click(slot, false)
    end)
    b:on("rightClick", function()
      bar.click(slot, true)
    end)
    b:on("enter", function()
      rollover(slot, true)
      helpbox.enter(b, function()
        return slotHelp(slot)
      end)
    end)
    b:on("leave", function()
      rollover(slot, false)
      helpbox.leave(b)
    end)
    view.slots[#view.slots + 1] = slot
  end
  if changed then
    scrollView(view, 0)
  end
end

local function showButton(slot, cmd, m)
  local b = slot.button
  if not b.alive then
    return
  end
  slot.cmd, slot.making = cmd, m
  local enabled = (cmd.available or m ~= nil)
  if cmd.name and objectives.isBuildDisabled(cmd.name) then
    enabled = false
  end
  if m and m.building and not m.ready and not m.held and b.clickDisabled then
    enabled = false
  end
  setState(b, slot.states, "state", enabled and "_up" or "_disabled", enabled)
  local onload = b:child("OnLoadOverlay")
  if onload then
    onload.visible = false
  end
  local pic = b:child(enabled and "image" or "disabledImage")
  if pic and cmd.image and pic.image ~= cmd.image then
    pic.image = cmd.image
  end
  local timer = (m ~= nil and not m.ready)
  for _, name in ipairs({ "timerOverlay0", "timerOverlay1" }) do
    local t = b:child(name)
    if t then
      t.visible = timer
      if timer then
        local f = math.max(1, math.min(101, math.floor((m.progress or 0) * 100 + 0.5) + 1))
        if t.frame ~= f then
          t:gotoAndStop(f)
        end
      end
    end
  end
  local selected = (m ~= nil and m.ready == true)
  local overlay = b:child("selectedOverlay")
  if overlay and (slot.selected ~= selected or slot.overlay ~= overlay.id) then
    slot.selected, slot.overlay = selected, overlay.id
    overlay.visible = selected
    if selected then
      overlay:gotoAndPlay("_show")
      s.skin(overlay)
    end
  end
  local text = nil
  if m and (m.ready or not m.upgrade) then
    text = tostring(m.count or 1)
  end
  local number = b:child("numberText")
  if number then
    number.visible = (text ~= nil)
    if text then
      setAllDescendantText(number, text)
    end
  end
end

local function making(id)
  local out = {}
  local holdByType = game.holdByType and game.holdByType()
  for _, e in ipairs(game.construction(id)) do
    if e.name then
      out[e.name] = { count = 1, progress = e.progress, held = e.held, ready = e.ready, building = true }
    end
  end
  for i, e in ipairs(game.queue(id)) do
    local m = out[e.name]
    if not m then
      local isStructQueue = (e.queue == "MAIN_STRUCTURE" or e.queue == "OTHER_STRUCTURE")
      m = { count = 0, progress = 0, held = false, upgrade = (e.kind == "upgrade"), building = isStructQueue }
      out[e.name] = m
    end
    m.count = m.count + 1
    if e.held then
      m.anyHeld = true
    end
    if i == 1 then
      m.progress, m.held, m.first = e.progress, e.held, true
    end
    if holdByType and not e.held and not m.going then
      m.going = true
      m.progress = e.progress
    end
  end
  return out
end

local function chosenNow()
  local me = game.localPlayer()
  local sel = game.selection()
  local groups, byKey, owned = {}, {}, {}
  for idx, id in ipairs(sel) do
    local o = game.object(id)
    if o and o.owner == me and o.template then
      owned[#owned + 1] = { id = id, obj = o }
      local g = byKey[o.template]
      if not g then
        local t = game.template(o.template)
        g = {
          id = id,
          template = o.template,
          image = o.image or (t and t.image) or nil,
          ids = {},
          health = 0,
          maxHealth = 0,
          priority = (t and t.subGroupPriority) or 500,
          at = idx,
        }
        byKey[o.template] = g
        groups[#groups + 1] = g
      end
      g.ids[#g.ids + 1] = id
      g.health = g.health + (o.health or 0)
      g.maxHealth = g.maxHealth + (o.maxHealth or 0)
    end
  end
  if #groups == 1 then
    local units = {}
    for _, entry in ipairs(owned) do
      local o = entry.obj
      local t = game.template(o.template)
      units[#units + 1] = {
        id = entry.id,
        template = o.template,
        image = o.image or (t and t.image) or nil,
        ids = { entry.id },
        health = o.health or 0,
        maxHealth = o.maxHealth or 0,
        singleUnit = true,
      }
    end
    return units
  end
  table.sort(groups, function(a, b)
    if a.priority ~= b.priority then
      return a.priority < b.priority
    end
    if a.template ~= b.template then
      return a.template < b.template
    end
    return a.at < b.at
  end)
  return groups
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
  local slots = page.chosenSlots or {}
  local most = math.max(0, math.ceil(#slots / COLUMNS) - VISIBLE_ROWS)
  page.chosenScroll = math.max(0, math.min(most, (page.chosenScroll or 0) + rows))
  local stage = page.chosenList and page.chosenList:child("buttonStage")
  if stage then
    stage.y = (page.chosenStageY or 0) - page.chosenScroll * SLOT_HEIGHT
  end
  for i, slot in ipairs(slots) do
    local row = math.floor((i - 1) / COLUMNS)
    if slot.button.alive then
      slot.button.visible = row >= page.chosenScroll and row < page.chosenScroll + VISIBLE_ROWS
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
    hideListScrollPlaceholder(list)
    s.skin(list)
    local bstage = list:child("buttonStage")
    page.chosenList, page.chosenSlots, page.chosenScroll = list, {}, 0
    page.chosenStageY = bstage and bstage.y or 0
    list:on("wheel", function(_, notches)
      scrollChosen(page, notches > 0 and -1 or 1)
    end)
  end
  local stage = list:child("buttonStage")
  if not stage then
    return
  end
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
    b.x = (i % COLUMNS) * SLOT_WIDTH
    b.y = math.floor(i / COLUMNS) * SLOT_HEIGHT
    s.skin(b)
    initButtonExtras(b)
    local slot = { button = b, states = {} }
    b:on("click", function() clickChosenSlot(slot, false) end)
    b:on("rightClick", function() clickChosenSlot(slot, true) end)
    b:on("enter", function()
      rollover(slot, true)
      helpbox.enter(b, function()
        if not (slot.template and slot.button.alive) then
          return nil
        end
        local spec = helpbox.objectSpec(slot.template)
        if spec then
          local _, top = slot.button:bounds()
          local x0 = list.alive and list:bounds()
          if x0 and top then
            spec.anchor = { x = x0 - 4, y = top, corner = "topRight", horz = "right", vert = "top" }
          end
        end
        return spec
      end)
    end)
    b:on("leave", function()
      rollover(slot, false)
      helpbox.leave(b)
    end)
    page.chosenSlots[#page.chosenSlots + 1] = slot
  end
  for i, g in ipairs(groups) do
    local slot = page.chosenSlots[i]
    if not (slot and slot.button.alive) then
      break
    end
    local b = slot.button
    b.x = ((i - 1) % COLUMNS) * SLOT_WIDTH
    b.y = math.floor((i - 1) / COLUMNS) * SLOT_HEIGHT
    slot.id, slot.ids, slot.template = g.id, g.ids, g.template
    setState(b, slot.states, "state", "_up", true)
    local onload = b:child("OnLoadOverlay")
    if onload then onload.visible = false end
    local pic = b:child("image")
    if pic and g.image and pic.image ~= g.image then
      pic.image = g.image
    end
    local health = b:child("healthBar")
    if health then
      health.visible = true
      local pct = (g.maxHealth or 0) > 0 and (g.health / g.maxHealth * 100) or 0
      local f = math.max(1, math.min(101, math.floor(pct + 0.5) + 1))
      if health.frame ~= f then
        health:gotoAndStop(f)
      end
    end
    local number = b:child("numberText")
    if number then
      local text = (not g.singleUnit and totalCount > 1) and tostring(#g.ids) or nil
      number.visible = (text ~= nil)
      if text then
        setAllDescendantText(number, text)
      end
    end
  end
  scrollChosen(page, 0)
end

local function refreshPage()
  local k = s.selected
  local page = k ~= nil and s.pages[k] or nil
  if not page or not page.stage then
    return
  end
  if k == 0 then
    refreshChosen(page)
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
  local upgradesHere = o and (s.primary[o.template] == PAGES[k].queue)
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

function bar.findButton(pred)
  local page = s and s.selected ~= nil and s.pages[s.selected] or nil
  local view = page and page.current and page.views[page.current]
  for _, slot in ipairs(view and view.slots or {}) do
    if slot.cmd and pred(slot.cmd) then
      return slot.button, slot.cmd
    end
  end
  return nil
end

function bar.button(name)
  return (bar.findButton(function(cmd)
    return cmd.name == name
  end))
end

function bar.buttonByNormalized(normTemplate)
  if not normTemplate or normTemplate == "" then
    return nil
  end
  local want = string.lower(tostring(normTemplate))
  return (bar.findButton(function(cmd)
    if not cmd.name then
      return false
    end
    local low = string.lower(tostring(cmd.name))
    if low:sub(1, 4) == "cc3_" or low:sub(1, 4) == "ra3_" then
      low = low:sub(5)
    elseif low:sub(1, 3) == "kw_" then
      low = low:sub(4)
    end
    return low == want
  end))
end

-- --- Building placement ---------------------------------------------------------------------------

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
    game.wallGhost()
  end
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
    game.wallGhost()
  end
  if game.placementHints then
    game.placementHints()
  end
end

local function canPut(p, x, y, a)
  if p.unit then
    return game.canUnpack(p.unit, p.name, x, y, a)
  end
  return game.canPlace(p.yard, p.name, x, y, a)
end

local function putDown(p, x, y, a)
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
  local gx, gy, ga = game.snap(p.name, at.x, at.y, p.angle)
  gx, gy, ga = gx or at.x, gy or at.y, ga or p.angle
  local ok = (canPut(p, gx, gy, ga) == true)
  game.ghost(p.name, gx, gy, ga, ok)
  p.ghost = { x = gx, y = gy, ok = ok, grid = game.grid(p.yard or p.unit, p.name, gx, gy, ga, ok) }
end

local function dragStarts(dx, dy)
  if game.dragStarts then
    return game.dragStarts(dx, dy)
  end
  return (dx * dx + dy * dy) >= 36, false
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
  local ok = (canPut(p, gx, gy, ga) == true)
  game.ghost(p.name, gx, gy, ga, ok)
  p.ghost = { x = gx, y = gy, ok = ok, grid = game.grid(p.yard or p.unit, p.name, gx, gy, ga, ok) }
end

local function wallLine(p, x, y)
  local l = p.line
  local at = x and x >= 0 and game.pick(x, y) or {}
  if at.x then
    l.tx, l.ty = at.x, at.y
  end
  l.count, l.good = game.wallGhost(p.yard, p.name, l.x, l.y, l.tx, l.ty)
end

local function placingInput(event, x, y)
  local p = s and s.placing
  if not p then
    return false
  end
  if p.wall then
    if event == "move" then
      if p.line then wallLine(p, x, y) else showGhost(p, x, y) end
      return false
    elseif event == "press" then
      if p.ghost and not p.line then
        p.line = { x = p.ghost.x, y = p.ghost.y, tx = p.ghost.x, ty = p.ghost.y }
        game.ghost()
        wallLine(p, x, y)
      end
      return true
    elseif event == "rightPress" then
      return true
    elseif event == "rightRelease" then
      bar.cancelPlacing()
      return true
    elseif event == "release" then
      if p.line then
        wallLine(p, x, y)
        game.placeWall(p.yard, p.name, p.line.x, p.line.y, p.line.tx, p.line.ty)
        bar.cancelPlacing()
      end
      return true
    end
    return false
  end

  if event == "move" then
    if p.drag then dragTurn(p, x, y) else showGhost(p, x, y) end
    return false
  elseif event == "press" and game.dragRotate and game.dragRotate() and p.ghost then
    p.drag = { x = p.ghost.x, y = p.ghost.y, mx = x, my = y }
    return true
  elseif event == "press" or event == "rightPress" then
    return true
  elseif event == "rightRelease" then
    bar.cancelPlacing()
    return true
  elseif event == "release" then
    local d = p.drag
    local _, again = dragStarts(0, 0)
    if d and d.turning and again then
      dragTurn(p, x, y)
    end
    p.drag = nil
    if d and d.turning then
      local ok, why = canPut(p, d.x, d.y, p.angle)
      if ok then
        putDown(p, d.x, d.y, p.angle)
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
        putDown(p, gx, gy, ga)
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
  local t = game.template(name)
  s.placing = {
    yard = yard,
    name = name,
    angle = (t and t.placementAngle) or 0,
    wall = (t and t.wallLine) or nil,
  }
  if game.placementHints then
    game.placementHints(name)
  end
  ui.capture(placingInput, placingLost)
  if ui.hover() == nil then
    showGhost(s.placing, ui.mouse())
  end
end

function bar.placeFrom(unit, name, power)
  if not s then
    return false
  end
  bar.cancelPlacing()
  local t = game.template(name)
  s.placing = {
    unit = unit,
    power = power,
    name = name,
    angle = (t and t.placementAngle) or 0,
  }
  if game.placementHints then
    game.placementHints(name)
  end
  ui.capture(placingInput, placingLost)
  if ui.hover() == nil then
    showGhost(s.placing, ui.mouse())
  end
  return true
end

function bar.click(slot, right)
  local cmd, m = slot.cmd, slot.making
  local page = s and s.selected ~= nil and s.pages[s.selected] or nil
  local id = page and page.current
  if not cmd or not id then
    return
  end
  if not slot.button.enabled and not m then
    if not right then
      ui.sound("GuiDisabledCommandButtonClick")
    end
    return
  end
  if cmd.kind == "upgrade" then
    if game.holdByType and game.holdByType() then
      if right then
        if m and not m.anyHeld then game.hold(id, cmd.name, true)
        elseif m then game.cancelResearch(id, cmd.name) end
      elseif m and m.anyHeld then
        game.hold(id, cmd.name, false)
      elseif not m then
        game.research(id, cmd.name)
      end
      return
    end
    if right then
      if m and m.first and not m.held then game.hold(id, cmd.name, true)
      elseif m then game.cancelResearch(id, cmd.name) end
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
      local t = game.template(cmd.name)
      if t and (t.buildTime or 1) <= 0 then
        bar.place(id, cmd.name)
        if s and s.placing then
          s.placing.pendingFrames = 3
        end
      end
    end
  else
    local shiftHeld = (ui.input and ui.input.shift == true)
    local batchCount = shiftHeld and 5 or 1
    if game.holdByType and game.holdByType() then
      if right and m then
        if shiftHeld then game.cancelProduce(id, cmd.name, batchCount)
        else game.hold(id, cmd.name, true) end
      elseif not right then
        game.produce(id, cmd.name, batchCount)
      end
      return
    end
    if right then
      if shiftHeld and m then game.cancelProduce(id, cmd.name, batchCount)
      elseif m and m.first and not m.held then game.hold(id, cmd.name, true)
      elseif m then game.cancelProduce(id, cmd.name, 1) end
    elseif m and m.first and m.held then
      game.hold(id, cmd.name, false)
    else
      game.produce(id, cmd.name, batchCount)
    end
  end
end

function bar.attach(stage, skinFn)
  bar.detach()
  if not stage or not stage.alive then
    return false
  end
  s = {
    root = stage,
    skin = skinFn or function() end,
    tabs = stage:child("tabs"),
    selected = nil,
    lastGlow = nil,
    tabStates = {},
    tabFlash = {},
    pages = {},
    since = PRODUCERS_EVERY,
    queuesOf = {},
    primary = {},
  }
  for k = 0, MAX_TAB do
    local page = {
      stage = stage:child(PAGES[k].name),
      producers = {},
      views = {},
      subTabs = {},
      subTabStates = {},
      subTabFlash = {},
      subScroll = 0,
    }
    s.pages[k] = page
    if page.stage then
      local movie = (k == 0) and "tacticalhudselectionrefinementpage" or "tacticalhudbuildqueuepage"
      if page.stage:loadMovie(movie) then
        s.skin(page.stage)
        local spinL = page.stage:find("subTabs.spinLeftButton")
        local spinR = page.stage:find("subTabs.spinRightButton")
        if spinL then
          spinL:gotoAndStop("_disabled")
          spinL.enabled = false
          spinL.visible = false
          spinL:on("click", function()
            if (page.subScroll or 0) > 0 then
              page.subScroll = page.subScroll - 1
              updateSubTabScroll(page)
            end
          end)
        end
        if spinR then
          spinR:gotoAndStop("_disabled")
          spinR.enabled = false
          spinR.visible = false
          spinR:on("click", function()
            local maxS = math.max(0, #page.subTabs - VISIBLE_SUBTABS)
            if (page.subScroll or 0) < maxS then
              page.subScroll = (page.subScroll or 0) + 1
              updateSubTabScroll(page)
            end
          end)
        end
      else
        page.stage = nil
      end
      if page.stage then
        page.stage.visible = false
      end
    end
    page.tab = s.tabs and s.tabs:child(tostring(k))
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
      tab:on("click", function()
        bar.select(k)
      end)
    end
  end
  refreshTabs()
  return true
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
  watchCarriers()
  s.since = s.since + (ms or 0)
  if s.since >= PRODUCERS_EVERY then
    s.since = 0
    findProducers()
  end
  s.chosen = chosenNow()
  followSelection()
  s.ready = readyToPlace()
  reconcileSelectedTab()
  refreshTabs()
  refreshPage()

  local p = s.placing
  if p then
    local ready = false
    if p.unit then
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
      if p.mouse and not (p.drag and p.drag.turning) then
        showGhost(p, p.mouse.x, p.mouse.y)
      end
    end
  end
end

function bar.hotKey(slot, down, repeated)
  if not s or not slot then
    return false
  end
  local k = PAGE_SLOTS[slot]
  if k ~= nil then
    local page = s.pages[k]
    if down and not repeated and page and page.stage then
      if k == 0 and tabSelectable(0) then
        bar.select(0)
      elseif k ~= 0 and #page.producers > 0 then
        if s.selected == k and #page.producers > 1 then
          local at = 1
          for i, id in ipairs(page.producers) do
            if id == page.current then
              at = i
            end
          end
          bar.selectProducer(k, page.producers[(at % #page.producers) + 1])
        else
          bar.select(k)
        end
      end
    end
    return true
  end
  local n = tonumber(slot:match("^SideBarButtonSlot(%d+)$"))
  if n then
    if down and not repeated then
      local page = s.selected ~= nil and s.pages[s.selected] or nil
      local view = page and page.current and page.views[page.current]
      local slotEntry = view and view.slots[view.scroll * COLUMNS + n]
      if slotEntry and slotEntry.button.alive and slotEntry.button.visible and slotEntry.button.enabled then
        bar.click(slotEntry, false)
      end
    end
    return true
  end
  return false
end

function bar.key(name, down)
  if s and s.placing and (name == "ESC" or name == "ESCAPE") then
    if down then
      bar.cancelPlacing()
    end
    return true
  end
  return false
end

return bar
