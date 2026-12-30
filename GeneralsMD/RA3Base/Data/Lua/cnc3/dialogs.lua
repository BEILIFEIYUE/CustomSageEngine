-- cnc3/dialogs.lua -- Native CC3 / Kane's Wrath modal dialogs (yesnodialog & notificationpopup).

local ui = require("ui")
local widgets = require("cnc3.widgets")

local dialogs = {}

local activeOpts = nil
local notifyTimer = nil

local function resolveDialogText(val, defaultVal)
  if val == nil or val == "" then
    return defaultVal or ""
  end
  local raw = tostring(val)
  local trimmed = raw:gsub("^%s+", ""):gsub("[%s\r\n]+$", "")
  if trimmed == "" then
    return defaultVal or ""
  end
  if trimmed:sub(1, 1) == "$" or trimmed:match("^[%w_]+:[%w_]+$") then
    return widgets.str(trimmed, trimmed)
  end
  return raw
end

local function setAllDescendantText(clip, str, vcenter)
  if not clip or not clip.alive then
    return
  end
  if clip.kind == "text" then
    if vcenter ~= nil then
      clip.vcenter = vcenter
    end
    clip.text = str
    return
  end
  if clip.kind == "movieclip" then
    for _, child in ipairs(clip:children()) do
      setAllDescendantText(child, str, vcenter)
    end
  end
end

local function bindPopupButton(btn, label, onClick)
  if not btn or not btn.alive then
    return
  end
  local textStr = resolveDialogText(label or "$OK", "OK")
  local over = false
  local down = false

  local function syncState()
    if not btn.alive then
      return
    end
    if down then
      btn:gotoAndStop(65) -- _down
    elseif over then
      btn:gotoAndStop(52) -- _over
    else
      btn:gotoAndStop(17) -- _up
    end
    setAllDescendantText(btn, textStr)
  end

  btn:on("enter", function()
    over = true
    widgets.playSound("Gui_ShellButtonHover", "GuiShellButtonHover")
    syncState()
  end)
  btn:on("leave", function()
    over = false
    down = false
    syncState()
  end)
  btn:on("press", function()
    down = true
    syncState()
  end)
  btn:on("releaseOutside", function()
    down = false
    over = false
    syncState()
  end)
  btn:on("click", function()
    down = false
    widgets.playSound("Gui_ShellButtonClick", "GuiShellButtonClick")
    syncState()
    if onClick then
      onClick()
    end
  end)

  syncState()
end

local yesNoController = {
  onShow = function(screen, opts)
    opts = opts or {}
    activeOpts = opts
    local backdrop = screen:child("backdrop")
    if backdrop then
      backdrop:gotoAndStop(10)
    end
    local popup = screen:child("popup")
    if not popup then
      return
    end
    popup:gotoAndStop(28)

    local titleStr = resolveDialogText(opts.title or "$Warning", "CONFIRM")
    local msgStr = resolveDialogText(opts.message or opts.prompt, "")
    setAllDescendantText(popup:child("txtTitle"), titleStr, true)
    setAllDescendantText(popup:child("txtMessage"), msgStr, true)

    local nav = popup:child("navSearching")
    if nav then
      nav:gotoAndStop(6)
      local yesBtn = nav:child("Yes")
      local noBtn = nav:child("No")
      if opts.singleButton then
        if noBtn then
          noBtn.visible = false
          noBtn.enabled = false
        end
        if yesBtn then
          yesBtn.x = -5.6
          bindPopupButton(yesBtn, opts.yesLabel or opts.okLabel or "$OK", function()
            local cb = opts.onYes or opts.onOk
            dialogs.closeConfirm()
            if cb then
              cb()
            end
          end)
        end
      else
        if yesBtn then
          bindPopupButton(yesBtn, opts.yesLabel or "$Yes", function()
            local cb = opts.onYes
            dialogs.closeConfirm()
            if cb then
              cb()
            end
          end)
        end
        if noBtn then
          noBtn.visible = true
          noBtn.enabled = true
          bindPopupButton(noBtn, opts.noLabel or "$No", function()
            local cb = opts.onNo
            dialogs.closeConfirm()
            if cb then
              cb()
            end
          end)
        end
      end
    end
  end,

  onHide = function()
    activeOpts = nil
  end,

  onKey = function(_, key, down)
    if not down then
      return true
    end
    if key == "ESC" or key == "ESCAPE" then
      local cb = activeOpts and (activeOpts.singleButton and (activeOpts.onYes or activeOpts.onOk) or activeOpts.onNo)
      dialogs.closeConfirm()
      if cb then
        cb()
      end
      return true
    elseif key == "ENTER" or key == "RETURN" or key == "NUMPADENTER" then
      local cb = activeOpts and (activeOpts.onYes or activeOpts.onOk)
      dialogs.closeConfirm()
      if cb then
        cb()
      end
      return true
    end
    return true
  end,
}

function dialogs.confirm(opts)
  return ui.show("yesnodialog", opts or {}, yesNoController)
end

function dialogs.alert(title, message, onOk)
  return dialogs.confirm({
    title = title or "$Notice",
    message = message or "",
    okLabel = "$OK",
    singleButton = true,
    onOk = onOk,
  })
end

function dialogs.closeConfirm()
  if ui.screen("yesnodialog") then
    ui.hide("yesnodialog")
    return true
  end
  return false
end

function dialogs.isOpen()
  return ui.screen("yesnodialog") ~= nil
end

local notifyController = {
  onShow = function(screen, opts)
    opts = opts or {}
    screen:gotoAndStop(6)
    local msg = resolveDialogText(opts.message, "")
    for _, c in ipairs(screen:children()) do
      c.alpha = 1
      local tf = widgets.findText(c, 4)
      if tf then
        tf.text = msg .. "&DropShadow"
      end
      c:on("click", function()
        dialogs.closeNotify()
      end)
    end
    if notifyTimer then
      ui.cancel(notifyTimer)
    end
    notifyTimer = ui.after(opts.duration or 3000, function()
      notifyTimer = nil
      dialogs.closeNotify()
    end)
  end,
  onHide = function()
    if notifyTimer then
      ui.cancel(notifyTimer)
      notifyTimer = nil
    end
  end,
}

function dialogs.notify(message, durationMs)
  return ui.show("notificationpopup", { message = message, duration = durationMs or 3000 }, notifyController)
end

function dialogs.closeNotify()
  if ui.screen("notificationpopup") then
    ui.hide("notificationpopup")
    return true
  end
  return false
end

function dialogs.closeAll()
  dialogs.closeConfirm()
  dialogs.closeNotify()
end

return dialogs
