/*
**	Command & Conquer Generals Zero Hour(tm)
**	Copyright 2025 Electronic Arts Inc.
**
**	This program is free software: you can redistribute it and/or modify
**	it under the terms of the GNU General Public License as published by
**	the Free Software Foundation, either version 3 of the License, or
**	(at your option) any later version.
**
**	This program is distributed in the hope that it will be useful,
**	but WITHOUT ANY WARRANTY; without even the implied warranty of
**	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**	GNU General Public License for more details.
**
**	You should have received a copy of the GNU General Public License
**	along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

// ---------------------------------------------------------------------------
// RA3Apt.h -- CustomSageEngine (Red Alert 3, R7.3, R7.4, R7.6): Red Alert 3's interface movies, played and drawn.
//
// A screen (Common/SageApt.h) shown here is played as Flash plays a movie: each movie clip placed on a timeline gets a
// timeline of its own (RA3AptClip) that runs at the movie's frame rate; a frame's placements and removals change its
// display list (SWF's PlaceObject2 / RemoveObject2). The movies' ActionScript is not run: of a frame's code only what
// it does to its timeline unconditionally is followed (stop(), play(), gotoAndStop / gotoAndPlay with a constant,
// Sage::Apt::frameControls); the rest is done by the Lua scripts (GameClient/RA3UI.h), through what this player gives
// them (R7.4):
//
// - Objects: each thing on a display list (RA3AptObject) has an id while it is there (object(id)); a screen's root is
//   one too. Scripts change their position, scale, rotation, alpha, visibility and text; once a script has moved or
//   coloured an object, the timeline no longer does (as in Flash). attach() puts an exported movie clip on a clip's
//   display list ("attachMovie"); such objects stay when the timeline jumps, and only they can be removed again.
// - Mouse: mouseMove / mouseButton / mouseWheel find what is under the mouse (window pixels) as Flash does: the
//   topmost button, or movie clip that a script listens to for mouse events (then what is inside it gets none), inside
//   the masks over it; what is drawn but listens to nothing does not stop the mouse. The events (enter, leave, press,
//   click, release outside, wheel; R7.6: right click) are queued with the frames entered by the clips listened to, and taken by poll().
//   Buttons show their over and down records by themselves; a movie clip listened to goes to its "_up", "_over" and
//   "_down" frames when it has them.
// - (R7.6) loadMovie puts a screen's movie in place of what is in a clip (the HUD loads its parts into its stages); an
//   object given an image (one of the game's PackedTextureImages: the command buttons' pictures, as RenderImage clips
//   show them) draws it in its 100 x 100 box instead of what is in it. A placement whose load event hides it
//   (this._visible = false: Sage::Apt::hidesItself, the HUD's stages and sizers) starts hidden, as in Flash.
// - (R7.7) A clip placed in 3D (xrotation, yrotation, z: APT's _xrotation, _yrotation, _z, set by scripts) is drawn flat
//   into a layer of the window's size (RA3AptCanvas::beginLayer), which is then put in the window in perspective (the
//   stage's 55 degrees across, seen from its middle; (R10.7) what of it lies behind the view cut off, as the main menu's
//   floor laid flat towards the viewer); the mouse is taken back through the perspective into it. A clip in
//   3D inside one is drawn flat in it. A placement's construct event gives its parameters (params: the components'
//   m_label ...); a RenderImage clip's _imageMap is the game's image it shows. Scripts copy objects (duplicate: Flash's
//   duplicateMovieClip) and draw lines over them (drawLine: the statistics' graph).
//
// Drawing goes through RA3AptCanvas, which the device implements (W3DDevice/GameClient/RA3/RA3AptRender.cpp): the
// shapes' triangles (solid, or textured from the screen's atlases) and lines, transformed and coloured down the
// display list; masks (a placement with a clip depth: what is placed above it up to that depth is drawn only inside
// it); text fields with their text ("$KEY": a string of the game's). A screen's stage is scaled into the window,
// keeping its proportions, and centred.
//
// The interface never changes the game logic: what it does reaches the logic as GameMessages (R7.5).
//
//   -ra3apt <screen>[@<frame or label>][,<screen>...]   shows screens (tests); @: the root timeline goes there and stops
//   RA3_APT_DUMP=<n>   when drawing the n-th time, writes what is drawn, one line each, to stderr ("[ra3apt] ...")
//   RA3_APT_HIDE=<name>[,<name>...]   instances with these names are not drawn (tests: what the scripts would hide)
//   RA3_APT_STEP=1     the timelines go one frame on each update but the first (not by the time; tests: the dump is
//                      then what tools/sage/apt.py layout gets, playing the same screens n - 1 frames)
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/SageApt.h"
#include "Common/UnicodeString.h"

#include <map>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class RA3AptPlayer;

//-------------------------------------------------------------------------------------------------
/// what the device draws the movies with
class RA3AptCanvas
{
public:
	struct Vertex
	{
		float x = 0, y = 0;			///< window pixels
		float u = 0, v = 0;			///< the texture's pixels
		uint32_t color = 0xffffffff;	///< ARGB
		float w = 1;				///< (R7.7) its perspective (x, y already divided by it): the texture follows it
	};

	virtual ~RA3AptCanvas() {}
	/// filled triangles (three vertices each), with the texture when it is not null (its colour times the vertices')
	virtual void triangles(const Vertex *vertices, size_t count, const Sage::Asset *texture, bool wrap = false) = 0;
	/// lines (two vertices each) of a width in window pixels
	virtual void lines(const Vertex *vertices, size_t count, float width) = 0;
	/// a mask's triangles: push draws them into the stencil one level up (what is drawn after is drawn only inside
	/// them, and inside the masks below), pop takes them out again
	virtual void mask(const Vertex *vertices, size_t count, bool push) = 0;
	/// a text field's text in a rectangle of the window (R10.7: inside the field's gutter): font and height (in window
	/// pixels), ARGB, alignment (0 left, 1 right, 2 centre), word wrap, style (1: outlined or with a drop shadow)
	virtual void text(const UnicodeString &text, const AsciiString &font, float height, uint32_t color, float x0, float y0,
	                  float x1, float y1, unsigned align, bool wrap, unsigned style) = 0;
	/// (R7.6) what the game draws itself (a rendering surface: "radar") in a rectangle of the window
	virtual void surface(const std::string &name, float x0, float y0, float x1, float y1) {}
	/// (R7.7) triangles of a picture file of the game's (a TGA or DDS file in its archives, RefPack or not; u, v: 0..1),
	/// its colour times the vertices'
	virtual void fileTriangles(const Vertex *vertices, size_t count, const std::string &file) {}
	/// (R7.7) the texts drawn from now on keep inside a rectangle of the window (masks: the text renderer has no
	/// stencil); on false, anywhere
	virtual void textClip(bool on, float x0, float y0, float x1, float y1) {}
	/// (R10.12) the textured triangles drawn from now on in shades of grey (their brightness), on false in their colours
	/// again: the game's images in a RenderImageDisabled clip (a command button that cannot be used)
	virtual void grayscale(bool on) {}
	/// CustomSageEngine (E182 12-07, the interface package: the tooltip's blocks sized to their text) the size (window pixels) of what the
	/// last call of text drew, its lines wrapped; false: not known
	virtual bool lastTextSize(float &width, float &height) const { return false; }
	/// CustomSageEngine (Playtest-6 #6) the space (window pixels) between the lines of the next call of text()'s wrapped text (Flash's
	/// EditText leading); 0: none
	virtual void textLeading(float pixels) {}
	/// CC3 1.9 W3DAptDisplayString (0x00793586 / 0x007812C8): vertically center the next call of text() inside [y0..y1]
	virtual void textVerticalCenter(bool on) {}
	/// (R7.7) what is drawn until endLayer goes into a picture of the window's size instead (a clip placed in 3D: drawn
	/// flat, then put in the window in perspective); false if the device cannot (it is then drawn as it is)
	virtual bool beginLayer() { return false; }
	/// the picture drawn since beginLayer, put in the window as a convex polygon: its corners in order (a quadrilateral:
	/// top left, top right, bottom right, bottom left; (R10.7) fewer or more where the view cuts it; u, v: the picture's
	/// pixels; w: their perspective), its colour multiplier (ARGB)
	virtual void endLayer(const Vertex *corners, size_t count, uint32_t color) {}
};

//-------------------------------------------------------------------------------------------------
/// what scripts listen to (RA3AptObject::events) and are told (RA3AptPlayer::poll)
enum RA3AptEventKind
{
	APT_EVENT_ENTER = 1,			///< the mouse came over it
	APT_EVENT_LEAVE = 2,			///< the mouse left it
	APT_EVENT_PRESS = 4,			///< the left button went down over it
	APT_EVENT_CLICK = 8,			///< ... and up again over it
	APT_EVENT_RELEASE_OUTSIDE = 16,	///< ... and up again elsewhere
	APT_EVENT_WHEEL = 32,			///< the wheel turned over it (arg: notches, away from the user positive)
	APT_EVENT_FRAME = 64,			///< its timeline entered a frame (arg: the frame, from 0)
	APT_EVENT_GONE = 128,			///< it is no longer on a display list (only for objects listened to)
	APT_EVENT_RIGHT_CLICK = 256,	///< (R7.6) the right button went down and up again over it

	APT_MOUSE_TARGET = APT_EVENT_ENTER | APT_EVENT_LEAVE | APT_EVENT_PRESS | APT_EVENT_CLICK | APT_EVENT_RELEASE_OUTSIDE
	                 | APT_EVENT_RIGHT_CLICK,
};

struct RA3AptEvent
{
	uint32_t object = 0;			///< its id
	uint32_t kind = 0;				///< RA3AptEventKind
	int32_t arg = 0;
};

//-------------------------------------------------------------------------------------------------
class RA3AptClip;

/// what is at a depth of a timeline's display list (or a screen's root). Moves keep its id pointing at it.
struct RA3AptObject
{
	const Sage::Apt::Screen *screen = nullptr;	///< whose character it is (an imported one: the screen exporting it)
	uint32_t character = 0;
	Sage::Apt::Matrix matrix;
	uint32_t color = 0xffffffff;				///< ARGB multiplier
	float ratio = 0;
	std::string name;							///< instance name
	int32_t clipDepth = -1;						///< > 0: a mask over the depths above it up to this one
	int32_t placedAt = -1;						///< (R7.6) the frame whose placement made it (Flash: the instance is that
												///< placement's; a jump keeps it only for that same placement)
	std::unique_ptr<RA3AptClip> clip;			///< a movie clip's timeline
	std::vector<std::unique_ptr<RA3AptClip>> recordClips;	///< a button's: the timelines of its records' movie clips
	uint32_t buttonStates = Sage::Apt::BUTTON_UP;	///< a button: the records it shows
	bool visible = true;
	bool textSet = false;						///< an edit text: text replaces its initial text
	bool textOutlined = false;					///< (R7.7) ... drawn outlined or drop-shadowed
	uint8_t textStyle = 0;						///< 0: plain, 1: &Outline (8-neighbor outline), 2: &DropShadow (1px drop shadow)
	bool rgbSet = false;						///< Flash Color.setRGB(rgbColor): replaces descendant RGB while preserving alpha
	uint32_t rgbColor = 0;						///< 0x00RRGGBB when rgbSet is true
	UnicodeString text;

	// (R7.4) what scripts see of it
	uint32_t id = 0;							///< while it is on a display list (RA3AptPlayer::object)
	RA3AptPlayer *player = nullptr;
	RA3AptClip *parent = nullptr;				///< the timeline it is on (nullptr: a screen's root)
	int32_t depth = 0;
	bool dynamic = false;						///< put there by a script (attach): the timeline leaves it
	bool scripted = false;						///< a script moved or coloured it: the timeline does not any more
	bool enabled = true;						///< gets mouse events
	uint32_t events = 0;						///< what scripts listen to (RA3AptEventKind)
	bool loaded = false;						///< (R7.6) a screen loaded into it (loadMovie): the timeline leaves it
	std::string image;							///< (R7.6) an image of the game's drawn in its 100 x 100 box instead of
												///< what is in it (RenderImage: PackedTextureImage)
	std::string surface;						///< (R7.6) what the game draws itself in its 100 x 100 box instead of what is
												///< in it (RenderingSurface: "radar", RA3AptCanvas::surface)
	const std::vector<std::pair<std::string, std::string>> *params = nullptr;	///< (R7.7) its placement's construct
												///< event's parameters (Sage::Apt::constructParams); nullptr: none
	float xrotation = 0, yrotation = 0, z = 0;	///< (R7.7) placed in 3D (degrees about its x and y axes, depth: APT's
												///< _xrotation, _yrotation, _z), seen in perspective
	bool in3D() const { return xrotation != 0 || yrotation != 0 || z != 0; }
	bool imageFits = false;						///< (R7.7) its image fills what is in it (its rectangle) instead of its
												///< 100 x 100 box (the game's custom renders: RenderImage, ColorSwatch,
												///< MapPreview, as their construct events name them)
	uint32_t textColor = 0;						///< (R7.7) an edit text's colour instead of its own (ARGB; 0: its own)
	std::string font;							///< (R7.7) an edit text's font instead of its own ("": its own)
	float fontHeight = 0;						///< (R7.7) ... and its height (0: its own)
	bool noGutter = false;						///< an edit text drawn without Flash's 2-unit gutter (dynamic unscaled labels)
	int8_t vcenter = -1;						///< an edit text's vertical centering override (-1: automatic, 0: top, 1: center)
	/// CustomSageEngine (E182 12-07, the interface package) an edit text: how tall its text came out when last drawn (its lines wrapped, the
	/// gutter's 2 above and below with it), in its own units; -1: not drawn yet (hud/helpbox.lua sizes its blocks by it)
	mutable float textHeight = -1;
	/// CustomSageEngine (E225 12-11, UI-1) an edit text: how wide its text came out when last drawn, in its own units (no gutter); -1: not
	/// drawn yet (hud/helpbox.lua puts a title's hot key after it, as the help box's CommandHelpTitle does)
	mutable float textWidth = -1;
	/// CustomSageEngine (E225 12-11, UI-1: UI6-16, the playtest 12-09 issues 9 / 12) a script's: while disabled it still gets the mouse's
	/// enter and leave (not its press, click or right click; its look stays the script's): the original's help box over a grey
	/// button (Q9, Q12, E3). CSE_RA3_APT_HOVER_DISABLED_OLD=1: not used (a disabled object gets no mouse, as before)
	bool hoverDisabled = false;
	/// CustomSageEngine (E227 12-11, UI-2: the playtest 12-09 issues 13 / 18) a script's: while disabled it still gets the mouse's press,
	/// click and right click (and its enter and leave), its look staying the script's: the original's StandardCommandButton and
	/// UnitSecondaryAbilityCommandButton send OnClicked whether enabled or not (their buttons' code, E2): a building being built
	/// is grey and still right clicked to hold it (Q13 / Q14). CSE_RA3_APT_CLICK_DISABLED_OLD=1: not used (clickDisabledOn false)
	bool clickDisabled = false;
	static bool clickDisabledOn();
	/// (R7.7) a line a script drew over what an object shows (a graph's: drawLine)
	struct Line
	{
		std::vector<float> points;				///< x, y, x, y, ... in the object's coordinates: through them in turn
		uint32_t color = 0xffffffff;			///< ARGB
		float width = 1;						///< in the object's units
	};
	std::vector<Line> lines;					///< drawn over it, in their order
	/// a game image (PackedTextureImage / OnDemandTextureImage) drawn over what an object shows, centered at (x, y)
	struct Picture
	{
		std::string image;
		float x = 0, y = 0;
		float scale = 1;
		uint32_t color = 0xffffffff;
	};
	std::vector<Picture> pictures;				///< drawn over it after lines, in their order

	RA3AptObject() = default;
	RA3AptObject(RA3AptObject &&o) noexcept;
	RA3AptObject &operator=(RA3AptObject &&o) noexcept;
	RA3AptObject(const RA3AptObject &) = delete;
	RA3AptObject &operator=(const RA3AptObject &) = delete;
	~RA3AptObject();

	const Sage::Apt::Character *character_() const;

private:
	void take(RA3AptObject &o);
};

//-------------------------------------------------------------------------------------------------
/// a movie clip's timeline and display list
class RA3AptClip
{
public:
	RA3AptClip(RA3AptPlayer &player, const Sage::Apt::Screen *screen, const Sage::Apt::Character *sprite);

	/// the next frame (from the last to the first), when playing; then the clips on it
	void advance();
	/// goes to a frame (from 0) or a label, as gotoAndStop (play: gotoAndPlay); false if there is none
	bool gotoFrame(uint32_t frame, bool play = false);
	bool gotoLabel(const char *label, bool play = false);
	void play() { m_playing = true; }
	void stop() { m_playing = false; }

	uint32_t frame() const { return m_frame; }
	uint32_t frameCount() const { return m_sprite ? static_cast<uint32_t>(m_sprite->frames.size()) : 0; }
	bool playing() const { return m_playing; }
	const Sage::Apt::Screen *screen() const { return m_screen; }
	const Sage::Apt::Character *sprite() const { return m_sprite; }
	const std::map<int32_t, RA3AptObject> &objects() const { return m_objects; }
	std::map<int32_t, RA3AptObject> &objects() { return m_objects; }
	/// the object of a direct child with this instance name (case-insensitive), nullptr if none
	RA3AptObject *find(const char *name);
	/// the label of the current frame ("" if none)
	std::string label() const;

	/// whose timeline it is (an object's id; a button's record clips: the button's)
	uint32_t owner() const { return m_owner; }
	void setOwner(uint32_t id);
	/// a button's record clip: the record's matrix (between the button and the clip)
	const Sage::Apt::Matrix &ownerMatrix() const { return m_ownerMatrix; }
	void setOwnerMatrix(const Sage::Apt::Matrix &m) { m_ownerMatrix = m; }

	/// puts a character at a depth for a script (replacing what is there); nullptr if it cannot be placed
	RA3AptObject *placeDynamic(const Sage::Apt::Screen *screen, uint32_t character, const std::string &name, int32_t depth);

private:
	/// a frame's placements and removals on a display list (reuse: objects of the list before a jump, whose
	/// timelines go on when the same character is placed at the same depth)
	void apply(uint32_t frame, std::map<int32_t, RA3AptObject> &list, std::map<int32_t, RA3AptObject> *reuse);
	/// an object put at a depth of the list: its timelines, its id
	RA3AptObject &settle(std::map<int32_t, RA3AptObject> &list, int32_t depth, RA3AptObject &&o);
	/// jumps to a frame (its display list built again from the first frame) without running its code
	void jump(uint32_t frame);
	/// the frame's timeline controls, then those of the frames they go to
	void runControls(uint32_t frame);
	/// tells the scripts listening that a frame was entered
	void entered();

	RA3AptPlayer &m_player;
	const Sage::Apt::Screen *m_screen;
	const Sage::Apt::Character *m_sprite;
	std::map<int32_t, RA3AptObject> m_objects;	///< by depth
	uint32_t m_frame = 0;
	bool m_playing = true;
	uint32_t m_owner = 0;
	Sage::Apt::Matrix m_ownerMatrix;
};

//-------------------------------------------------------------------------------------------------
/// the screens shown
class RA3AptPlayer
{
public:
	RA3AptPlayer();
	~RA3AptPlayer();

	/// shows a screen (data\aptui\<file>.manifest) above the ones shown, from its first frame; false if it cannot be
	/// read (why: lastError)
	bool show(const char *file);
	/// stops showing it
	void hide(const char *file);
	void hideAll();
	/// the root timeline of a screen shown (nullptr if it is not)
	RA3AptClip *root(const char *file);
	/// its root object
	RA3AptObject *rootObject(const char *file);
	/// the screens shown, bottom to top
	std::vector<std::string> shown() const;
	bool empty() const { return m_shown.empty(); }

	/// the window the screens are in (pixels; draw sets it too)
	void setViewport(unsigned width, unsigned height);
	unsigned width() const { return m_width; }
	unsigned height() const { return m_height; }

	/// advances the timelines by this much time (at most a few frames; RA3_APT_STEP: a frame each call but the first)
	void update(double ms);
	/// draws the screens shown into a window of this size
	void draw(RA3AptCanvas &canvas, unsigned width, unsigned height);

	/// the character a placement names: an imported one where it really is; false if it cannot be found
	bool resolve(const Sage::Apt::Screen *screen, uint32_t character, const Sage::Apt::Screen *&outScreen,
	             uint32_t &outCharacter);
	/// a new timeline for a placed movie clip (at its first frame)
	std::unique_ptr<RA3AptClip> newClip(const Sage::Apt::Screen *screen, uint32_t character);

	// --- (R7.4) for the scripts ---
	/// the object with this id, nullptr if it is gone
	RA3AptObject *object(uint32_t id);
	/// the screen shown that an object is in ("" if none)
	std::string screenOf(const RA3AptObject &o);
	/// puts a movie clip exported under this name ("<screen>:<name>": exported by that screen; else by the parent's
	/// screen, or imported by it) on the display list of a movie clip; depth < 0: above everything on it (and at
	/// least 16384, above what the timeline places)
	RA3AptObject *attach(RA3AptObject &parent, const char *exportName, const char *instanceName, int32_t depth,
	                     std::string &error);
	/// (R7.7) a copy of an object (Flash's duplicateMovieClip) on its display list, at a depth (< 0: above everything
	/// on it): the same character and place, colour, image, text and lines; its timeline starts again
	RA3AptObject *duplicate(RA3AptObject &o, const char *instanceName, int32_t depth, std::string &error);
	/// takes an object that a script put there off its display list; false for one of the timeline's
	bool remove(RA3AptObject &o);
	/// (R7.6) a screen's movie in place of what is in an object (Flash's loadMovie: it keeps its name and place)
	bool loadMovie(RA3AptObject &o, const char *file, std::string &error);
	/// an object's coordinates to the window's (in a clip placed in 3D: as if it were not)
	Sage::Apt::Matrix worldMatrix(const RA3AptObject &o);
	/// (R7.7) a point of an object (its coordinates) in the window, and the other way: in 3D too; false if it is not
	/// there (behind the view, a 3D clip seen edge on)
	bool toWindow(const RA3AptObject &o, float x, float y, float &wx, float &wy);
	bool toLocal(const RA3AptObject &o, float wx, float wy, float &x, float &y);
	/// whether it, or a clip it is in, is placed in 3D
	bool in3D(const RA3AptObject &o);
	/// the rectangle (window pixels) around what an object draws; false if it draws nothing
	bool bounds(const RA3AptObject &o, float &x0, float &y0, float &x1, float &y1);
	/// (R7.7) the rectangle around what an object draws in its parent's coordinates (Flash's _x .. _height: laying
	/// things out); false if it draws nothing. Buttons count with their hit area; (R10.7) shown: as Flash's own _height,
	/// buttons count with the records they show (an invisible button, only its hit area, adds nothing)
	bool localBounds(const RA3AptObject &o, float &x0, float &y0, float &x1, float &y1, bool shown = false);
	/// whether a point of the window is inside what an object draws
	bool hitTest(const RA3AptObject &o, float x, float y);
	/// a script changes what it listens to
	void listen(RA3AptObject &o, uint32_t kinds, bool on);
	/// an edit text's text: what a script set, else its initial text ("$KEY": the game's string); style: 1 when it is
	/// drawn outlined or with a shadow
	UnicodeString text(const RA3AptObject &o, unsigned *style = nullptr) const;

	/// the mouse moved (window pixels); true if it is over the interface (what is drawn) or a button is held on it
	bool mouseMove(int x, int y);
	/// the left button went down or up; true if the interface takes it
	bool mouseButton(bool down);
	/// the wheel turned (notches); true if the interface takes it
	bool mouseWheel(int notches);
	/// (R7.6) the right button went down or up: a right click on what it went down and up over; true if the interface
	/// takes it (it is over what is drawn)
	bool mouseRightButton(bool down);
	/// what the mouse is over (an object's id, 0 if none) and what the left button is held on
	uint32_t hover() const { return m_hover; }
	uint32_t pressed() const { return m_pressed; }
	/// the events since the last call
	std::vector<RA3AptEvent> poll();
	void queue(uint32_t object, uint32_t kind, int32_t arg = 0);

	/// (RA3AptObject) ids
	void registerObject(RA3AptObject &o);
	void unregisterObject(RA3AptObject &o);
	void movedObject(RA3AptObject &o);

	const std::string &lastError() const { return m_lastError; }

	/// CustomSageEngine (E264 12-15: the user's report, the build bar's tabs in the Allies' pictures) the faction ("Allies", "Soviet",
	/// "Japan"; "": none) whose frame a clip with the factions' frames goes to when it is made (RA3AptClip's constructor)
	void setSkin(const std::string &faction) { m_skin = faction; }
	const std::string &skin() const { return m_skin; }
	bool hasGameImage(const std::string &name) { return gameImage(name) != nullptr; }

private:
	struct Shown
	{
		std::string file;
		const Sage::Apt::Screen *screen = nullptr;
		RA3AptObject root;
		double pendingMs = 0;	///< time not advanced yet
	};
	struct Mask
	{
		int32_t clipDepth = 0;
		std::vector<RA3AptCanvas::Vertex> triangles;
	};
	/// (R7.7) texts are drawn by the device's text renderer, without the masks' stencil: they keep inside the masks'
	/// rectangles (the masks over what is drawn now, their bounding boxes in the window intersected)
	struct TextClip
	{
		float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
	};
	std::vector<TextClip> m_textClips;
	void pushTextClip(RA3AptCanvas &canvas, const std::vector<RA3AptCanvas::Vertex> &triangles);
	void popTextClip(RA3AptCanvas &canvas);
	/// what is under a point
	struct Hit
	{
		uint32_t target = 0;		///< the mouse target (a button, a movie clip listened to)
		uint32_t wheel = 0;			///< the innermost movie clip listening to the wheel
		bool wheelSettled = false;
		bool content = false;		///< something drawn
	};

	Sage::Apt::Matrix stageMatrix(const Shown &s) const;
	bool hidden(const RA3AptObject &o) const;

	/// (R7.7) a clip placed in 3D: its coordinates to the window's (a projective transform: x, y, 1 to x * w, y * w, w),
	/// given its parent's (m); the perspective is the window's (its middle, focal: m_focal)
	struct Projective
	{
		double h[9];		///< row-major
		bool apply(float x, float y, float &ox, float &oy, float *w = nullptr) const;
		bool inverse(float x, float y, float &ox, float &oy) const;
	};
	Projective projection(const RA3AptObject &o, const Sage::Apt::Matrix &m) const;
	/// draws one in perspective (through a layer); false if it could not
	bool drawIn3D(RA3AptCanvas &canvas, const RA3AptObject &o, const Sage::Apt::Matrix &m, uint32_t color);
	/// the screen whose stage gives the perspective (m_focal), for an object or a screen shown
	void setPerspective(const Shown &s);
	float m_focal = 1311;		///< window pixels (the stage's 55 degrees across, scaled)
	int m_layers = 0;			///< layers being drawn (one at a time)
	bool m_rgbOverride = false;	///< active Flash Color.setRGB override on current clip subtree
	uint32_t m_rgbOverrideColor = 0;

	void drawClip(RA3AptCanvas &canvas, const RA3AptClip &clip, const Sage::Apt::Matrix &m, uint32_t color);
	void drawObject(RA3AptCanvas &canvas, const RA3AptObject &o, const Sage::Apt::Matrix &m, uint32_t color);
	/// (R7.7) the lines and images a script drew over an object
	void drawLines(RA3AptCanvas &canvas, const RA3AptObject &o, const Sage::Apt::Matrix &m, uint32_t color);
	void drawPictures(RA3AptCanvas &canvas, const RA3AptObject &o, const Sage::Apt::Matrix &m, uint32_t color);
	void drawCharacter(RA3AptCanvas &canvas, const Sage::Apt::Screen *screen, uint32_t character,
	                   const RA3AptClip *clip, const RA3AptObject *object, const Sage::Apt::Matrix &m, uint32_t color);
	/// a shape's parts (canvas null: only its triangles into maskOut)
	void drawShape(RA3AptCanvas *canvas, const Sage::Apt::Screen *screen, const Sage::Apt::Character &shape,
	               const Sage::Apt::Matrix &m, uint32_t color, std::vector<RA3AptCanvas::Vertex> *maskOut);
	/// the triangles of what an object draws (for a mask)
	void collect(const Sage::Apt::Screen *screen, uint32_t character, const RA3AptClip *clip,
	             const Sage::Apt::Matrix &m, std::vector<RA3AptCanvas::Vertex> &out, int depth);
	/// the texture an image character of a screen is in, nullptr if none
	const Sage::Asset *imageTexture(const Sage::Apt::Screen *screen, uint32_t image);

	/// (R7.6) an image of the game's (PackedTextureImage; R7.7: OnDemandTextureImage, "file:<path>" a picture file of
	/// the game's, "color:RRGGBB" a solid colour): its texture and where in it
	struct GameImage
	{
		const Sage::Asset *texture = nullptr;
		std::string file;							///< (R7.7) a picture file (u, v: 0..1)
		uint32_t solid = 0;							///< (R7.7) a solid colour (ARGB)
		float left = 0, top = 0, width = 0, height = 0;
		bool valid() const { return texture || !file.empty() || solid; }
	};
	const GameImage *gameImage(const std::string &name);
	/// draws it in a rectangle of an object's coordinates
	void drawGameImage(RA3AptCanvas &canvas, const std::string &name, const float box[4], const Sage::Apt::Matrix &m,
	                   uint32_t color);
	/// (R7.7) the rectangle an object's image or surface fills, in its own coordinates (x0, y0, x1, y1): its 100 x 100
	/// box, or what is in it (imageFits)
	void imageBox(const RA3AptObject &o, float box[4]);
	std::map<std::string, GameImage> m_gameImages;	///< (none: !valid())

	/// the mouse: what is under a point of the window
	Hit hitAt(float x, float y);
	bool hitClip(const RA3AptClip &clip, const Sage::Apt::Matrix &m, float x, float y, Hit &hit, int nesting);
	/// what of an object is under the point (its matrix to the point's coordinates)
	bool hitObject(const RA3AptObject &o, const Sage::Apt::Matrix &mo, float x, float y, Hit &hit, int nesting);
	/// whether a point is inside what a character draws (text fields: their rectangle)
	bool contains(const Sage::Apt::Screen *screen, uint32_t character, const RA3AptClip *clip, const RA3AptObject *object,
	              const Sage::Apt::Matrix &m, float x, float y, int nesting);
	bool clipContains(const RA3AptClip &clip, const Sage::Apt::Matrix &m, float x, float y, int nesting);
	/// the corners of what a character draws, into the rectangle (object: the one placed, for a button's records)
	void extent(const Sage::Apt::Screen *screen, uint32_t character, const RA3AptClip *clip, const Sage::Apt::Matrix &m,
	            float &x0, float &y0, float &x1, float &y1, bool &any, int nesting, const RA3AptObject *object = nullptr);
	bool m_shownExtent = false;	///< (R10.7) extent: buttons by the records they show, not their hit area
	/// the mouse is over this target now (0: none)
	void setHover(uint32_t target);
	/// a button's records, or a movie clip's "_up" / "_over" / "_down" frames
	void showState(uint32_t id, uint32_t state);

	std::unique_ptr<Sage::AssetDatabase> m_db;	///< the screens' streams (not the game's: a map's do not touch them)
	std::unique_ptr<Sage::Apt::Library> m_library;
	std::vector<Shown> m_shown;					///< bottom to top
	std::string m_lastError;
	std::string m_skin;							///< (E264 12-15) setSkin
	unsigned m_width = 1024, m_height = 768;
	unsigned m_updates = 0;
	unsigned m_drawn = 0;						///< frames drawn
	int m_dumpFrame = -1;						///< RA3_APT_DUMP
	bool m_dumping = false;
	bool m_step = false;						///< RA3_APT_STEP: a frame of the timelines per update
	std::vector<std::string> m_hidden;			///< RA3_APT_HIDE: instance names not drawn
	std::string m_path;							///< (dumping) the instance names down to what is drawn

	std::unordered_map<uint32_t, RA3AptObject *> m_objects;	///< by id
	uint32_t m_nextId = 1;
	std::vector<RA3AptEvent> m_events;
	int m_mouseX = -1, m_mouseY = -1;
	uint32_t m_hover = 0;
	uint32_t m_pressed = 0;
	uint32_t m_rightPressed = 0;
};
