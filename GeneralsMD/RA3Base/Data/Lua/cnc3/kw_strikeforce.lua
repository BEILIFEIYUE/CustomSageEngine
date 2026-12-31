-- cnc3/kw_strikeforce.lua -- Isolated Kane's Wrath 1.02 Custom StrikeForce Editor (`strikeforce`).
--
-- Implements retail AptStrikeForce (0x00467D71 / 0x00470642 / 0x0046F75D) + ALAE2STR persistence:
--   - All 9 KW subfactions (GDI, Steel Talons, ZOCOM, Nod, Black Hand, Marked of Kane, Scrin, Reaper-17, Traveler-59)
--   - Preset (83 retail templates) & Custom StrikeForce list browser
--   - 4 buildable unit categories (Support, Infantry, Vehicles, Aircraft) with Cost, Tier, Pop, and Per-Unit Maximum cap
--   - Active roster builder enforcing subfaction MaxPopulation & per-unit Maximum, live Weight Class (UL/L/M/H/UH) & Tier
--   - New, Copy, Save (ALAE2STR binary profile persistence), and Delete (with confirmation)

local widgets = require("cnc3.widgets")
local shell = require("cnc3.shell")
local dialogs = require("cnc3.dialogs")

local sfEditor = {}

local s = nil

local WEIGHT_NAMES = {
  [0] = "Ultra-Light (UL)",
  [1] = "Light (L)",
  [2] = "Medium (M)",
  [3] = "Heavy (H)",
  [4] = "Ultra-Heavy (UH)",
}

local CAT_TABS = {
  { key = "support",  label = "Support" },
  { key = "infantry", label = "Infantry" },
  { key = "vehicles", label = "Vehicles" },
  { key = "aircraft", label = "Aircraft" },
}

local function makeBtn(parent, x, y, w, h, text, onClick, opts)
  opts = opts or {}
  local th = widgets.theme()
  local d = opts.depth or widgets.allocDepth(parent, 18200)
  local root = widgets.container(parent, opts.name, x, y, d)
  if not root then return nil end
  local bg = widgets.rect(root, 0, 0, w, h, opts.accent and th.bgSelected or th.bgAlt, 0.94, 1)
  local fsz = opts.fontSize or 12
  local lbl = widgets.label(root, text, 8, math.max(2, math.floor((h - fsz - 4) * 0.5)), {
    size = fsz,
    color = opts.accent and th.gold or th.textBright,
    width = w - 12,
    depth = 2,
  })
  local hit = widgets.rect(root, 0, 0, w, h, 0x000000, 0.001, 5)
  local handle = { clip = root, enabled = opts.enabled ~= false, active = opts.active == true, over = false }
  local function render()
    if not root.alive then return end
    root:clearLines()
    local bcol = not handle.enabled and th.borderDim or (handle.active and th.gold or (handle.over and th.borderFocus or th.border))
    widgets.drawBorder(root, 0, 0, w, h, bcol, (handle.active or handle.over) and 1.5 or 1)
    if bg and bg.alive then
      local c = not handle.enabled and th.bg or (handle.active and th.bgSelected or (handle.over and th.bgHover or (opts.accent and th.bgSelected or th.bgAlt)))
      bg.image = string.format("color:%06x", c)
      bg.alpha = handle.enabled and 0.95 or 0.45
    end
    if lbl then
      lbl.setColor(not handle.enabled and th.textDim or (handle.active and th.gold or (opts.accent and th.gold or th.textBright)))
    end
  end
  if hit then
    hit:on("enter", function() if handle.enabled then handle.over = true render() end end)
    hit:on("leave", function() handle.over = false render() end)
    hit:on("click", function()
      if handle.enabled and onClick then
        widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
        onClick()
      end
    end)
  end
  function handle.setEnabled(on) handle.enabled = on and true or false render() end
  function handle.setActive(on) handle.active = on and true or false render() end
  render()
  return handle
end

local function findChoiceMeta(objectName)
  if not s or not s.buildTmpl or not s.buildTmpl.categories then
    return nil
  end
  local low = string.lower(tostring(objectName or ""))
  for _, cat in ipairs(CAT_TABS) do
    for _, u in ipairs(s.buildTmpl.categories[cat.key] or {}) do
      if string.lower(tostring(u.objectName or "")) == low then
        return u
      end
    end
  end
  return nil
