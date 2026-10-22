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
// RA3Apt.h -- OpenCNC (Red Alert 3, R7.3): Red Alert 3's interface movies, played and drawn.
//
// A screen (Common/SageApt.h) shown here is played as Flash plays a movie: each movie clip placed on a timeline gets a
// timeline of its own (RA3AptClip) that runs at the movie's frame rate; a frame's placements and removals change its
// display list (SWF's PlaceObject2 / RemoveObject2). The movies' ActionScript is not run: of a frame's code only what
// it does to its timeline unconditionally is followed (stop(), play(), gotoAndStop / gotoAndPlay with a constant,
// Sage::Apt::frameControls); the rest is Lua's (R7.4).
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
//   RA3_APT_STEP=1     the timelines go one frame on each time they are drawn (not by the time; tests: the dump is then
//                      what tools/sage/apt.py layout gets, playing the same screens n - 1 frames)
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/SageApt.h"
#include "Common/UnicodeString.h"

#include <map>
#include <memory>
#include <string>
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
	};

	virtual ~RA3AptCanvas() {}
	/// filled triangles (three vertices each), with the texture when it is not null (its colour times the vertices')
	virtual void triangles(const Vertex *vertices, size_t count, const Sage::Asset *texture) = 0;
	/// lines (two vertices each) of a width in window pixels
	virtual void lines(const Vertex *vertices, size_t count, float width) = 0;
	/// a mask's triangles: push draws them into the stencil one level up (what is drawn after is drawn only inside
	/// them, and inside the masks below), pop takes them out again
	virtual void mask(const Vertex *vertices, size_t count, bool push) = 0;
	/// a text field's text in a rectangle of the window: font and height (in window pixels), ARGB, alignment (0 left,
	/// 1 right, 2 centre), word wrap, style (1: outlined or with a drop shadow)
	virtual void text(const UnicodeString &text, const AsciiString &font, float height, uint32_t color, float x0, float y0,
	                  float x1, float y1, unsigned align, bool wrap, unsigned style) = 0;
};

//-------------------------------------------------------------------------------------------------
class RA3AptClip;

/// what is at a depth of a timeline's display list
struct RA3AptObject
{
	const Sage::Apt::Screen *screen = nullptr;	///< whose character it is (an imported one: the screen exporting it)
	uint32_t character = 0;
	Sage::Apt::Matrix matrix;
	uint32_t color = 0xffffffff;				///< ARGB multiplier
	float ratio = 0;
	std::string name;							///< instance name
	int32_t clipDepth = -1;						///< > 0: a mask over the depths above it up to this one
	std::unique_ptr<RA3AptClip> clip;			///< a movie clip's timeline
	std::vector<std::unique_ptr<RA3AptClip>> recordClips;	///< a button's: the timelines of its records' movie clips
	uint32_t buttonStates = Sage::Apt::BUTTON_UP;	///< a button: the records it shows
	bool visible = true;
	bool textSet = false;						///< an edit text: text replaces its initial text
	UnicodeString text;

	const Sage::Apt::Character *character_() const;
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
	const std::map<int32_t, RA3AptObject> &objects() const { return m_objects; }
	std::map<int32_t, RA3AptObject> &objects() { return m_objects; }
	/// the object of a direct child with this instance name (case-insensitive), nullptr if none
	RA3AptObject *find(const char *name);

private:
	/// a frame's placements and removals on a display list (reuse: objects of the list before a jump, whose
	/// timelines go on when the same character is placed at the same depth)
	void apply(uint32_t frame, std::map<int32_t, RA3AptObject> &list, std::map<int32_t, RA3AptObject> *reuse);
	/// jumps to a frame (its display list built again from the first frame) without running its code
	void jump(uint32_t frame);
	/// the frame's timeline controls, then those of the frames they go to
	void runControls(uint32_t frame);

	RA3AptPlayer &m_player;
	const Sage::Apt::Screen *m_screen;
	const Sage::Apt::Character *m_sprite;
	std::map<int32_t, RA3AptObject> m_objects;	///< by depth
	uint32_t m_frame = 0;
	bool m_playing = true;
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
	/// the root timeline of a screen shown (nullptr if it is not)
	RA3AptClip *root(const char *file);
	bool empty() const { return m_shown.empty(); }

	/// advances the timelines by the real time since the last call (at most a few frames) and draws the screens
	/// shown into a window of this size
	void draw(RA3AptCanvas &canvas, unsigned width, unsigned height);

	/// the character a placement names: an imported one where it really is; false if it cannot be found
	bool resolve(const Sage::Apt::Screen *screen, uint32_t character, const Sage::Apt::Screen *&outScreen,
	             uint32_t &outCharacter);
	/// a new timeline for a placed movie clip (at its first frame)
	std::unique_ptr<RA3AptClip> newClip(const Sage::Apt::Screen *screen, uint32_t character);

	const std::string &lastError() const { return m_lastError; }

	/// the player of the game's interface (made when first asked for, in Red Alert 3 mode); nullptr without
	/// Red Alert 3's data
	static RA3AptPlayer *instance();

private:
	struct Shown
	{
		std::string file;
		const Sage::Apt::Screen *screen = nullptr;
		std::unique_ptr<RA3AptClip> root;
		double pendingMs = 0;	///< time not advanced yet
	};
	struct Mask
	{
		int32_t clipDepth = 0;
		std::vector<RA3AptCanvas::Vertex> triangles;
	};

	void drawClip(RA3AptCanvas &canvas, const RA3AptClip &clip, const Sage::Apt::Matrix &m, uint32_t color);
	void drawObject(RA3AptCanvas &canvas, const RA3AptObject &o, const Sage::Apt::Matrix &m, uint32_t color);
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

	std::unique_ptr<Sage::AssetDatabase> m_db;	///< the screens' streams (not the game's: a map's do not touch them)
	std::unique_ptr<Sage::Apt::Library> m_library;
	std::vector<Shown> m_shown;					///< bottom to top
	std::string m_lastError;
	unsigned long m_lastTime = 0;				///< ms
	unsigned m_drawn = 0;						///< frames drawn
	int m_dumpFrame = -1;						///< RA3_APT_DUMP
	bool m_dumping = false;
	bool m_step = false;						///< RA3_APT_STEP: a frame of the timelines per frame drawn
	std::vector<std::string> m_hidden;			///< RA3_APT_HIDE: instance names not drawn
	std::string m_path;							///< (dumping) the instance names down to what is drawn
};
