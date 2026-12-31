-- shell/scenariocomplete.lua -- CustomSageEngine: Uprising Commander's Challenge Completion Congratulations Screen
-- (fes_m_scenarioComplete), controller of "fes_m_scenariocomplete".
--
-- Screen structure & behaviour (matching fes_m_scenarioComplete):
--   - ScreenTitleBarSymbol ($APT:SCENARIO_COMPLETE_HEADER)
--   - "frame": congratulatory banner ($APT:SCENARIO_COMPLETE_TITLE) + "listbox" & "scrollbar" displaying
--     $APT:SCENARIO_COMPLETE_TEXT_MAINLINE, $APT:SCENARIO_COMPLETE_TEXT, or $APT:SCENARIO_COMPLETE_TEXT_CODE
--   - "btnContinue" ($CONTINUE -> returns to "scenariomap")
--
-- For scripts (tests): scenariocomplete.state(), scenariocomplete.ui(), scenariocomplete.continueToMap().

local ui = require("ui")
local button = require("cafe.button")
local listbox = require("cafe.listbox")
local scrollbar = require("cafe.scrollbar")

local scenariocomplete = {}

local LIST_DEFAULT_W, LIST_DEFAULT_H, LIST_ENTRIES, LIST_FONT = 690, 260, 11, 18

local s = nil

local function fetchText(key)
  local clean = tostring(key or ""):gsub("^%$", "")
  return ui.string(clean) or ui.string("APT:" .. clean) or clean
end

local function trimLeadingSpace(str)
  local out = tostring(str or ""):gsub("^%s+", "")
  while out:sub(1, 3) == "\227\128\128" do
    out = out:sub(4):gsub("^%s+", "")
  end
  return out
end

local function utf8Chars(str)
  local out = {}
  local i, len = 1, #(str or "")
  while i <= len do
    local b = str:byte(i)
    local step = (b >= 0xF0 and 4) or (b >= 0xE0 and 3) or (b >= 0xC0 and 2) or 1
    out[#out + 1] = { ch = str:sub(i, i + step - 1), cjk = (step >= 3) }
    i = i + step
  end
  return out
end

local function wrapLines(rawText, availPx, fontSize)
  local lines = {}
  local text = tostring(rawText or ""):gsub("\r\n", "\n"):gsub("\r", "\n")
  local latinW = fontSize * 0.62
  local cjkW = fontSize * 1.015
  for rawPara in (text .. "\n"):gmatch("([^\n]*)\n") do
    local para = trimLeadingSpace(rawPara)
    if para:match("^%s*$") then
      if #lines > 0 then
        lines[#lines + 1] = " "
      end
    else
      local chars = utf8Chars(para)
      local cur, curW = "", 0
      local k = 1
      while k <= #chars do
        if chars[k].cjk then
          if cur ~= "" and curW + cjkW > availPx then
            lines[#lines + 1] = (cur:gsub("%s+$", ""))
            cur, curW = chars[k].ch, cjkW
          else
            cur = cur .. chars[k].ch
            curW = curW + cjkW
          end
          k = k + 1
        elseif chars[k].ch:match("%s") then
          while k <= #chars and not chars[k].cjk and chars[k].ch:match("%s") do
            k = k + 1
          end
          if cur ~= "" and curW + fontSize * 0.32 <= availPx then
            cur = cur .. " "
            curW = curW + fontSize * 0.32
          end
        else
          local word = {}
          while k <= #chars and not chars[k].cjk and not chars[k].ch:match("%s") do
            word[#word + 1] = chars[k].ch
            k = k + 1
          end
          local wStr = table.concat(word)
          local wPx = #word * latinW
          if cur ~= "" and curW + wPx > availPx then
            lines[#lines + 1] = (cur:gsub("%s+$", ""))
            cur, curW = wStr, wPx
          else
            cur = cur .. wStr
            curW = curW + wPx
          end
        end
      end
      if cur ~= "" then
        lines[#lines + 1] = (cur:gsub("%s+$", ""))
      end
    end
  end
  if #lines == 0 then
    lines[1] = " "
  end
  return lines
end

function scenariocomplete.continueToMap()
  local shell = require("shell.shell")
  if shell.busy() then
    return false
  end
  return shell.go("scenariomap")
end

function scenariocomplete.onShow(screen, args)
  args = args or {}
  local shell = require("shell.shell")
  shell.title(screen)

  local progress = (game.scenarioState and game.scenarioState()) or {}
  local total = math.max(1, tonumber(progress.totalScenarios) or 50)
  local allUnderPar = (tonumber(progress.underParCount) or 0) >= total
  local allDone = args.allComplete == true or (tonumber(progress.completedCount) or 0) >= total

  local bodyKey = allUnderPar and "APT:SCENARIO_COMPLETE_TEXT_CODE"
                  or (allDone and "APT:SCENARIO_COMPLETE_TEXT" or "APT:SCENARIO_COMPLETE_TEXT_MAINLINE")
  if game.markScenarioMilestone then
    game.markScenarioMilestone(allDone and "all" or "mainline")
  end

  local frame = screen:child("frame")
  local listObj = nil
  if frame then
    local listClip = frame:child("listbox")
    local barClip = frame:child("scrollbar")
    if listClip then
      local lp = listClip:params() or {}
      local rw = tonumber(lp.m_renderWidth) or LIST_DEFAULT_W
      local rh = tonumber(lp.m_renderHeight) or LIST_DEFAULT_H
      local entries = tonumber(lp.m_numEntries) or LIST_ENTRIES
      local entryH = math.max(20, math.floor(rh / math.max(1, entries)))
      local bar = scrollbar.new(barClip)
      local colW = rw - 40
      listObj = listbox.new(listClip, {
        columns = { { width = colW, left = 4, right = 36, fontSize = LIST_FONT } },
        width = rw,
        height = rh,
        entryHeight = entryH,
        entries = entries,
        padding = 0,
        margin = tonumber(lp.m_backgroundMargin) or 2,
        background = lp.m_BgVisible ~= "false",
        alwaysShowScrollbar = true,
        highlights = false,
        selectable = false,
        scrollbar = bar,
      })
      if listObj then
        if bar then
          bar.clip.x = listClip.x + listObj.width - bar:width()
          bar.clip.y = listClip.y
          bar:setSize(listObj.height)
        end
        listObj:setColumn(1, wrapLines(fetchText(bodyKey), colW, LIST_FONT))
        listObj:refresh()
      end
    end
  end

  s = {
    screen = screen,
    bodyKey = bodyKey,
    list = listObj,
    continueBtn = button.make(screen:child("btnContinue"), "$CONTINUE", scenariocomplete.continueToMap),
  }

  game.music("ScenarioCompleteTrack")
end

function scenariocomplete.onKey(screen, key, down, repeated)
  if (key == "ENTER" or key == "NUMPADENTER" or key == "ESC") and down and not repeated then
    scenariocomplete.continueToMap()
    return true
  end
  return false
end

function scenariocomplete.onHide(screen)
  s = nil
end

function scenariocomplete.state()
  return s and {
    bodyKey = s.bodyKey,
  }
end

function scenariocomplete.ui()
  return s and {
    screen = s.screen,
    list = s.list,
    continueBtn = s.continueBtn,
  }
end

return scenariocomplete
