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
// SageApt.h -- CustomSageEngine (Red Alert 3, R7.2): the movies of Red Alert 3's user interface (APT).
//
// Each screen of the interface is a stream of Apt.big (and of the patches' archives), data\aptui\<screen>.manifest:
//   AptAptData:<Screen>_apt        the movie (.apt): characters, timelines, imports and exports
//   AptConstData:<Screen>_const    its constants (.const): the strings its action code pushes by index
//   AptDatData:<Screen>_dat        where each image is (.dat, text): "<image>-><atlas>" in an atlas, "<image>=l t r b"
//                                  in a texture of its own (Texture:apt_<Screen>_<image>, l t r b: the part it uses)
//   AptGeometryData:<Screen>_<n>   the triangles and lines of a shape (.ru, text), n is the shape's geometry
//   Texture:apt_<Screen>_<n>       the atlases and the images' own textures
// The first three hold the original files after a 12-byte header (0, a pointer to the bytes, their size); the
// geometry after a 16-byte one (the same, then n).
//
// A movie is a Flash movie in EA's form (SWF's semantics, all records fixed-size and 32-bit, pointers are offsets in
// the .apt). Characters are numbered; 0 is the movie itself. A screen uses another's characters by importing them
// (the import names the other movie, whose last path part is that screen, and one of its exports); an imported
// character's slot is empty. The format notes are in tools/sage/README.md (apt.py reads the same in Python).
//
// CustomSageEngine does not run the movies' ActionScript: it reads what they draw (the frames' display lists), and Lua does
// what the scripts did (R7.4). The action code is kept as offsets into the .apt only.
//
// The same screens also come as loose files (EA's build output, as Command & Conquer 3's do, R7.8 C2): a folder per
// screen with <Screen>.apt, .const, .dat, <Screen>_geometry\<n>.ru and the atlases art\Textures\apt_<Screen>_<n>.tga
// (uncompressed or RLE true colour TGA); Library::addFolder finds them under a folder.
//
// Standard library only, like SageAssetStream.h (tested outside the engine by tools/sage/stream_test.cpp).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/SageAssetDatabase.h"

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <vector>