end

local function computeDraftMetrics()
  if not s then
    return 0, 0, 1, 0, 0
  end
  local totalPop, totalCost, reqTier, totalUnits = 0, 0, 1, 0
  for _, el in ipairs(s.draftElements or {}) do
    local meta = findChoiceMeta(el.objectName)
    local uCost = meta and meta.cost or 300
    local uPop = meta and math.max(1, meta.popCount or 1) or 1
    local uTier = meta and (meta.tier or 1) or 1
    totalPop = totalPop + uPop * el.count
    totalCost = totalCost + uCost * el.count
    totalUnits = totalUnits + el.count
    if el.count > 0 and uTier > reqTier then
      reqTier = uTier
    end
  end
  local weight = 4
  local tc = s.buildTmpl and s.buildTmpl.tierCost or {}
  for w = 1, 4 do
    if (tc[w] or 0) > 0 and totalCost <= tc[w] then
      weight = w - 1
      break
    end
  end
  return totalPop, totalCost, reqTier, weight, totalUnits
end

local renderEditor

local function loadTemplateIntoDraft(tmpl)
  if not s then return end
  s.draftElements = {}
  if tmpl then
    s.draftName = tmpl.name or tmpl.id or "Custom Strike Force"
    s.draftIsCustom = tmpl.isCustom == true
    s.selectedTemplateId = tmpl.id
    for _, el in ipairs(tmpl.elements or {}) do
      if (el.count or 0) > 0 then
        s.draftElements[#s.draftElements + 1] = {
          objectName = el.objectName,
          displayName = el.displayName or el.objectName,
          count = el.count,
        }
      end
    end
  else
    s.draftName = "Custom Strike Force"
    s.draftIsCustom = true
    s.selectedTemplateId = nil
  end
end

