-- shell/tutorial.lua -- CustomSageEngine (Tutorial Module): Commander Training (feg_m_tutorialMenu), the controller of
-- "feg_m_tutorialmenu".
--
-- The screen, and what its class (feg_m_tutorialMenu) did, done here:
--   - ScreenTitleBarSymbol at depth 48 ($TUTORIAL_HEADER -> "COMMANDER TRAINING")
--   - Six radio buttons "radTut0" .. "radTut5" (tuts_radioButtonContentClip), with the lessons' localized names
--     (MAP:TUTORIAL_*_SMITH) outlined, and six completion stars "mcStar0" .. "mcStar5" (visible when completed)
--   - Default selection: the first uncompleted lesson (1..6), or lesson 1 when all six are completed
--   - Lesson preview RenderImage clip (TutorialImage, depth 43, 703 x 559 shape): shows "Tutorial1" .. "Tutorial6"
--   - "tfTutDesc": the selected lesson's summary (APT:LESSONSUMMARY_1 .. 6), outlined
--   - "btnBack" ($Back -> main menu; Esc too) and "btnPlay" ($START_TUTORIAL -> "BEGIN", starts the selected lesson).
--
-- For scripts (tests): tutorial.state(), tutorial.select(i), tutorial.buttons(), tutorial.radios(), tutorial.stars(),
-- tutorial.preview(), tutorial.description().

local ui = require("ui")
local button = require("cafe.button")
local radio = require("cafe.radio")

local tutorial = {}

local COLOR_UNCHECKED = 0xF4B262
local COLOR_CHECKED = 0xFFFFCB

local s = nil

local function findPreviewClip(screen)
  for _, o in ipairs(screen:children()) do
    if o.kind == "movieclip" then
      local p = o:params()
      if p and (p._type == "RenderImage" or p._imageMap == "TutorialImage") then
        return o
      end
    end
  end
  for _, o in ipairs(screen:children()) do
    if o.depth == 43 and o.kind == "movieclip" then
      return o
    end
  end
  return nil
end

local function updateRadioColors()
  if not s or not s.radios then
    return
  end
  for i, r in ipairs(s.radios) do
    local tf = r and r.content and r.content.alive and r.content:find("labelMC.labelTF")
    if tf and tf.kind == "text" then
      tf.textColor = (i == s.selected) and COLOR_CHECKED or COLOR_UNCHECKED
    end
  end
end

local function applySelection(index)
  if not s or not s.lessons[index] then
    return false
  end
  s.selected = index
  local lesson = s.lessons[index]
  if s.group and s.radios[index] then
    s.group:check(s.radios[index])
  end
  updateRadioColors()
  if s.desc and s.desc.kind == "text" then
    s.desc.text = (lesson.summary or "") .. "&Outline"
  end
  if s.preview and s.preview.alive then
    s.preview.imageFits = true
    s.preview.image = lesson.image
  end
  return true
end

local function goBack()
  local shell = require("shell.shell")
  if not shell.busy() then
    shell.go("main")
  end
end

local function startSelected()
  if not s or not s.selected then
    return false
  end
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  local ok, why = game.startTutorial(s.selected)
  if not ok then
    print("tutorial: cannot start lesson " .. tostring(s.selected) .. ": " .. tostring(why))
    return false
  end
  return true
end

function tutorial.onShow(screen, args)
  args = args or {}
  local shell = require("shell.shell")
  shell.title(screen)

  local lessons = game.tutorials(args.test == true) or {}
  s = {
    screen = screen,
    lessons = lessons,
    selected = 1,
    radios = {},
    stars = {},
    buttons = {},
    desc = screen:child("tfTutDesc"),
    preview = findPreviewClip(screen),
  }

  local firstUncompleted = nil
  for i = 1, 6 do
    local lesson = lessons[i]
    local star = screen:child("mcStar" .. (i - 1))
    s.stars[i] = star
    if star then
      star.visible = lesson ~= nil and lesson.completed == true
    end
    if lesson and not lesson.completed and not firstUncompleted then
      firstUncompleted = i
    end
  end

  s.group = radio.group(function(_, picked)
    for i, r in ipairs(s.radios) do
      if r == picked then
        applySelection(i)
        break
      end
    end
  end)

  for i = 1, 6 do
    local holder = screen:child("radTut" .. (i - 1))
    local lesson = lessons[i]
    if holder and lesson then
      local r = s.group:add(holder, { label = (lesson.title or "") .. "&Outline" })
      if r and r.content and r.content.alive then
        local labelMC = r.content:child("labelMC")
        if labelMC then
          labelMC.y = 14
        end
        local tf = r.content:find("labelMC.labelTF")
        if tf and tf.kind == "text" then
          tf.fontHeight = 28
        end
      end
      s.radios[i] = r
    elseif holder then
      holder.visible = false
    end
  end

  s.buttons.back = button.make(screen:child("btnBack"), "$Back", goBack)
  s.buttons.play = button.make(screen:child("btnPlay"), "$START_TUTORIAL", startSelected)

  local initial = args.lesson
  if not (initial and lessons[initial]) then
    initial = firstUncompleted or 1
  end
  applySelection(initial)
  game.music("MenuTrack")
end

function tutorial.onKey(screen, key, down, repeated)
  if key == "ESC" then
    if down and not repeated then
      goBack()
    end
    return true
  elseif key == "ENTER" or key == "NUMPADENTER" then
    if down and not repeated then
      startSelected()
    end
    return true
  end
  return false
end

function tutorial.onHide(screen)
  s = nil
end

function tutorial.select(index)
  return applySelection(index)
end

function tutorial.state()
  return s and {
    selected = s.selected,
    lessons = s.lessons,
    image = s.preview and s.preview.image or nil,
    description = s.desc and s.desc.text or nil,
  } or nil
end

function tutorial.buttons()
  return s and s.buttons or nil
end

function tutorial.radios()
  return s and s.radios or nil
end

function tutorial.stars()
  return s and s.stars or nil
end

function tutorial.preview()
  return s and s.preview or nil
end

function tutorial.description()
  return s and s.desc and s.desc.text or nil
end

return tutorial