namespace Sage
{
namespace Apt
{

enum CharacterType : uint32_t
{
	CHARACTER_EMPTY = 0,		///< an empty slot: a character imported from another movie
	CHARACTER_SHAPE = 1,
	CHARACTER_EDITTEXT = 2,
	CHARACTER_FONT = 3,
	CHARACTER_BUTTON = 4,
	CHARACTER_SPRITE = 5,		///< a movie clip
	CHARACTER_SOUND = 6,
	CHARACTER_IMAGE = 7,
	CHARACTER_MORPH = 8,
	CHARACTER_MOVIE = 9,
	CHARACTER_STATICTEXT = 10,
	CHARACTER_NONE = 11,
	CHARACTER_VIDEO = 12,
};

enum ItemType : uint32_t
{
	ITEM_ACTION = 1,			///< the frame's action code
	ITEM_LABEL = 2,				///< a frame label
	ITEM_PLACE = 3,				///< PlaceObject2
	ITEM_REMOVE = 4,			///< RemoveObject2
	ITEM_BACKGROUND = 5,		///< the background colour
	ITEM_SOUND = 6,
	ITEM_STOPSOUND = 7,
	ITEM_INITACTION = 8,		///< a movie clip's initialisation code
};

/// PlaceObject2's flags (SWF)
enum PlaceFlags : uint32_t
{
	PLACE_MOVE = 1,				///< changes the object at the depth (without PLACE_CHARACTER: only the fields given)
	PLACE_CHARACTER = 2,		///< a new object (with PLACE_MOVE: replaces the one there)
	PLACE_MATRIX = 4,
	PLACE_COLOR = 8,
	PLACE_RATIO = 16,
	PLACE_NAME = 32,
	PLACE_CLIPDEPTH = 64,		///< a mask over the depths above it up to clipDepth
	PLACE_CLIPACTIONS = 128,
};

/// a button record's states (SWF)
enum ButtonStates : uint32_t
{
	BUTTON_UP = 1,
	BUTTON_OVER = 2,
	BUTTON_DOWN = 4,
	BUTTON_HIT = 8,
};

/// a button action's conditions (SWF's BUTTONCONDACTION; the bits above 8 are a key)
enum ButtonConditions : uint32_t
{
	BUTTON_IDLE_TO_OVER_UP = 1,
	BUTTON_OVER_UP_TO_IDLE = 2,
	BUTTON_OVER_UP_TO_OVER_DOWN = 4,
	BUTTON_OVER_DOWN_TO_OVER_UP = 8,
	BUTTON_OVER_DOWN_TO_OUT_DOWN = 16,
	BUTTON_OUT_DOWN_TO_OVER_DOWN = 32,
	BUTTON_OUT_DOWN_TO_IDLE = 64,
	BUTTON_IDLE_TO_OVER_DOWN = 128,
	BUTTON_OVER_DOWN_TO_IDLE = 256,
};

struct Rect
{
	float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};

/// x' = m00 x + m10 y + tx, y' = m01 x + m11 y + ty
struct Matrix
{
	float m00 = 1, m01 = 0, m10 = 0, m11 = 1, tx = 0, ty = 0;
};

struct Point
{
	float x = 0, y = 0;
};

/// what a frame's code does to its timeline: stop(), play(), gotoAndStop / gotoAndPlay a frame or a label; (R7.6) a
/// clip on it shown or hidden (child._visible = true / false, setProperty("child", _visible, ...)). Only what the code
/// does unconditionally at its top level (no jump can skip it, not in a function) and with a constant frame, label,
/// name and value: the rest of the code is not run (frameControls).
struct Control
{
	enum Kind
	{
		STOP,
		PLAY,
		GOTO_FRAME,		///< frame (from 0); the timeline then stops, unless a PLAY follows
		GOTO_LABEL,		///< label (the same)
		SET_VISIBLE,	///< label: the instance name of what is on the timeline; frame: 1 shown, 0 hidden
	};
	Kind kind = STOP;
	uint32_t frame = 0;
	std::string label;
};

/// a placement's event handler (onClipEvent): code is the offset of its action code in the .apt
struct ClipEvent
{
	uint32_t flags = 0;
	uint32_t key = 0;
	uint32_t code = 0;
};

struct FrameItem
{
	ItemType type = ITEM_ACTION;
	uint32_t flags = 0;				///< PLACE: PlaceFlags; LABEL: the label's flags
	int32_t depth = 0;				///< PLACE, REMOVE
	int32_t character = -1;			///< PLACE
	Matrix matrix;					///< PLACE
	uint32_t color = 0xffffffff;	///< PLACE: colour multiplier, BACKGROUND: the colour; ARGB
	uint32_t unknown = 0;			///< PLACE
	float ratio = 0;				///< PLACE
	int32_t clipDepth = -1;			///< PLACE
	std::string name;				///< PLACE: the instance name; LABEL: the label
	uint32_t frame = 0;				///< LABEL: its frame
	uint32_t sprite = 0;			///< INITACTION: the movie clip
	uint32_t code = 0;				///< ACTION, INITACTION: offset of the action code in the .apt
	std::vector<ClipEvent> clipEvents;	///< PLACE
	bool hidden = false;			///< PLACE: (R7.6) its load event hides it (this._visible = false: hidesItself)
	std::vector<std::pair<std::string, std::string>> params;	///< PLACE: (R7.7) its construct event's parameters
												///< (constructParams)
	std::vector<Control> controls;	///< ACTION: what it does to the timeline
};

struct Frame
{
	std::vector<FrameItem> items;
};

struct ButtonRecord
{
	uint32_t states = 0;			///< ButtonStates
	uint32_t character = 0;
	int32_t depth = 0;
	Matrix matrix;
	float multiply[4] = {1, 1, 1, 1};	///< colour transform (r, g, b, a)
	float add[4] = {0, 0, 0, 0};
};

struct ButtonAction
{
	uint32_t conditions = 0;		///< ButtonConditions
	uint32_t code = 0;
};

struct Character
{
	CharacterType type = CHARACTER_EMPTY;
	std::vector<Frame> frames;		///< SPRITE, and the movie (character 0)
	Rect bounds;					///< SHAPE, EDITTEXT, BUTTON
	uint32_t geometry = 0;			///< SHAPE: its AptGeometryData
	uint32_t image = 0;				///< IMAGE
	uint32_t font = 0;				///< EDITTEXT
	uint32_t align = 0;				///< EDITTEXT: 0 left, 1 right, 2 centre
	uint32_t color = 0;				///< EDITTEXT: ARGB
	float height = 0;				///< EDITTEXT: the font's height
	bool readOnly = false;			///< EDITTEXT
	bool multiline = false;			///< EDITTEXT
	bool wordWrap = false;			///< EDITTEXT
	std::string text;				///< EDITTEXT: initial text ("$KEY": a string of the game's strings); FONT: its name
	std::string variable;			///< EDITTEXT
	std::vector<uint32_t> glyphs;	///< FONT
	bool menu = false;				///< BUTTON: tracks as a menu
	std::vector<Point> vertices;	///< BUTTON: its hit area
	std::vector<uint16_t> triangles;	///< BUTTON: three vertex indices each
	std::vector<ButtonRecord> records;	///< BUTTON
	std::vector<ButtonAction> actions;	///< BUTTON
	uint32_t morphStart = 0;		///< MORPH: the shapes
	uint32_t morphEnd = 0;
	uint32_t raw[4] = {0, 0, 0, 0};	///< other types: their first fields