local function refreshSubfactionData(subId)
  if not s or not game.kwMeta then return end
  s.subfaction = subId
  s.buildTmpl = game.kwMeta.buildTemplate(subId) or { maxPopulation = 50, tierCost = { 1000, 2500, 5000, 8000 }, categories = {} }
  s.templates = game.kwMeta.strikeForceTemplates(subId, true, true) or {}
  s.selectedTemplateIdx = (#s.templates > 0) and 1 or nil
  loadTemplateIntoDraft(s.selectedTemplateIdx and s.templates[s.selectedTemplateIdx] or nil)
end

renderEditor = function()
  if not s or not s.screen or not s.screen.alive then
    return
  end
  widgets.resetScreenState("strikeforce")
  if s.nameInput then
    s.nameInput:destroy()
    s.nameInput = nil
  end
  if s.root and s.root.alive then
    s.root:remove()
  end

  local th = widgets.theme()
  local root = widgets.container(s.screen, "kw_sf_editor_root", 0, 0, 18100)
  s.root = root

  widgets.rect(root, 32, 68, 960, 628, th.bg, 0.88, 1)
  widgets.drawBorder(root, 32, 68, 960, 628, th.border, 1.5)

  -- Top row: 9 Subfaction buttons
  for i, sf in ipairs(s.subfactions or {}) do
    local bx = 42 + (i - 1) * 105
    makeBtn(root, bx, 78, 101, 28, sf.label or sf.side, function()
      sfEditor.selectSubfaction(sf.id)
    end, { active = (s.subfaction == sf.id), fontSize = 11, depth = 10 + i * 2 })
  end

  -- Left Column: Existing StrikeForce Templates (Preset & Custom)
  widgets.label(root, "STRIKE FORCE TEMPLATES", 44, 118, { size = 13, color = th.gold, depth = 35 })
  local tRows = {}
  for i, t in ipairs(s.templates or {}) do
    local tag = t.isCustom and "[Custom] " or ""
    tRows[i] = {
      cols = { tag .. (t.name or t.id), string.format("T%d $%d", t.requiredTier or 1, t.totalCost or 0) },
      raw = t,
    }
  end
  local tLb = widgets.listbox(nil, {
    name = "kw_sf_templates_lb",
    depth = 40,
    rowHeight = 25,
    fontSize = 12,
    columns = { { width = 188 }, { width = 78 } },
    rect = { parent = root, x = 44, y = 140, w = 286, h = 430, screenName = "strikeforce" },
    onSelect = function(idx, row)
      if row and row.raw then
        s.selectedTemplateIdx = idx
        loadTemplateIntoDraft(row.raw)
        renderEditor()
      end
    end,
  })
  if tLb then
    tLb:setItems(tRows, s.selectedTemplateIdx)
  end

  makeBtn(root, 44, 580, 90, 32, "New Custom", function()
    s.selectedTemplateIdx = nil
    loadTemplateIntoDraft(nil)
    renderEditor()
  end, { accent = true, depth = 50 })

  makeBtn(root, 142, 580, 90, 32, "Copy", function()
    s.draftName = tostring(s.draftName or "Custom") .. " Copy"
    s.draftIsCustom = true
    s.selectedTemplateIdx = nil
    s.selectedTemplateId = nil
    renderEditor()
  end, { depth = 52 })

  local canDelete = (s.selectedTemplateIdx ~= nil)
    and s.templates[s.selectedTemplateIdx]
    and s.templates[s.selectedTemplateIdx].isCustom == true
  makeBtn(root, 240, 580, 90, 32, "Delete", function()
    sfEditor.deleteSelected(true)
  end, { enabled = canDelete, depth = 54 })

  -- Middle Column: Category Tabs & Buildable Unit Choices
  widgets.label(root, "AVAILABLE SUBFACTION UNITS", 346, 118, { size = 13, color = th.gold, depth = 60 })
  for idx, tab in ipairs(CAT_TABS) do
    makeBtn(root, 346 + (idx - 1) * 78, 140, 74, 28, tab.label, function()
      s.activeCategory = tab.key
      renderEditor()
    end, { active = (s.activeCategory == tab.key), fontSize = 11, depth = 62 + idx * 2 })
  end

  local catUnits = (s.buildTmpl and s.buildTmpl.categories and s.buildTmpl.categories[s.activeCategory]) or {}
  local uRows = {}
  for i, cu in ipairs(catUnits) do
    uRows[i] = {
      cols = {
        cu.displayName or cu.objectName,
        string.format("T%d", cu.tier or 1),
        string.format("Pop %d", cu.popCount or 1),
        string.format("$%d", cu.cost or 0),
      },
      raw = cu,
    }
  end
  local uLb = widgets.listbox(nil, {
    name = "kw_sf_choices_lb",
    depth = 75,
    rowHeight = 26,
    fontSize = 12,
    columns = { { width = 152 }, { width = 34 }, { width = 52 }, { width = 56 } },
    rect = { parent = root, x = 346, y = 174, w = 314, h = 396, screenName = "strikeforce" },
    onSelect = function(idx)
      s.selectedChoiceIdx = idx
    end,
    onDoubleClick = function(idx, row)
      s.selectedChoiceIdx = idx
      if row and row.raw then
        sfEditor.addUnit(row.raw.objectName)
      end
    end,
  })
  if uLb then
    if not s.selectedChoiceIdx or s.selectedChoiceIdx > #uRows then
      s.selectedChoiceIdx = (#uRows > 0) and 1 or nil
    end
    uLb:setItems(uRows, s.selectedChoiceIdx)
  end

  makeBtn(root, 346, 580, 314, 32, "Add Selected Unit to Strike Force (+1)", function()
    local picked = s.selectedChoiceIdx and catUnits[s.selectedChoiceIdx]
    if picked then
      sfEditor.addUnit(picked.objectName)
    end
  end, { accent = true, enabled = (#catUnits > 0), depth = 82 })

  -- Right Column: Active StrikeForce Roster, Name, Pop Bar & Save
  widgets.label(root, "STRIKE FORCE ROSTER", 676, 118, { size = 13, color = th.gold, depth = 90 })
  widgets.label(root, "Name:", 676, 146, { size = 12, color = th.text, depth = 91 })
  s.nameInput = widgets.textinput(nil, s.draftName or "Custom Strike Force", function(txt)
    s.draftName = txt
  end, {
    name = "kw_sf_name_input",
    depth = 95,
    maxLength = 28,
    rect = { parent = root, x = 726, y = 140, w = 250, h = 28, screenName = "strikeforce" },
  })

  local pop, cost, reqTier, weight, unitCnt = computeDraftMetrics()
  local maxPop = (s.buildTmpl and s.buildTmpl.maxPopulation and s.buildTmpl.maxPopulation > 0) and s.buildTmpl.maxPopulation or 50
  widgets.rect(root, 676, 176, 300, 62, th.bgAlt, 0.92, 96)
  widgets.drawBorder(root, 676, 176, 300, 62, th.borderDim, 1)
  widgets.label(root, string.format("Population: %d / %d   |   Units: %d", pop, maxPop, unitCnt), 686, 182, {
    size = 12,
    color = (pop > maxPop) and th.accentBright or th.textBright,
    depth = 97,
  })
  widgets.label(root, string.format("Base Tier %d   |   Cost $%d   |   %s", reqTier, cost, WEIGHT_NAMES[weight] or "Medium"), 686, 200, {
    size = 11,
    color = th.gold,
    depth = 98,
  })
  -- Pop progress bar
  widgets.rect(root, 686, 222, 280, 8, th.track, 1.0, 99)
  local fillW = math.max(0, math.min(280, math.floor(280 * (pop / math.max(1, maxPop)))))
  if fillW > 0 then
    widgets.rect(root, 686, 222, fillW, 8, th.gold, 1.0, 100)
  end

  local rRows = {}
  for i, el in ipairs(s.draftElements or {}) do
    rRows[i] = {
      cols = { el.displayName or el.objectName, string.format("x%d", el.count or 1) },
      raw = el,
    }
  end
  local rLb = widgets.listbox(nil, {
    name = "kw_sf_roster_lb",
    depth = 105,
    rowHeight = 25,
    fontSize = 12,
    columns = { { width = 224 }, { width = 52 } },
    rect = { parent = root, x = 676, y = 246, w = 300, h = 324, screenName = "strikeforce" },
    onSelect = function(idx)
      s.selectedRosterIdx = idx
    end,
    onDoubleClick = function(idx, row)
      s.selectedRosterIdx = idx
      if row and row.raw then
        sfEditor.removeUnit(row.raw.objectName)
      end
    end,
  })
  if rLb then
    if not s.selectedRosterIdx or s.selectedRosterIdx > #rRows then
      s.selectedRosterIdx = (#rRows > 0) and 1 or nil
    end
    rLb:setItems(rRows, s.selectedRosterIdx)
  end

  makeBtn(root, 676, 580, 144, 32, "Remove Unit (-1)", function()
    local el = s.selectedRosterIdx and s.draftElements[s.selectedRosterIdx]
    if el then
      sfEditor.removeUnit(el.objectName)
    end
  end, { enabled = (#(s.draftElements or {}) > 0), depth = 112 })

  makeBtn(root, 832, 580, 144, 32, "Clear Roster", function()
    s.draftElements = {}
    s.draftIsCustom = true
    renderEditor()
  end, { enabled = (#(s.draftElements or {}) > 0), depth = 114 })

  -- Bottom Navigation Bar
  makeBtn(root, 44, 636, 180, 42, "Back", function()
    shell.back("main")
  end, { fontSize = 14, depth = 120 })

  makeBtn(root, 736, 636, 240, 42, "SAVE CUSTOM STRIKE FORCE", function()
    local ok, why = sfEditor.saveCurrent()
    if not ok then
      dialogs.alert("Strike Force Editor", tostring(why or "Could not save Strike Force."))
    end
  end, { accent = true, enabled = (unitCnt > 0 and pop <= maxPop), fontSize = 13, depth = 124 })
end

-- --- Public & Test API -----------------------------------------------------------------------------

function sfEditor.state()
  return s
end

function sfEditor.selectSubfaction(subId)
  if not s then return false end
  refreshSubfactionData(math.max(0, math.min(8, tonumber(subId) or 0)))
  renderEditor()
  return true
end

function sfEditor.setName(newName)
  if not s then return false end
  s.draftName = tostring(newName or "")
  if s.nameInput then
    s.nameInput:setText(s.draftName)
  end
  return true
end

function sfEditor.addUnit(objectName)
  if not s or not objectName or objectName == "" then
    return false, "Invalid unit"
  end
  local meta = findChoiceMeta(objectName)
  local uPop = meta and math.max(1, meta.popCount or 1) or 1
  local uMax = (meta and meta.maximum and meta.maximum > 0) and meta.maximum or 30
  local maxPop = (s.buildTmpl and s.buildTmpl.maxPopulation and s.buildTmpl.maxPopulation > 0) and s.buildTmpl.maxPopulation or 50
  local curPop = computeDraftMetrics()
  if curPop + uPop > maxPop then
    return false, "Exceeds subfaction maximum Strike Force population"
  end

  for _, el in ipairs(s.draftElements) do
    if string.lower(el.objectName) == string.lower(objectName) then
      if el.count >= uMax then
        return false, "Reached per-unit maximum for this Strike Force"
      end
      el.count = el.count + 1
      s.draftIsCustom = true
      renderEditor()
      return true
    end
  end

  s.draftElements[#s.draftElements + 1] = {
    objectName = objectName,
    displayName = (meta and meta.displayName) or objectName,
    count = 1,
  }
  s.draftIsCustom = true
  renderEditor()
  return true
end

function sfEditor.removeUnit(objectName)
  if not s or not objectName then return false end
  for idx, el in ipairs(s.draftElements) do
    if string.lower(el.objectName) == string.lower(objectName) then
      el.count = el.count - 1
      if el.count <= 0 then
        table.remove(s.draftElements, idx)
      end
      s.draftIsCustom = true
      renderEditor()
      return true
    end
  end
  return false
end

function sfEditor.saveCurrent()
  if not s or not game.kwMeta then
    return false, "Not active"
  end
  local cleanName = tostring(s.draftName or ""):gsub("^%s+", ""):gsub("%s+$", "")
  if cleanName == "" then
    return false, "Please enter a Strike Force name."
  end
  if #(s.draftElements or {}) == 0 then
    return false, "Add at least one unit to the Strike Force."
  end
  local ok, why = game.kwMeta.saveCustomStrikeForce({
    subfaction = s.subfaction,
    name = cleanName,
    elements = s.draftElements,
  })
  if not ok then
    return false, why
  end
  s.templates = game.kwMeta.strikeForceTemplates(s.subfaction, true, true) or {}
  for idx, t in ipairs(s.templates) do
    if t.isCustom and (string.lower(t.id) == string.lower(cleanName) or string.lower(t.name or "") == string.lower(cleanName)) then
      s.selectedTemplateIdx = idx
      loadTemplateIntoDraft(t)
      break
    end
  end
  renderEditor()
  return true
end

function sfEditor.deleteSelected(askConfirm)
  if not s or not s.selectedTemplateIdx or not s.templates[s.selectedTemplateIdx] then
    return false
  end
  local target = s.templates[s.selectedTemplateIdx]
  if not target.isCustom then
    return false
  end
  local function doDelete()
    if game.kwMeta and game.kwMeta.deleteCustomStrikeForce then
      game.kwMeta.deleteCustomStrikeForce(s.subfaction, target.id)
    end
    refreshSubfactionData(s.subfaction)
    renderEditor()
  end
  if askConfirm and dialogs.confirm then
    dialogs.confirm({
      title = "$APT:StrikeForceDeleteTitle",
      message = "$APT:StrikeForceDeleteDesc",
      onYes = doDelete,
    })
    return true
  end
  doDelete()
  return true
end

-- --- Lifecycle -------------------------------------------------------------------------------------

function sfEditor.onShow(screen, args)
  args = args or {}
  shell.title(screen, "$StrikeForceScreenTitle")

  -- Keep native ShellContent_ShellBackground (child 1); hide authoring placeholders
  for idx, ch in ipairs(screen:children()) do
    if idx > 1 then
      ch.visible = false
      ch.enabled = false
    end
  end

  s = {
    screen = screen,
    subfactions = (game.kwMeta and game.kwMeta.subfactions and game.kwMeta.subfactions()) or {},
    subfaction = tonumber(args.subfaction) or 0,
    activeCategory = "vehicles",
    draftElements = {},
    draftName = "Custom Strike Force",
    draftIsCustom = true,
  }
  refreshSubfactionData(s.subfaction)
  renderEditor()
end

function sfEditor.onHide()
  widgets.resetScreenState("strikeforce")
  if s then
    if s.nameInput then s.nameInput:destroy() end
    if s.root and s.root.alive then s.root:remove() end
  end
  s = nil
end

function sfEditor.onKey(screen, key, down, repeated, shift, caps)
  if widgets.dispatchKey(screen, key, down, repeated, shift, caps) then
    return true
  end
  if down and (key == "ESC" or key == "ESCAPE") then
    shell.back("main")
    return true
  end
  return false
end

return sfEditor
