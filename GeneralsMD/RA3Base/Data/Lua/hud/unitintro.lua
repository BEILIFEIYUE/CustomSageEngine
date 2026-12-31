-- hud/unitintro.lua -- CustomSageEngine (R11.3): the unit profile, igm_UnitIntroDialog, shown over the in-game interface when
-- the selection panel's unitIntroButton is clicked (hud/selection.lua): a short movie of the kind of unit selected
-- (its UnitIntro: Video, Data\Movies\<name>.vp6; game.template(name).unitIntro) with its narration (Audio,
-- unitIntroAudio). NAME:UnitIntro "Unit Profile", DESC:UnitIntro "Watch a quick video showing off the selected unit's
-- primary and special abilities."
--
-- The movie, and what its class did (done here): "dialogMC" holds "titleTF" (the unit's name, outlined: the game gave
-- it as the variable "<clip>:Title"), "movieSurfaceMC" (ig_libHUD's SimpleRenderingSurface: the game drew the movie in
-- it; here obj.surface = "movie", GameClient/RA3Movie.h), "flagMC" (at the faction's frame, "Allies", "Soviet",
-- "Japan": SetFaction), "audioButtonMC" (std_MouseButton with AudioButtonContent: OnAudioButtonClicked),
-- "closeButtonMC" ($Close: OnCloseButtonClicked) and "backgroundMC" (stretched over the whole display). The root stops
-- at frame 11; "_close" plays to its end (frame 15: onClosed).
-- What the game did when told OnAudioButtonClicked is not known: here the narration again from its start. Close or Esc
-- close it (the movie and its narration stopped); the movie's end leaves its last frame. The background takes the mouse
-- (the world under it is not clicked).
--
-- The dialog is the same for every faction but its flag (only flagMC has the factions' frames).
--
-- unitintro.open(template, name, faction) -> whether it opened; unitintro.close(); unitintro.isOpen(); for tests
-- unitintro.surface(), unitintro.title(), unitintro.closeButton(), unitintro.audioButton(), unitintro.template(); the
-- screen controller's onShow, onUpdate, onKey, onHide.

local ui = require("ui")
local button = require("cafe.button")

local unitintro = {}

local SCREEN = "igm_unitintrodialog"
local AUDIO_CONTENT = SCREEN .. ":AudioButtonContent"

local s = nil

function unitintro.open(template, name, faction)
  local t = template and game.template(template)
  if not t or not t.unitIntro then
    return false
  end
  return ui.show(SCREEN, { template = template, video = t.unitIntro, audio = t.unitIntroAudio, name = name,
                           faction = faction or "Allies" }, unitintro) ~= nil
end

function unitintro.close()
  if not s or s.closing then
    return
  end
  s.closing = true
  game.stopMovie()
  if s.screen.alive and s.screen.frames > 1 then
    s.screen:gotoAndPlay("_close")
  else
    ui.hide(SCREEN)
  end
end

function unitintro.isOpen()
  return ui.screen(SCREEN) ~= nil
end

function unitintro.template()
  return s and s.template
end

function unitintro.surface()
  return s and s.dialog and s.dialog:child("movieSurfaceMC")
end

function unitintro.title()
  local field = s and s.dialog and s.dialog:child("titleTF")
  return field and field.kind == "text" and field.text or nil
end

function unitintro.closeButton()
  return s and s.close and s.close.content
end

function unitintro.audioButton()
  return s and s.audio and s.audio.content
end

-- (initBackground) the background over the whole window
local function cover(obj)
  local w, h = ui.viewport()
  local bx0, by0, bx1, by1 = obj:bounds()
  local lx0, ly0, lx1, ly1 = obj:localBounds()
  if not bx0 or bx1 <= bx0 or by1 <= by0 or lx1 <= lx0 or ly1 <= ly0 then
    return
  end
  -- (its parent's units for a pixel; the window's corner there)
  local ux, uy = (lx1 - lx0) / (bx1 - bx0), (ly1 - ly0) / (by1 - by0)
  local kx, ky = w / (bx1 - bx0), h / (by1 - by0)
  local px, py = lx0 - bx0 * ux, ly0 - by0 * uy
  obj.x = px - (lx0 - obj.x) * kx
  obj.y = py - (ly0 - obj.y) * ky
  obj.scaleX = obj.scaleX * kx
  obj.scaleY = obj.scaleY * ky
end

function unitintro.onShow(screen, args)
  args = args or {}
  s = { screen = screen, template = args.template }
  local dialog = screen:child("dialogMC")
  s.dialog = dialog
  if not dialog then
    return
  end
  local title = dialog:child("titleTF")
  if title and title.kind == "text" then
    title.text = (args.name or args.template or "") .. "&outline"
  end
  local flag = dialog:child("flagMC")
  if flag then
    flag:gotoAndPlay(args.faction or "Allies")
  end
  local surface = dialog:child("movieSurfaceMC")
  if surface then
    surface.surface = "movie"
  end
  local background = dialog:child("backgroundMC")
  if background then
    cover(background)
    background:on("press", function() end)
  end
  s.close = button.make(dialog:child("closeButtonMC"), "$Close", function()
    unitintro.close()
  end)
  s.audio = button.make(dialog:child("audioButtonMC"), "", function()
    game.playMovie()
  end, { content = AUDIO_CONTENT })
  -- the root stops where it is shown; "_close" plays to its end
  screen:on("frame", function(obj, frame)
    if s and s.closing and frame >= screen.frames then
      ui.after(0, function()
        ui.hide(SCREEN)
      end)
    end
  end)
  s.playing = game.playMovie(args.video, args.audio)
end

function unitintro.onUpdate(screen, ms)
end

function unitintro.onKey(screen, key, down)
  if key == "ESC" then
    if down then
      unitintro.close()
    end
    return true
  end
  return false
end

function unitintro.onHide(screen)
  game.stopMovie()
  s = nil
end

return unitintro
