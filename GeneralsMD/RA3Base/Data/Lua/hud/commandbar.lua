-- hud/commandbar.lua -- OpenCNC (R7.6): the build bar of the in-game interface, TacticalHUDMainCommandBar, which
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
-- cannot be put down (R7.8). A unit's button queues one (right: holds the one being made, then
-- takes one off the queue). An upgrade's starts researching it (right: holds it, then cancels it). The game hears it
-- all as the player's commands (game.*).
--
-- bar.attach(stage, skin) when the bar is loaded; bar.update(ms) each frame; bar.key(name, down) (Esc); bar.detach().
-- For scripts (and tests): bar.select(k), bar.selected(), bar.tab(k), bar.producers(k), bar.selectProducer(k, id),
-- bar.subTab(k, i) -> the sub-tab of the i-th producer, bar.current(k) -> the producer whose buttons the page shows,
-- bar.button(name) -> the button object of that unit or building on the page seen (its bounds: where to click),
-- bar.placing() -> { yard, name, ghost = { x, y, ok } } while a building is being placed (R7.8: ghost, what is drawn
-- under the mouse: game.ghost).

local ui = require("ui")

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
local COLUMNS, SLOT_WIDTH, SLOT_HEIGHT, VISIBLE_ROWS = 3, 55, 52, 3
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

-- --- the tabs --------------------------------------------------------------------------------------

local function refreshTabs()
  for k = 0, 6 do
    local page = s.pages[k]
    local tab = page.tab
    if tab and tab.alive then
      local want
      if k == s.selected then
        want = "_selected"
      elseif k ~= 0 and #page.producers > 0 then
        want = "_up"
      else
        want = "_disabled"
      end
      setState(tab, s.tabStates, k, want, want == "_up")
      icons(tab, PAGES[k].icon)
    end
  end
end

function bar.select(k)
  if not s or not s.pages[k] then
    return false
  end
  local old = s.pages[s.selected]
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

local function findProducers()
  local found = {}
  for k = 1, 6 do
    found[k] = {}
  end
  for _, id in ipairs(game.objects { owner = game.localPlayer() }) do
    local o = game.object(id)
    -- (R10.11) not a refinery (KindOf REFINERY): its ore collector is made from its own panel (hud/selection.lua), as in
    -- the original, where the build bar has no page for it
    if o and o.structure and not o.underConstruction and not o.selling and not o.refinery then
      for queue in pairs(queuesOf(id, o.template)) do
        local k = pageOfQueue(queue)
        if k then
          table.insert(found[k], id)
        end
      end
    end
  end
  for k = 1, 6 do
    table.sort(found[k])
    if s.pages[k].stage then
      setProducers(s.pages[k], found[k])
    end
  end
end

-- --- the buttons -----------------------------------------------------------------------------------

local function rollover(slot, over)
  local top = slot.button.alive and slot.button:child("RollOverTop")
  if top and (not over or slot.button.enabled) then
    top:gotoAndPlay(over and "_show" or "_hide")
  end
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
    b:on("rightClick", function()
      bar.click(slot, true)
    end)
    b:on("enter", function()
      rollover(slot, true)
    end)
    b:on("leave", function()
      rollover(slot, false)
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
  local enabled = cmd.available or m ~= nil
  setState(b, slot.states, "state", enabled and "_up" or "_disabled", enabled)
  local pic = b:child(enabled and "image" or "disabledImage")
  if pic and cmd.image and pic.image ~= cmd.image then
    pic.image = cmd.image
    if not enabled then
      pic.alpha = 0.45
    end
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
  local text = nil
  if m then
    if m.ready then
      text = ui.string("$READY") or "READY"
    elseif m.held then
      text = ui.string("$PAUSE") or "PAUSE"
    elseif not m.building and not m.upgrade then
      text = tostring(m.count)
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
  for _, e in ipairs(game.construction(id)) do
    if e.name then
      out[e.name] = { count = 1, progress = e.progress, held = e.held, ready = e.ready, building = true }
    end
  end
  for i, e in ipairs(game.queue(id)) do
    local m = out[e.name]
    if not m then
      m = { count = 0, progress = 0, held = false, upgrade = e.kind == "upgrade" }
      out[e.name] = m
    end
    m.count = m.count + 1
    if i == 1 then
      m.progress, m.held, m.first = e.progress, e.held, true
    end
  end
  return out
end

local function refreshPage()
  local k = s.selected
  local page = s.pages[k]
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
end

local function placingLost()
  if s then
    s.placing = nil
  end
  game.ghost()
end

-- (R7.8) what is being placed, under the mouse: see-through, red where it cannot be put down (p.ghost: where, and
-- whether it can)
local function showGhost(p, x, y)
  local at = x and x >= 0 and game.pick(x, y) or {}
  if not at.x then
    game.ghost()
    p.ghost = nil
    return
  end
  local ok = game.canPlace(p.yard, p.name, at.x, at.y, p.angle) == true
  game.ghost(p.name, at.x, at.y, p.angle, ok)
  p.ghost = { x = at.x, y = at.y, ok = ok }
end

local function placingInput(event, x, y)
  local p = s and s.placing
  if not p then
    return false
  end
  if event == "move" then
    showGhost(p, x, y)
    return false
  elseif event == "press" or event == "rightPress" then
    return true
  elseif event == "rightRelease" then
    bar.cancelPlacing()
    return true
  elseif event == "release" then
    local at = game.pick(x, y)
    if at.x then
      local ok, why = game.canPlace(p.yard, p.name, at.x, at.y, p.angle)
      if ok then
        game.place(p.yard, p.name, at.x, at.y, p.angle)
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
  s.placing = { yard = yard, name = name, angle = 0 }
  ui.capture(placingInput, placingLost)
  if ui.hover() == nil then
    showGhost(s.placing, ui.mouse())
  end
end

-- --- clicks ----------------------------------------------------------------------------------------

function bar.click(slot, right)
  local cmd, m = slot.cmd, slot.making
  local page = s and s.pages[s.selected]
  local id = page and page.current
  if not cmd or not id then
    return
  end
  if cmd.kind == "upgrade" then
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
    end
  else
    if right then
      if m and m.first and not m.held then
        game.hold(id, cmd.name, true)
      elseif m then
        game.cancelProduce(id, cmd.name)
      end
    elseif m and m.first and m.held then
      game.hold(id, cmd.name, false)
    else
      game.produce(id, cmd.name)
    end
  end
end

-- --- the bar ---------------------------------------------------------------------------------------

-- stage: TacticalHUDMainCommandBar loaded; skin(obj): the faction's frames for what is loaded into it
function bar.attach(stage, skin)
  bar.detach()
  s = { root = stage, skin = skin or function() end, tabs = stage:child("tabs"), selected = 1, tabStates = {},
        pages = {}, since = PRODUCERS_EVERY, queuesOf = {}, primary = {} }
  for k = 0, 6 do
    local page = { stage = stage:child(PAGES[k].name), producers = {}, views = {}, subTabs = {}, subTabStates = {} }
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
    if page.tab then
      page.tab:on("click", function()
        bar.select(k)
      end)
    end
  end
  bar.select(1)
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
  s.since = s.since + (ms or 0)
  if s.since >= PRODUCERS_EVERY then
    s.since = 0
    findProducers()
  end
  refreshTabs()
  refreshPage()
  -- placing: only while it is still built and waiting
  local p = s.placing
  if p then
    local ready = false
    for _, e in ipairs(game.construction(p.yard)) do
      ready = ready or (e.name == p.name and e.ready)
    end
    if not ready then
      bar.cancelPlacing()
    end
  end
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