	/// SPRITE: the frame with this label (case-insensitive), -1 if none
	int32_t labelFrame(const char *label) const;
};

struct Import
{
	std::string movie;				///< the other movie's path ("../../common/hud/ig_libHUD")
	std::string name;				///< what it exports
	uint32_t character = 0;			///< the (empty) slot here
};

struct Export
{
	std::string name;
	uint32_t character = 0;
};

struct Constant
{
	uint32_t type = 0;				///< 1: a string
	uint32_t value = 0;
	std::string string;
};

class Movie
{
public:
	/// reads an .apt with its .const; false (and why) if they are damaged
	bool read(const uint8_t *apt, size_t aptSize, const uint8_t *constData, size_t constSize, std::string &error);

	uint32_t width = 0;				///< the stage
	uint32_t height = 0;
	uint32_t msPerFrame = 0;		///< 33: 30 frames a second
	std::vector<Character> characters;	///< [0]: the movie's own timeline (a SPRITE)
	std::vector<Import> imports;
	std::vector<Export> exports;
	std::vector<Constant> constants;
	std::vector<uint8_t> apt;		///< the .apt (the action code is read from it by offset)

	/// the character exported under this name (case-insensitive), -1 if none
	int32_t exported(const std::string &name) const;
	/// the import that fills this character's slot, nullptr if it is not one
	const Import *importOf(uint32_t character) const;
	/// one line per record, like tools/sage/apt.py dump
	std::vector<std::string> dump() const;
};

/// a shape's geometry (.ru): parts drawn in order, each with its style
struct GeometryPart
{
	enum Kind
	{
		SOLID,				///< "s s:R:G:B:A": filled triangles
		TEXTURE,			///< "s tc:R:G:B:A:image:m00:m01:m10:m11:tx:ty": textured triangles (the colour multiplies);
							///< "s tw:..." the same with the texture repeating (wrap)
		LINE,				///< "s l:width:R:G:B:A": lines
	};
	Kind kind = SOLID;
	uint32_t color = 0xffffffff;	///< ARGB
	uint32_t image = 0;				///< TEXTURE: the image character
	bool wrap = false;				///< TEXTURE: "s tw:..." (Kane's Wrath): the texture repeats; "tc" clamps it
	Matrix texture;					///< TEXTURE: shape coordinates to the atlas's pixels
	float width = 0;				///< LINE
	std::vector<Point> triangles;	///< three points each ("t x1:y1:x2:y2:x3:y3")
	std::vector<Point> lines;		///< two points each ("l x1:y1:x2:y2")
};

struct Geometry
{
	std::vector<GeometryPart> parts;

	/// the .ru text; false (and why) on a line it does not know
	bool parse(const char *text, size_t size, std::string &error);
	/// one line per part
	std::vector<std::string> dump() const;
};

/// one screen: its movie, geometry, atlases
class Screen
{
public:
	std::string name;				///< as its assets name it ("TacticalHUD")
	Movie movie;
	std::map<uint32_t, uint32_t> atlasOf;	///< .dat: image character -> its texture's number ("<image>-><atlas>": an
											///< atlas; "<image>=l t r b": a texture of its own, numbered as the image)
	std::map<uint32_t, Rect> ownRect;		///< the images with a texture of their own: the part of it they use
	std::map<uint32_t, Geometry> geometry;	///< by geometry number (AptID)
	std::map<uint32_t, const Asset *> atlases;	///< texture number -> its Texture asset
	std::vector<uint8_t> constFile;	///< the .const (kept with the .apt: tools write both)
	std::string datText;			///< the .dat
	std::map<uint32_t, std::string> geometryText;	///< the .ru files, only when keepSources (tools)

	static bool keepSources;		///< (tools/sage/stream_test.cpp: writes the files for tools/sage/apt.py)

	/// loads data\aptui\<file>.manifest (the newest version) into db and reads its assets
	bool load(AssetDatabase &db, const std::string &file, std::string &error);
	/// (R7.8 C2) reads a screen of loose files: its .apt (a path), the .const, .dat, geometry and atlases beside it.
	/// The atlases become Texture assets of the screen's own (holding a 32-bit DDS, as the streams' do), so that
	/// what draws the streams' screens draws these too
	bool loadFolder(const std::string &aptPath, std::string &error);
	/// the movie's dump, then the geometry's ("geometry <n>" and its parts), the images, the atlases and the name
	std::vector<std::string> dump() const;

private:
	/// a loose screen's atlas: its DDS (after the 12-byte header textureDDS reads) and the asset that holds it
	struct OwnTexture
	{
		std::string name;			///< "Texture:apt_<Screen>_<n>"
		std::vector<uint8_t> data;
		Asset asset = {};
	};
	std::vector<std::unique_ptr<OwnTexture>> m_ownTextures;

	/// datText's lines into atlasOf and ownRect
	void readDat();
};

/// the screens loaded so far; a character imported from another screen is found there
class Library
{
public:
	explicit Library(AssetDatabase &db) : m_db(db) {}

	/// a screen by its file name ("tacticalhud", any case), loaded the first time; nullptr if it cannot be (lastError)
	const Screen *screen(const std::string &file);
	/// (R7.8 C2) screens of loose files too: every <Screen>.apt anywhere under the folder (with its .const beside
	/// it), found by its name before the streams' screens; the first in path order when a name is there twice.
	/// Returns how many it found
	size_t addFolder(const std::string &folder);
	/// the names (as their files spell them) of the screens addFolder found, in order
	std::vector<std::string> folderScreens() const;
	/// where an imported character really is: the screen the import's movie names and the character it exports
	/// under the import's name (following imports of imports); false if it is not an import or cannot be found
	bool resolve(const Screen &from, uint32_t character, const Screen *&screen, uint32_t &resolved);
	const std::string &lastError() const { return m_lastError; }

private:
	AssetDatabase &m_db;
	std::map<std::string, std::unique_ptr<Screen>> m_screens;	///< lower-case file name; nullptr: failed
	std::map<std::string, std::string> m_folderScreens;			///< lower-case name -> its .apt (addFolder)
	std::string m_lastError;
};

/// "a/b/C" -> "c": the screen file an import's movie names
std::string screenFileOf(const std::string &moviePath);

/// (R7.8 C2) a TGA (true colour, uncompressed or RLE, 24 or 32 bits) as a DDS file of 32-bit pixels (B, G, R, A
/// bytes), its top row first; false (and why) for any other TGA
bool tgaToDDS(const std::vector<uint8_t> &tga, std::vector<uint8_t> &dds, std::string &error);

/// The timeline controls of the action code at an offset of an .apt (constants: the movie's, for the strings the code
/// pushes by index). The code is EA's form of ActionScript 1/2 bytecode: one byte per instruction, those above 0x80
/// with fixed arguments (the pointers among them aligned to 4 bytes), functions inline (tools/sage/README.md).
std::vector<Control> frameControls(const std::vector<uint8_t> &apt, const std::vector<Constant> &constants, uint32_t code);
/// (R7.6) whether the code (a placement's load event) hides what it is on: this._visible = false at its top level,
/// unconditionally (setProperty("", 7, false)), as most of the HUD's stages do until the game fills them
bool hidesItself(const std::vector<uint8_t> &apt, const std::vector<Constant> &constants, uint32_t code);
/// (R7.7) a placement's construct event: the parameters it gives the clip (name = constant: a string, a number, true
/// or false), as the components' are set (m_label = "$GUI:OK"; a RenderImage's _type and _imageMap); in order, the last
/// of a name winning; what is not such a constant (arrays, ...) is left out
std::vector<std::pair<std::string, std::string>> constructParams(const std::vector<uint8_t> &apt,
                                                                 const std::vector<Constant> &constants, uint32_t code);

/// Timeline sound & subtitle cues extracted from a briefing movie's top-level action code (*_objective_briefing,
/// *_global_briefing): function definitions on frame 0 (playSound_*) and timeline calls across frames.
struct FrameCue
{
	uint32_t frame = 0;					///< 0-based frame index
	std::vector<std::string> sounds;	///< AudioEvent / DialogEvent names ("UBriefObjective_Start", "MA02_AlliedIntel01", ...)
	std::string subtitle;				///< "$DIALOGEVENT:MA02_ALLIEDINTEL01" when setSubtitle is called
	bool showSubtitle = false;
	bool hideSubtitle = false;
};
std::vector<FrameCue> frameCues(const Movie &movie);

} // namespace Apt
} // namespace Sage
