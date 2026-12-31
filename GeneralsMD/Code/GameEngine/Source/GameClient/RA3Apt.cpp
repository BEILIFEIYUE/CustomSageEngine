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

// RA3Apt.cpp -- CustomSageEngine (Red Alert 3, R7.3, R7.4): see RA3Apt.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3Apt.h"

#include "Common/GlobalData.h"
#include "Common/RA3Profile.h"
#include "Common/RA3Tutorial.h"
#include "Common/Radar.h"
#include "Common/SageAssetManager.h"
#include "GameClient/GameText.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <utility>

using namespace Sage::Apt;

namespace
{

const int MAX_NESTING = 32;		// movie clips in movie clips (a loop in the data would never end)
const int32_t DYNAMIC_DEPTH = 16384;	// attach's lowest depth when none is given (above what timelines place)
int g_creating = 0;				// newClip's nesting

Matrix compose(const Matrix &p, const Matrix &c)
{
	Matrix r;
	r.m00 = p.m00 * c.m00 + p.m10 * c.m01;
	r.m01 = p.m01 * c.m00 + p.m11 * c.m01;
	r.m10 = p.m00 * c.m10 + p.m10 * c.m11;
	r.m11 = p.m01 * c.m10 + p.m11 * c.m11;
	r.tx = p.m00 * c.tx + p.m10 * c.ty + p.tx;
	r.ty = p.m01 * c.tx + p.m11 * c.ty + p.ty;
	return r;
}

void transform(const Matrix &m, float x, float y, float &ox, float &oy)
{
	ox = m.m00 * x + m.m10 * y + m.tx;
	oy = m.m01 * x + m.m11 * y + m.ty;
}

float scaleOf(const Matrix &m)
{
	return sqrtf(fabsf(m.m00 * m.m11 - m.m01 * m.m10));
}

/// (R7.7) the matrix the other way; false if it has none (flattened to a line)
bool invert(const Matrix &m, Matrix &out)
{
	const float det = m.m00 * m.m11 - m.m01 * m.m10;
	if (det > -1e-12f && det < 1e-12f)
		return false;
	out.m00 = m.m11 / det;
	out.m01 = -m.m01 / det;
	out.m10 = -m.m10 / det;
	out.m11 = m.m00 / det;
	out.tx = -(out.m00 * m.tx + out.m10 * m.ty);
	out.ty = -(out.m01 * m.tx + out.m11 * m.ty);
	return true;
}

const float FIELD_OF_VIEW = 63.5f;	// (R7.7) degrees across the stage: the perspective of clips placed in 3D (R10.10: measured
									// against the original main menu: at 55, Flash's default, its walls end inside the window)

/// (R10.7) a placement's colour: EA's records keep Flash's colour transform as a multiply (ARGB) and, in the next
/// field, an add (ARGB, its alpha 0: Flash's tint and brightness, e.g. the slider's ticks: multiply 0, add 0x65; a tint:
/// multiply 0x65, add 0.6 of the colour). Red Alert 3 draws the pictures times the two summed (its screenshots: the
/// ticks at 0.4 of their pictures, not grey), so here too
uint32_t placeColor(const FrameItem &it)
{
	uint32_t out = 0;
	for (int shift = 0; shift < 32; shift += 8)
	{
		const uint32_t v = ((it.color >> shift) & 0xff) + ((it.unknown >> shift) & 0xff);
		out |= (v > 0xff ? 0xffu : v) << shift;
	}
	return out;
}

/// ARGB times ARGB
uint32_t multiply(uint32_t a, uint32_t b)
{
	uint32_t out = 0;
	for (int shift = 0; shift < 32; shift += 8)
	{
		const uint32_t x = (a >> shift) & 255, y = (b >> shift) & 255;
		out |= ((x * y + 127) / 255) << shift;
	}
	return out;
}

bool sameNoCase(const std::string &a, const char *b)
{
	return _stricmp(a.c_str(), b) == 0;
}

void dumpLine(const char *fmt, ...)
{
	char buf[1024];
	va_list args;
	va_start(args, fmt);
	vsnprintf(buf, sizeof(buf), fmt, args);
	va_end(args);
	fprintf(stderr, "[ra3apt] %s\n", buf);
}

/// whether a point is inside a triangle (either winding; on an edge counts)
bool inTriangle(float px, float py, float ax, float ay, float bx, float by, float cx, float cy)
{
	// (R7.6) a triangle without area (the screens' invisible placeholder shapes: one triangle of a single point) holds
	// nothing; the test below would take every point as inside it
	const float area = (bx - ax) * (cy - ay) - (cx - ax) * (by - ay);
	if (area > -1e-6f && area < 1e-6f)
		return false;
	const float d1 = (px - bx) * (ay - by) - (ax - bx) * (py - by);
	const float d2 = (px - cx) * (by - cy) - (bx - cx) * (py - cy);
	const float d3 = (px - ax) * (cy - ay) - (cx - ax) * (py - ay);
	const bool negative = d1 < 0 || d2 < 0 || d3 < 0;
	const bool positive = d1 > 0 || d2 > 0 || d3 > 0;
	return !(negative && positive);
}

/// whether a point is inside a rectangle of a character's coordinates, placed by a matrix
bool inRect(const Matrix &m, const Rect &r, float x, float y)
{
	float ax, ay, bx, by, cx, cy, dx, dy;
	transform(m, r.x0, r.y0, ax, ay);
	transform(m, r.x1, r.y0, bx, by);
	transform(m, r.x1, r.y1, cx, cy);
	transform(m, r.x0, r.y1, dx, dy);
	return inTriangle(x, y, ax, ay, bx, by, cx, cy) || inTriangle(x, y, ax, ay, cx, cy, dx, dy);
}

void grow(float x, float y, float &x0, float &y0, float &x1, float &y1, bool &any)
{
	if (!any)
	{
		x0 = x1 = x;
		y0 = y1 = y;
		any = true;
		return;
	}
	x0 = x < x0 ? x : x0;
	y0 = y < y0 ? y : y0;
	x1 = x > x1 ? x : x1;
	y1 = y > y1 ? y : y1;
}

/// the timelines a placed character has of its own: a movie clip's, a button's records' movie clips
void makeTimelines(RA3AptPlayer &player, RA3AptObject &o)
{
	const Character *ch = o.character_();
	if (ch && ch->type == CHARACTER_SPRITE && !o.clip)
		o.clip = player.newClip(o.screen, o.character);
	if (ch && ch->type == CHARACTER_BUTTON && o.recordClips.empty())
	{
		o.recordClips.resize(ch->records.size());
		for (size_t k = 0; k < ch->records.size(); ++k)
		{
			const Screen *rs = nullptr;
			uint32_t rc = 0;
			if (player.resolve(o.screen, ch->records[k].character, rs, rc) && rs->movie.characters[rc].type == CHARACTER_SPRITE)
			{
				o.recordClips[k] = player.newClip(rs, rc);
				if (o.recordClips[k])
					o.recordClips[k]->setOwnerMatrix(ch->records[k].matrix);
			}
		}
	}
}

/// an edit text's text: what a script set, else its initial text ("$KEY": a string of the game's, Red Alert 3's
/// gamestrings.csf); "&Outline" (style 1) / "&DropShadow" (style 2) at the end of the initial text: drawn so
UnicodeString textOf(const Character &ch, const RA3AptObject *o, unsigned *style)
{
	UnicodeString text;
	std::string initial = ch.text;
	if (style)
		*style = 0;
	const size_t amp = initial.rfind('&');
	if (amp != std::string::npos && sameNoCase(initial.substr(amp), "&Outline"))
	{
		if (style)
			*style = 1;
		initial.resize(amp);
	}
	else if (amp != std::string::npos && sameNoCase(initial.substr(amp), "&DropShadow"))
	{
		if (style)
			*style = 2;
		initial.resize(amp);
	}
	if (o && o->textSet)
	{
		text = o->text;
		if (style && o->textStyle)
			*style = o->textStyle;
		else if (style && o->textOutlined)
			*style = 1;
	}
	else if (!initial.empty() && initial[0] == '$' && TheGameText)
	{
		// (a key without a category is one of the interface's: "$TabMap" is APT:TABMAP; trim trailing CR/LF/whitespace)
		std::string rawKey = initial.substr(1);
		while (!rawKey.empty() && (rawKey.back() == '\r' || rawKey.back() == '\n' || rawKey.back() == ' ' || rawKey.back() == '\t'))
			rawKey.pop_back();
		const bool hasCategory = rawKey.find(':') != std::string::npos;
		std::string key = hasCategory ? rawKey : ("APT:" + rawKey);
		Bool exists = FALSE;
		text = TheGameText->fetch(key.c_str(), &exists);
		if (!exists && !hasCategory && Sage::tiberiumGame())
			text = TheGameText->fetch(("GUI:" + rawKey).c_str(), &exists);
		if (!exists)
			text.translate(AsciiString(initial.c_str()));
	}
	else
		text.translate(AsciiString(initial.c_str()));
	return text;
}

} // namespace

//-------------------------------------------------------------------------------------------------
RA3AptObject::RA3AptObject(RA3AptObject &&o) noexcept
{
	take(o);
}

//-------------------------------------------------------------------------------------------------
RA3AptObject &RA3AptObject::operator=(RA3AptObject &&o) noexcept
{
	if (this != &o)
	{
		// what was here goes (and what is on its timelines)
		if (id && player)
			player->unregisterObject(*this);
		clip.reset();
		recordClips.clear();
		take(o);
	}
	return *this;
}

//-------------------------------------------------------------------------------------------------
RA3AptObject::~RA3AptObject()
{
	if (id && player)
		player->unregisterObject(*this);
}

//-------------------------------------------------------------------------------------------------
void RA3AptObject::take(RA3AptObject &o)
{
	screen = o.screen;
	character = o.character;
	matrix = o.matrix;
	color = o.color;
	ratio = o.ratio;
	name = std::move(o.name);
	clipDepth = o.clipDepth;
	placedAt = o.placedAt;
	clip = std::move(o.clip);
	recordClips = std::move(o.recordClips);
	buttonStates = o.buttonStates;
	visible = o.visible;
	textSet = o.textSet;
	textOutlined = o.textOutlined;
	textStyle = o.textStyle;
	rgbSet = o.rgbSet;
	rgbColor = o.rgbColor;
	text = o.text;
	id = o.id;
	player = o.player;
	parent = o.parent;
	depth = o.depth;
	dynamic = o.dynamic;
	scripted = o.scripted;
	enabled = o.enabled;
	events = o.events;
	loaded = o.loaded;
	image = std::move(o.image);
	surface = std::move(o.surface);
	params = o.params;
	xrotation = o.xrotation;
	yrotation = o.yrotation;
	z = o.z;
	imageFits = o.imageFits;
	textColor = o.textColor;
	font = std::move(o.font);
	fontHeight = o.fontHeight;
	noGutter = o.noGutter;
	vcenter = o.vcenter;
	textHeight = o.textHeight;	// (E182 12-07)
	textWidth = o.textWidth;	// (E225 12-11)
	hoverDisabled = o.hoverDisabled;
	clickDisabled = o.clickDisabled;	// (E227 12-11)
	lines = std::move(o.lines);
	pictures = std::move(o.pictures);
	o.id = 0;
	if (id && player)
		player->movedObject(*this);
}

//-------------------------------------------------------------------------------------------------
const Character *RA3AptObject::character_() const
{
	if (!screen || character >= screen->movie.characters.size())
		return nullptr;
	return &screen->movie.characters[character];
}

//-------------------------------------------------------------------------------------------------
/// CustomSageEngine (E264 12-15: the user's report; the movies' data, E2) whether a clip has the factions' pictures and goes to the
/// player's by itself: its first frame is labelled with a faction and has a script (the original's: gotoAndPlay of
/// _root.GetCurrentFaction(), E1). The clips others put at a player's faction (the pause menu's, the unit profile's flag) have
/// the labels and no script there: left alone.
static bool cc3TacticalHudOn()
{
	const char *v = getenv("CSE_CC3_TACTICAL_HUD_OLD");
	return Sage::tiberiumGame() && !(v != nullptr && v[0] == '1');
}

static bool ra3SkinsItself(const Character *sprite)
{
	if (!sprite || sprite->frames.empty())
		return false;
	const bool cc3Hud = cc3TacticalHudOn();
	auto frameSkinsItself = [&](const Frame &f) -> bool
	{
		bool labelled = false, scripted = false;
		for (const FrameItem &it : f.items)
		{
			if (it.type == ITEM_LABEL)
			{
				labelled = labelled || it.name == "Allies" || it.name == "Soviet" || it.name == "Japan";
				if (cc3Hud)
					labelled = labelled || it.name == "GDI" || it.name == "NOD" || it.name == "Alien";
			}
			else if (it.type == ITEM_ACTION)
				scripted = true;
		}
		return labelled && scripted;
	};
	if (frameSkinsItself(sprite->frames[0]))
		return true;
	if (cc3Hud && sprite->frames[0].items.empty() && sprite->frames.size() > 1)
		return frameSkinsItself(sprite->frames[1]);
	return false;
}

//-------------------------------------------------------------------------------------------------
RA3AptClip::RA3AptClip(RA3AptPlayer &player, const Screen *screen, const Character *sprite) :
	m_player(player),
	m_screen(screen),
	m_sprite(sprite)
{
	apply(0, m_objects, nullptr);
	runControls(0);
	// (E264 12-15) a new instance starts at its first frame, the Allies': to the player's faction's at once, as its own script does
	// (the tabs' and sub-tabs' icons are made anew at each of their states). No skin set (no in-game interface, or
	// CSE_RA3_HUD_CLIP_SKIN_OLD=1: RA3UI.cpp, apt.skin): as before
	if (!player.skin().empty() && ra3SkinsItself(sprite))
		gotoLabel(player.skin().c_str());
}

//-------------------------------------------------------------------------------------------------
RA3AptObject *RA3AptClip::find(const char *name)
{
	for (auto &kv : m_objects)
		if (sameNoCase(kv.second.name, name))
			return &kv.second;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
std::string RA3AptClip::label() const
{
	if (!m_sprite || m_frame >= m_sprite->frames.size())
		return std::string();
	for (const FrameItem &it : m_sprite->frames[m_frame].items)
		if (it.type == ITEM_LABEL)
			return it.name;
	return std::string();
}

//-------------------------------------------------------------------------------------------------
void RA3AptClip::setOwner(uint32_t id)
{
	m_owner = id;
}

//-------------------------------------------------------------------------------------------------
RA3AptObject &RA3AptClip::settle(std::map<int32_t, RA3AptObject> &list, int32_t depth, RA3AptObject &&o)
{
	RA3AptObject &placed = list[depth];
	placed = std::move(o);
	placed.parent = this;
	placed.depth = depth;
	if (!placed.id)
		m_player.registerObject(placed);
	if (placed.clip)
		placed.clip->setOwner(placed.id);
	for (std::unique_ptr<RA3AptClip> &rc : placed.recordClips)
		if (rc)
			rc->setOwner(placed.id);
	return placed;
}

//-------------------------------------------------------------------------------------------------
void RA3AptClip::apply(uint32_t frame, std::map<int32_t, RA3AptObject> &list, std::map<int32_t, RA3AptObject> *reuse)
{
	if (!m_sprite || frame >= m_sprite->frames.size())
		return;
	for (const FrameItem &it : m_sprite->frames[frame].items)
	{
		std::map<int32_t, RA3AptObject>::iterator there = list.find(it.depth);
		if (it.type == ITEM_REMOVE)
		{
			if (there != list.end() && !there->second.dynamic && !there->second.loaded)
				list.erase(there);
			continue;
		}
		if (it.type != ITEM_PLACE)
			continue;
		if (there != list.end() && (there->second.dynamic || there->second.loaded))
			continue;	// (a script's: the timeline leaves it)
		if (!(it.flags & PLACE_CHARACTER))
		{
			// changes the object there
			if (there == list.end())
				continue;
			RA3AptObject &o = there->second;
			if ((it.flags & PLACE_MATRIX) && !o.scripted)
				o.matrix = it.matrix;
			if ((it.flags & PLACE_COLOR) && !o.scripted)
				o.color = placeColor(it);
			if (it.flags & PLACE_RATIO)
				o.ratio = it.ratio;
			if (it.flags & PLACE_NAME)
				o.name = it.name;
			if (it.flags & PLACE_CLIPDEPTH)
				o.clipDepth = it.clipDepth;
			continue;
		}
		// a character: new, or (with PLACE_MOVE) in place of the one there, keeping what is not given
		RA3AptObject o;
		const bool replaces = (it.flags & PLACE_MOVE) && there != list.end();
		o.placedAt = static_cast<int32_t>(frame);
		if (replaces)
		{
			o.matrix = there->second.matrix;
			o.color = there->second.color;
			o.ratio = there->second.ratio;
			o.name = there->second.name;
			o.clipDepth = there->second.clipDepth;
			o.placedAt = there->second.placedAt;	// (the same instance, another character)
		}
		if (it.flags & PLACE_MATRIX)
			o.matrix = it.matrix;
		if (it.flags & PLACE_COLOR)
			o.color = placeColor(it);
		if (it.flags & PLACE_RATIO)
			o.ratio = it.ratio;
		if (it.flags & PLACE_NAME)
			o.name = it.name;
		if (it.flags & PLACE_CLIPDEPTH)
			o.clipDepth = it.clipDepth;
		const Screen *s = nullptr;
		uint32_t c = 0;
		if (it.character < 0 || !m_player.resolve(m_screen, static_cast<uint32_t>(it.character), s, c))
		{
			if (there != list.end())
				list.erase(there);
			continue;
		}
		o.screen = s;
		o.character = c;
		o.params = it.params.empty() ? nullptr : &it.params;
		// the same character at the same depth (before a jump: placed by this same placement; or replaced by
		// itself): its timeline goes on, and it stays the same object for the scripts. (R7.6: a placement after the
		// depth was emptied makes a new instance, as in Flash: the one before the jump may be another's, hidden by
		// its own load event, say)
		RA3AptObject *keep = nullptr;
		std::map<int32_t, RA3AptObject>::iterator before;
		if (reuse && (before = reuse->find(it.depth)) != reuse->end() && before->second.screen == s && before->second.character == c &&
		    (before->second.placedAt < 0 || before->second.placedAt == o.placedAt))
			keep = &before->second;
		else if (replaces && there->second.screen == s && there->second.character == c)
			keep = &there->second;
		if (keep)
		{
			o.clip = std::move(keep->clip);
			o.recordClips = std::move(keep->recordClips);
			o.buttonStates = keep->buttonStates;
			o.visible = keep->visible;
			o.textSet = keep->textSet;
			o.textOutlined = keep->textOutlined;
			o.textStyle = keep->textStyle;
			o.rgbSet = keep->rgbSet;
			o.rgbColor = keep->rgbColor;
			o.text = keep->text;
			o.scripted = keep->scripted;
			o.enabled = keep->enabled;
			o.hoverDisabled = keep->hoverDisabled;	// (E225 12-11)
			o.clickDisabled = keep->clickDisabled;	// (E227 12-11)
			o.events = keep->events;
			o.image = keep->image;
			o.surface = keep->surface;
			o.xrotation = keep->xrotation;
			o.yrotation = keep->yrotation;
			o.z = keep->z;
			o.textColor = keep->textColor;
			o.font = keep->font;
			o.fontHeight = keep->fontHeight;
			o.imageFits = keep->imageFits;
			o.lines = keep->lines;
			o.pictures = keep->pictures;
			if (keep->scripted)
			{
				o.matrix = keep->matrix;
				o.color = keep->color;
			}
			o.id = keep->id;
			o.player = keep->player;
			keep->id = 0;
		}
		else
		{
			if (it.hidden)
				o.visible = false;	// (R7.6: its load event hides it)
			// (R7.7) a RenderImage clip (its construct event: _type = "RenderImage", _imageMap = an image of the
			// game's) shows that image; the game's custom renders (a _type: RenderImage, ColorSwatch, MapPreview) fill
			// what is in them (their placeholder's rectangle)
			if (o.params)
			{
				const std::string *type = nullptr, *image = nullptr;
				for (const auto &kv : *o.params)
				{
					if (kv.first == "_type")
						type = &kv.second;
					else if (kv.first == "_imageMap")
						image = &kv.second;
				}
				if (type)
					o.imageFits = true;
				if (type && image && *type == "RenderImage" && !image->empty())
					o.image = *image;
			}
		}
		makeTimelines(m_player, o);
		settle(list, it.depth, std::move(o));
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AptClip::jump(uint32_t frame)
{
	if (frame == m_frame + 1)
	{
		apply(frame, m_objects, nullptr);
		m_frame = frame;
		return;
	}
	// the display list of the frame, from the first frame; what stays at its depth keeps its timeline; what scripts
	// put there stays
	std::map<int32_t, RA3AptObject> before;
	before.swap(m_objects);
	for (std::map<int32_t, RA3AptObject>::iterator it = before.begin(); it != before.end();)
	{
		if (it->second.dynamic || it->second.loaded)
		{
			m_objects[it->first] = std::move(it->second);
			it = before.erase(it);
		}
		else
			++it;
	}
	for (uint32_t f = 0; f <= frame && f < frameCount(); ++f)
		apply(f, m_objects, &before);
	m_frame = frame;
}

//-------------------------------------------------------------------------------------------------
void RA3AptClip::runControls(uint32_t frame)
{
	// (the code of a frame gone to runs after the code that went there, as in Flash)
	std::vector<uint32_t> queue(1, frame);
	for (size_t q = 0; q < queue.size() && q < 16; ++q)
	{
		if (!m_sprite || queue[q] >= m_sprite->frames.size())
			continue;
		for (const FrameItem &it : m_sprite->frames[queue[q]].items)
		{
			if (it.type != ITEM_ACTION)
				continue;
			for (const Control &c : it.controls)
			{
				int32_t target = -1;
				switch (c.kind)
				{
					case Control::STOP:
						m_playing = false;
						break;
					case Control::PLAY:
						m_playing = true;
						break;
					case Control::GOTO_FRAME:
						target = static_cast<int32_t>(c.frame);
						break;
					case Control::GOTO_LABEL:
						target = m_sprite->labelFrame(c.label.c_str());
						break;
					case Control::SET_VISIBLE:
						// (R7.6) a clip on it shown or hidden
						if (RA3AptObject *o = find(c.label.c_str()))
							o->visible = c.frame != 0;
						break;
				}
				if (c.kind == Control::GOTO_FRAME || c.kind == Control::GOTO_LABEL)
				{
					m_playing = false;
					if (target >= 0 && static_cast<uint32_t>(target) < frameCount() && static_cast<uint32_t>(target) != m_frame)
					{
						jump(static_cast<uint32_t>(target));
						queue.push_back(static_cast<uint32_t>(target));
					}
				}
			}
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AptClip::entered()
{
	if (!m_owner)
		return;
	RA3AptObject *o = m_player.object(m_owner);
	if (o && o->clip.get() == this && (o->events & APT_EVENT_FRAME))
		m_player.queue(m_owner, APT_EVENT_FRAME, static_cast<int32_t>(m_frame));
}

//-------------------------------------------------------------------------------------------------
bool RA3AptClip::gotoFrame(uint32_t frame, bool play)
{
	if (frame >= frameCount())
		return false;
	m_playing = play;
	if (frame != m_frame)
	{
		jump(frame);
		runControls(frame);
		entered();
	}
	return true;
}

//-------------------------------------------------------------------------------------------------
bool RA3AptClip::gotoLabel(const char *label, bool play)
{
	const int32_t f = m_sprite ? m_sprite->labelFrame(label) : -1;
	return f >= 0 && gotoFrame(static_cast<uint32_t>(f), play);
}

//-------------------------------------------------------------------------------------------------
void RA3AptClip::advance()
{
	if (m_playing && frameCount() > 1)
	{
		const uint32_t next = m_frame + 1 < frameCount() ? m_frame + 1 : 0;
		jump(next);
		runControls(next);
		entered();
	}
	for (auto &kv : m_objects)
	{
		if (kv.second.clip)
			kv.second.clip->advance();
		for (std::unique_ptr<RA3AptClip> &rc : kv.second.recordClips)
			if (rc)
				rc->advance();
	}
}

//-------------------------------------------------------------------------------------------------
RA3AptObject *RA3AptClip::placeDynamic(const Screen *screen, uint32_t character, const std::string &name, int32_t depth)
{
	RA3AptObject o;
	o.screen = screen;
	o.character = character;
	o.name = name;
	o.dynamic = true;
	makeTimelines(m_player, o);
	return &settle(m_objects, depth, std::move(o));
}

//-------------------------------------------------------------------------------------------------
RA3AptPlayer::RA3AptPlayer()
{
	if (TheSageAssetManager)
	{
		m_db.reset(new Sage::AssetDatabase(TheSageAssetManager->files()));
		m_library.reset(new Library(*m_db));
		// (R7.8 C2) CSE_APT_FOLDER=<folder>: screens of loose files too (Command & Conquer 3's, EA's build output),
		// found under the folder by name before the streams' screens
		if (const char *folder = getenv("CSE_APT_FOLDER"))
			dumpLine("%u screens of loose files under %s", (unsigned)m_library->addFolder(folder), folder);
	}
	if (const char *d = getenv("RA3_APT_DUMP"))
		m_dumpFrame = atoi(d);
	m_step = getenv("RA3_APT_STEP") != nullptr;
	if (const char *hide = getenv("RA3_APT_HIDE"))
	{
		const std::string list(hide);
		for (size_t s0 = 0; s0 <= list.size();)
		{
			size_t e = list.find(',', s0);
			if (e == std::string::npos)
				e = list.size();
			if (e > s0)
				m_hidden.push_back(list.substr(s0, e - s0));
			s0 = e + 1;
		}
	}
}

//-------------------------------------------------------------------------------------------------
RA3AptPlayer::~RA3AptPlayer()
{
	m_shown.clear();	// (before the library their screens are in)
}

//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::show(const char *file)
{
	if (!m_library)
	{
		m_lastError = "no Red Alert 3 data";
		return false;
	}
	const Screen *screen = m_library->screen(file);
	if (!screen)
	{
		m_lastError = m_library->lastError();
		return false;
	}
	hide(file);
	Shown s;
	s.file = file;
	s.screen = screen;
	s.root.screen = screen;
	s.root.character = 0;
	registerObject(s.root);
	s.root.clip.reset(new RA3AptClip(*this, screen, &screen->movie.characters[0]));
	s.root.clip->setOwner(s.root.id);
	m_shown.push_back(std::move(s));
	return true;
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::hide(const char *file)
{
	for (size_t i = 0; i < m_shown.size(); ++i)
		if (_stricmp(m_shown[i].file.c_str(), file) == 0)
		{
			m_shown.erase(m_shown.begin() + i);
			return;
		}
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::hideAll()
{
	while (!m_shown.empty())
		m_shown.pop_back();
}

//-------------------------------------------------------------------------------------------------
RA3AptClip *RA3AptPlayer::root(const char *file)
{
	RA3AptObject *o = rootObject(file);
	return o ? o->clip.get() : nullptr;
}

//-------------------------------------------------------------------------------------------------
RA3AptObject *RA3AptPlayer::rootObject(const char *file)
{
	for (Shown &s : m_shown)
		if (_stricmp(s.file.c_str(), file) == 0)
			return &s.root;
	return nullptr;
}

//-------------------------------------------------------------------------------------------------
std::vector<std::string> RA3AptPlayer::shown() const
{
	std::vector<std::string> files;
	for (const Shown &s : m_shown)
		files.push_back(s.file);
	return files;
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::setViewport(unsigned width, unsigned height)
{
	m_width = width ? width : 1;
	m_height = height ? height : 1;
}

//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::resolve(const Screen *screen, uint32_t character, const Screen *&outScreen, uint32_t &outCharacter)
{
	if (!screen || character >= screen->movie.characters.size())
		return false;
	if (screen->movie.characters[character].type != CHARACTER_EMPTY)
	{
		outScreen = screen;
		outCharacter = character;
		return true;
	}
	return m_library && m_library->resolve(*screen, character, outScreen, outCharacter);
}

//-------------------------------------------------------------------------------------------------
std::unique_ptr<RA3AptClip> RA3AptPlayer::newClip(const Screen *screen, uint32_t character)
{
	std::unique_ptr<RA3AptClip> clip;
	if (g_creating >= MAX_NESTING || !screen || character >= screen->movie.characters.size())
		return clip;
	++g_creating;
	clip.reset(new RA3AptClip(*this, screen, &screen->movie.characters[character]));
	--g_creating;
	return clip;
}

//-------------------------------------------------------------------------------------------------
const Sage::Asset *RA3AptPlayer::imageTexture(const Screen *screen, uint32_t image)
{
	const Screen *s = nullptr;
	uint32_t id = 0;
	if (!resolve(screen, image, s, id))
		return nullptr;
	std::map<uint32_t, uint32_t>::const_iterator a = s->atlasOf.find(id);
	if (a == s->atlasOf.end())
		return nullptr;
	std::map<uint32_t, const Sage::Asset *>::const_iterator t = s->atlases.find(a->second);
	return t == s->atlases.end() ? nullptr : t->second;
}

//-------------------------------------------------------------------------------------------------
// objects
//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::registerObject(RA3AptObject &o)
{
	o.player = this;
	o.id = m_nextId++;
	if (m_nextId == 0)
		m_nextId = 1;
	m_objects[o.id] = &o;
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::unregisterObject(RA3AptObject &o)
{
	std::unordered_map<uint32_t, RA3AptObject *>::iterator it = m_objects.find(o.id);
	if (it != m_objects.end() && it->second == &o)
	{
		m_objects.erase(it);
		if (o.events)
			queue(o.id, APT_EVENT_GONE);
		if (m_hover == o.id)
			m_hover = 0;
		if (m_pressed == o.id)
			m_pressed = 0;
	}
	o.id = 0;
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::movedObject(RA3AptObject &o)
{
	m_objects[o.id] = &o;
}

//-------------------------------------------------------------------------------------------------
RA3AptObject *RA3AptPlayer::object(uint32_t id)
{
	std::unordered_map<uint32_t, RA3AptObject *>::iterator it = m_objects.find(id);
	return it == m_objects.end() ? nullptr : it->second;
}

//-------------------------------------------------------------------------------------------------
std::string RA3AptPlayer::screenOf(const RA3AptObject &o)
{
	const RA3AptObject *top = &o;
	for (int n = 0; top && top->parent && n < 4 * MAX_NESTING; ++n)
		top = object(top->parent->owner());
	if (top)
		for (const Shown &s : m_shown)
			if (&s.root == top)
				return s.file;
	return std::string();
}

//-------------------------------------------------------------------------------------------------
RA3AptObject *RA3AptPlayer::attach(RA3AptObject &parent, const char *exportName, const char *instanceName, int32_t depth,
                                   std::string &error)
{
	if (!parent.clip)
	{
		error = "not a movie clip";
		return nullptr;
	}
	const std::string wanted(exportName ? exportName : "");
	const Screen *from = parent.clip->screen();
	std::string name = wanted;
	const size_t colon = wanted.find(':');
	if (colon != std::string::npos)
	{
		from = m_library ? m_library->screen(wanted.substr(0, colon)) : nullptr;
		name = wanted.substr(colon + 1);
		if (!from)
		{
			error = "no screen " + wanted.substr(0, colon);
			return nullptr;
		}
	}
	const Screen *s = nullptr;
	uint32_t c = 0;
	bool found = false;
	if (from)
	{
		const int32_t e = from->movie.exported(name);
		if (e >= 0)
			found = resolve(from, static_cast<uint32_t>(e), s, c);
		for (size_t k = 0; !found && colon == std::string::npos && k < from->movie.imports.size(); ++k)
			if (_stricmp(from->movie.imports[k].name.c_str(), name.c_str()) == 0)
				found = resolve(from, from->movie.imports[k].character, s, c);
	}
	if (!found)
	{
		error = "no movie clip exported as " + wanted;
		return nullptr;
	}
	if (s->movie.characters[c].type != CHARACTER_SPRITE)
	{
		error = wanted + " is not a movie clip";
		return nullptr;
	}
	if (depth < 0)
	{
		depth = DYNAMIC_DEPTH;
		const std::map<int32_t, RA3AptObject> &objects = parent.clip->objects();
		if (!objects.empty() && objects.rbegin()->first >= depth)
			depth = objects.rbegin()->first + 1;
	}
	return parent.clip->placeDynamic(s, c, instanceName ? instanceName : "", depth);
}

//-------------------------------------------------------------------------------------------------
RA3AptObject *RA3AptPlayer::duplicate(RA3AptObject &o, const char *instanceName, int32_t depth, std::string &error)
{
	RA3AptClip *parent = o.parent;
	if (!parent)
	{
		error = "not on a movie clip's display list";
		return nullptr;
	}
	if (depth < 0)
	{
		depth = DYNAMIC_DEPTH;
		const std::map<int32_t, RA3AptObject> &objects = parent->objects();
		if (!objects.empty() && objects.rbegin()->first >= depth)
			depth = objects.rbegin()->first + 1;
	}
	if (depth == o.depth)
	{
		error = "the object is at that depth";
		return nullptr;
	}
	// (the display list is a map: the object stays where it is while the copy is put at another depth)
	RA3AptObject *made = parent->placeDynamic(o.screen, o.character, instanceName ? instanceName : "", depth);
	if (!made)
	{
		error = "not made";
		return nullptr;
	}
	made->matrix = o.matrix;
	made->color = o.color;
	made->ratio = o.ratio;
	made->visible = o.visible;
	made->enabled = o.enabled;
	made->hoverDisabled = o.hoverDisabled;	// (E225 12-11)
	made->clickDisabled = o.clickDisabled;	// (E227 12-11)
	made->params = o.params;
	made->image = o.image;
	made->surface = o.surface;
	made->imageFits = o.imageFits;
	made->textSet = o.textSet;
	made->text = o.text;
	made->textOutlined = o.textOutlined;
	made->textColor = o.textColor;
	made->font = o.font;
	made->fontHeight = o.fontHeight;
	made->noGutter = o.noGutter;
	made->vcenter = o.vcenter;
	made->xrotation = o.xrotation;
	made->yrotation = o.yrotation;
	made->z = o.z;
	made->lines = o.lines;
	made->pictures = o.pictures;
	made->scripted = true;
	return made;
}

//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::remove(RA3AptObject &o)
{
	if (!o.dynamic || !o.parent)
		return false;
	o.parent->objects().erase(o.depth);
	return true;
}

//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::loadMovie(RA3AptObject &o, const char *file, std::string &error)
{
	const Screen *s = m_library ? m_library->screen(file ? file : "") : nullptr;
	if (!s)
	{
		error = m_library ? m_library->lastError() : std::string("no Red Alert 3 data");
		return false;
	}
	o.clip.reset();
	o.recordClips.clear();
	o.screen = s;
	o.character = 0;
	o.loaded = true;
	o.clip = newClip(s, 0);
	if (o.clip)
		o.clip->setOwner(o.id);
	return o.clip != nullptr;
}

//-------------------------------------------------------------------------------------------------
const RA3AptPlayer::GameImage *RA3AptPlayer::gameImage(const std::string &name)
{
	if (name.compare(0, 8, "rauflag:") == 0 && name.size() > 8)
		return gameImage(name.substr(8));
	std::map<std::string, GameImage>::iterator it = m_gameImages.find(name);
	if (it == m_gameImages.end())
	{
		GameImage g;
		if (name.compare(0, 5, "file:") == 0 && name.size() > 5)
		{
			// (R7.7) a picture file of the game's (a map's preview): the whole of it
			g.file = name.substr(5);
			g.width = g.height = 1;
		}
		else if (name.compare(0, 6, "color:") == 0)
		{
			// (R7.7) a solid colour ("color:RRGGBB": a player's colour swatch)
			g.solid = 0xff000000u | (static_cast<uint32_t>(strtoul(name.c_str() + 6, nullptr, 16)) & 0x00ffffffu);
		}
		else
		{
			// PackedTextureImage (36 bytes): +4 its texture (a reference), +8 width, +12 height, +16 left, +20 top
			// (pixels of the texture), +24 and +28 the texture's size; (R7.7) OnDemandTextureImage the same, its
			// texture an OnDemandTexture (the device reads it from its cdata file)
			const Sage::Asset *a = SageAssetManager::findAny("PackedTextureImage", name.c_str());
			if (!a || !a->data)
				a = SageAssetManager::findAny("OnDemandTextureImage", name.c_str());
			if (a && a->data && a->size >= 32)
			{
				g.texture = a->reference(4);
				g.width = static_cast<float>(a->u32(8));
				g.height = static_cast<float>(a->u32(12));
				g.left = static_cast<float>(a->u32(16));
				g.top = static_cast<float>(a->u32(20));
			}
		}
		it = m_gameImages.insert(std::make_pair(name, g)).first;
	}
	return it->second.valid() ? &it->second : nullptr;
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::imageBox(const RA3AptObject &o, float box[4])
{
	box[0] = box[1] = 0;
	box[2] = box[3] = 100;
	if (!o.imageFits)
		return;
	float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
	bool any = false;
	extent(o.screen, o.character, o.clip.get(), Matrix(), x0, y0, x1, y1, any, 0);
	if (any && x1 > x0 && y1 > y0)
	{
		box[0] = x0, box[1] = y0, box[2] = x1, box[3] = y1;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::drawGameImage(RA3AptCanvas &canvas, const std::string &name, const float box[4], const Matrix &m,
                                 uint32_t color)
{
	const GameImage *g = gameImage(name);
	if (m_dumping)
		dumpLine("image %s \"%s\"%s", m_path.c_str(), name.c_str(), g ? "" : " (none)");
	if (!g || (color >> 24) == 0)
		return;
	RA3AptCanvas::Vertex v[4];
	const float xs[4] = {box[0], box[2], box[2], box[0]}, ys[4] = {box[1], box[1], box[3], box[3]};
	const float us[4] = {0, 1, 1, 0}, vs[4] = {0, 0, 1, 1};
	for (int k = 0; k < 4; ++k)
	{
		transform(m, xs[k], ys[k], v[k].x, v[k].y);
		v[k].u = g->left + g->width * us[k];
		v[k].v = g->top + g->height * vs[k];
		v[k].color = g->solid ? multiply(g->solid, color) : color;
	}
	const RA3AptCanvas::Vertex tri[6] = {v[0], v[1], v[2], v[0], v[2], v[3]};
	if (!g->file.empty())
		canvas.fileTriangles(tri, 6, g->file);
	else
		canvas.triangles(tri, 6, g->texture);

	// Dual RA3+RAU mode: overlay a distinct Uprising gold border and corner chevron badge on RAU faction flags
	if (name.compare(0, 8, "rauflag:") == 0)
	{
		const float x0 = box[0], y0 = box[1], x1 = box[2], y1 = box[3];
		const float w = x1 - x0, h = y1 - y0;
		if (w > 4.0f && h > 4.0f)
		{
			std::vector<RA3AptCanvas::Vertex> badge;
			badge.reserve(66);
			auto emitQuad = [&](float ax0, float ay0, float bx0, float by0,
			                    float bx1, float by1, float ax1, float ay1, uint32_t argb)
			{
				const uint32_t col = multiply(argb, color);
				RA3AptCanvas::Vertex q[4];
				transform(m, ax0, ay0, q[0].x, q[0].y);
				transform(m, bx0, by0, q[1].x, q[1].y);
				transform(m, bx1, by1, q[2].x, q[2].y);
				transform(m, ax1, ay1, q[3].x, q[3].y);
				for (int i = 0; i < 4; ++i)
				{
					q[i].u = q[i].v = 0.0f;
					q[i].color = col;
				}
				const int idx[6] = {0, 1, 2, 0, 2, 3};
				for (int i = 0; i < 6; ++i)
					badge.push_back(q[idx[i]]);
			};
			auto emitRect = [&](float rx0, float ry0, float rx1, float ry1, uint32_t argb)
			{
				emitQuad(rx0, ry0, rx1, ry0, rx1, ry1, rx0, ry1, argb);
			};
			const float bt = std::max(1.0f, std::min(w, h) * 0.055f);
			const uint32_t gold = 0xFFFFB81Cu;
			const uint32_t brightGold = 0xFFFFE066u;
			const uint32_t badgeBg = 0xEB220804u;
			// Outer gold frame around the flag
			emitRect(x0, y0, x1, y0 + bt, gold);
			emitRect(x0, y1 - bt, x1, y1, gold);
			emitRect(x0, y0 + bt, x0 + bt, y1 - bt, gold);
			emitRect(x1 - bt, y0 + bt, x1, y1 - bt, gold);
			// Bottom-right dark crimson badge plate + gold rim
			const float bw = w * 0.42f, bh = h * 0.44f;
			const float bx0 = x1 - bw, by0 = y1 - bh;
			emitRect(bx0, by0, x1, y1, badgeBg);
			emitRect(bx0, by0, x1, by0 + bt * 0.85f, brightGold);
			emitRect(bx0, by0, bx0 + bt * 0.85f, y1, brightGold);
			// Rising double-chevron Uprising emblem inside the corner plate
			const float cx = bx0 + bw * 0.52f;
			const float arm = bw * 0.28f;
			const float dy = bh * 0.19f;
			const float th = std::max(1.0f, bh * 0.14f);
			for (int c = 0; c < 2; ++c)
			{
				const float topY = by0 + bh * (c == 0 ? 0.20f : 0.48f);
				emitQuad(cx - arm, topY + dy, cx, topY, cx, topY + th, cx - arm, topY + dy + th, brightGold);
				emitQuad(cx, topY, cx + arm, topY + dy, cx + arm, topY + dy + th, cx, topY + th, brightGold);
			}
			canvas.triangles(badge.data(), badge.size(), nullptr);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/// (R9.2) a screen's stage: its movie's size, but the front end's few screens made 1280 x 720 (the network lobby, the
/// credits, the old main menu, the battlecast's) are laid out as all its others, on 1365 x 768 (their title bar, panels
/// and lower button bar where the others have them: as 1280 x 720, the lobby's buttons were cut off at the bottom)
static void stageSize(const std::string &file, const Sage::Apt::Screen *screen, float &w, float &h)
{
	w = screen && screen->movie.width ? static_cast<float>(screen->movie.width) : 1024.0f;
	h = screen && screen->movie.height ? static_cast<float>(screen->movie.height) : 768.0f;
	if (w == 1280.0f && h == 720.0f)
	{
		std::string name = file;
		for (char &c : name)
			c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
		const size_t slash = name.find_last_of("\\/");
		if (slash != std::string::npos)
			name = name.substr(slash + 1);
		if (name.compare(0, 4, "fem_") == 0 || name.compare(0, 4, "feg_") == 0)
		{
			w = 1365.0f;
			h = 768.0f;
		}
	}
}

Matrix RA3AptPlayer::stageMatrix(const Shown &s) const
{
	float stageW, stageH;
	stageSize(s.file, s.screen, stageW, stageH);
	const float scale = m_width / stageW < m_height / stageH ? m_width / stageW : m_height / stageH;
	Matrix m;
	m.m00 = m.m11 = scale;
	m.tx = (m_width - stageW * scale) * 0.5f;
	m.ty = (m_height - stageH * scale) * 0.5f;
	return m;
}

//-------------------------------------------------------------------------------------------------
// (R7.7) clips placed in 3D
//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::setPerspective(const Shown &s)
{
	// the stage's width seen at FIELD_OF_VIEW degrees, from its middle (the window's: the stage is centred in it)
	float stageW, stageH;
	stageSize(s.file, s.screen, stageW, stageH);
	m_focal = stageW * 0.5f / tanf(FIELD_OF_VIEW * 0.5f * 3.14159265f / 180.0f) * stageMatrix(s).m00;
}

bool RA3AptPlayer::Projective::apply(float x, float y, float &ox, float &oy, float *w) const
{
	const double X = h[0] * x + h[1] * y + h[2], Y = h[3] * x + h[4] * y + h[5], W = h[6] * x + h[7] * y + h[8];
	if (W < 0.02)
		return false;	// (behind the view, or nearly)
	ox = static_cast<float>(X / W);
	oy = static_cast<float>(Y / W);
	if (w)
		*w = static_cast<float>(W);
	return true;
}

bool RA3AptPlayer::Projective::inverse(float x, float y, float &ox, float &oy) const
{
	// the inverse matrix's rows times (x, y, 1)
	const double a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], k = h[7], l = h[8];
	const double A = e * l - f * k, B = c * k - b * l, C = b * f - c * e;
	const double D = f * g - d * l, E = a * l - c * g, F = c * d - a * f;
	const double G = d * k - e * g, H = b * g - a * k, I = a * e - b * d;
	const double det = a * A + b * D + c * G;
	if (det > -1e-12 && det < 1e-12)
		return false;
	const double X = A * x + B * y + C, Y = D * x + E * y + F, W = G * x + H * y + I;
	if (W > -1e-12 && W < 1e-12)
		return false;
	ox = static_cast<float>(X / W);
	oy = static_cast<float>(Y / W);
	// (a point of its plane behind the view is not on it)
	float px, py;
	return apply(ox, oy, px, py);
}

RA3AptPlayer::Projective RA3AptPlayer::projection(const RA3AptObject &o, const Matrix &m) const
{
	// its own coordinates (x, y) placed in its parent's 3D space: its matrix's scale and rotation, then turned about
	// x, then y (as Flash: rotationX, rotationY), then moved (its x, y and z); z goes away from the view
	const double rx = o.xrotation * 3.14159265358979 / 180.0, ry = o.yrotation * 3.14159265358979 / 180.0;
	const double sx = sin(rx), cx = cos(rx), sy = sin(ry), cy = cos(ry);
	const Matrix &a = o.matrix;
	// P = (x, y, 1) times these rows
	const double px[3] = {a.m00 * cy + a.m01 * sx * sy, a.m10 * cy + a.m11 * sx * sy, a.tx};
	const double py[3] = {a.m01 * cx, a.m11 * cx, a.ty};
	const double pz[3] = {-a.m00 * sy + a.m01 * sx * cy, -a.m10 * sy + a.m11 * sx * cy, o.z};
	// into the window (its parent's matrix; depths at its scale), seen from its middle at the focal distance
	const double sm = scaleOf(m), focal = m_focal > 1 ? m_focal : 1;
	const double mx = m_width * 0.5, my = m_height * 0.5;
	Projective r;
	for (int k = 0; k < 3; ++k)
	{
		const double qx = m.m00 * px[k] + m.m10 * py[k] + (k == 2 ? m.tx : 0);
		const double qy = m.m01 * px[k] + m.m11 * py[k] + (k == 2 ? m.ty : 0);
		const double qz = sm * pz[k] / focal;
		r.h[k] = qx + mx * qz;
		r.h[3 + k] = qy + my * qz;
		r.h[6 + k] = qz + (k == 2 ? 1 : 0);
	}
	return r;
}

bool RA3AptPlayer::drawIn3D(RA3AptCanvas &canvas, const RA3AptObject &o, const Matrix &m, uint32_t color)
{
	if (m_layers > 0)
		return false;	// (in one already: drawn flat in it)
	// what it draws, in its own coordinates
	float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
	bool any = false;
	if (!o.image.empty() || !o.surface.empty())
	{
		float box[4];
		imageBox(o, box);
		x0 = box[0], y0 = box[1], x1 = box[2], y1 = box[3];
		any = true;
	}
	else
		extent(o.screen, o.character, o.clip.get(), Matrix(), x0, y0, x1, y1, any, 0);
	if (!any || x1 <= x0 || y1 <= y0 || (color >> 24) == 0)
		return true;
	const Projective p = projection(o, m);
	// (R10.7) the part in front of the view: the rectangle cut where its perspective (W, linear in x and y) comes near
	// the view (the main menu's floor, laid flat, reaches out behind it; that part was not drawn, and with it the floor)
	const double closest = 0.05;
	const float xs[4] = {x0, x1, x1, x0}, ys[4] = {y0, y0, y1, y1};
	std::vector<std::pair<float, float>> cut;
	for (int k = 0; k < 4; ++k)
	{
		const int n = (k + 1) % 4;
		const double wa = p.h[6] * xs[k] + p.h[7] * ys[k] + p.h[8] - closest;
		const double wb = p.h[6] * xs[n] + p.h[7] * ys[n] + p.h[8] - closest;
		if (wa >= 0)
			cut.push_back(std::make_pair(xs[k], ys[k]));
		if ((wa >= 0) != (wb >= 0))
		{
			const double t = wa / (wa - wb);
			cut.push_back(std::make_pair(static_cast<float>(xs[k] + (xs[n] - xs[k]) * t), static_cast<float>(ys[k] + (ys[n] - ys[k]) * t)));
		}
	}
	if (cut.size() < 3)
		return true;	// (all behind the view)
	std::vector<RA3AptCanvas::Vertex> corners(cut.size());
	for (size_t k = 0; k < cut.size(); ++k)
		if (!p.apply(cut[k].first, cut[k].second, corners[k].x, corners[k].y, &corners[k].w))
			return true;
	// drawn flat into a picture of the window's size, at about its scale in the window
	float scale = scaleOf(m) * scaleOf(o.matrix);
	const float room = static_cast<float>(m_width < m_height ? m_width : m_height) > 4 ? 2.0f : 0.0f;
	if ((x1 - x0) * scale > m_width - room)
		scale = (m_width - room) / (x1 - x0);
	if ((y1 - y0) * scale > m_height - room)
		scale = (m_height - room) / (y1 - y0);
	if (scale <= 0)
		return true;
	Matrix flat;
	flat.m00 = flat.m11 = scale;
	flat.tx = 1 - x0 * scale;
	flat.ty = 1 - y0 * scale;
	// CustomSageEngine: the picture's origin moves by whole pixels only (up to one further in, where there is room). x0 / y0 are those of
	// what is drawn now: the light running along a chosen item of the main menu moves them a part of a pixel each frame, and
	// the text, drawn on whole pixels, was rounded differently from frame to frame: it shook
	if ((x1 - x0) * scale + room + 1 <= m_width)
		flat.tx = ceilf(flat.tx);
	if ((y1 - y0) * scale + room + 1 <= m_height)
		flat.ty = ceilf(flat.ty);
	if (!canvas.beginLayer())
		return false;
	if (m_dumping)
		dumpLine("3d %s rot %g %g z %g corners %.1f,%.1f %.1f,%.1f %.1f,%.1f %.1f,%.1f", m_path.c_str(),
		         static_cast<double>(o.xrotation), static_cast<double>(o.yrotation), static_cast<double>(o.z),
		         corners[0].x, corners[0].y, corners[1].x, corners[1].y, corners[2].x, corners[2].y, corners[3].x, corners[3].y);
	++m_layers;
	drawObject(canvas, o, flat, 0xffffffff);
	--m_layers;
	for (size_t k = 0; k < cut.size(); ++k)
	{
		transform(flat, cut[k].first, cut[k].second, corners[k].u, corners[k].v);
		corners[k].color = color;
	}
	canvas.endLayer(corners.data(), corners.size(), color);
	return true;
}

namespace
{
/// (R7.7) from an object up to its screen's root: each step's matrix (its own, a button record's), the object
struct ChainStep
{
	const RA3AptObject *object;	///< nullptr: a button record's matrix
	Matrix matrix;
};
}

static bool chainOf(RA3AptPlayer &player, const RA3AptObject &o, std::vector<ChainStep> &steps)
{
	const RA3AptObject *at = &o;
	steps.push_back(ChainStep{at, at->matrix});
	for (int n = 0; at->parent && n < 4 * MAX_NESTING; ++n)
	{
		const RA3AptClip *clip = at->parent;
		const RA3AptObject *owner = player.object(clip->owner());
		if (!owner)
			return false;
		if (owner->clip.get() != clip)
			steps.push_back(ChainStep{nullptr, clip->ownerMatrix()});
		steps.push_back(ChainStep{owner, owner->matrix});
		at = owner;
	}
	return true;
}

bool RA3AptPlayer::in3D(const RA3AptObject &o)
{
	std::vector<ChainStep> steps;
	if (!chainOf(*this, o, steps))
		return false;
	for (size_t k = 0; k + 1 < steps.size(); ++k)
		if (steps[k].object && steps[k].object->in3D())
			return true;
	return false;
}

bool RA3AptPlayer::toWindow(const RA3AptObject &o, float x, float y, float &wx, float &wy)
{
	std::vector<ChainStep> steps;
	if (!chainOf(*this, o, steps))
		return false;
	const Shown *shown = nullptr;
	for (const Shown &s : m_shown)
		if (&s.root == steps.back().object)
			shown = &s;
	Matrix above = shown ? stageMatrix(*shown) : Matrix();
	if (shown)
		setPerspective(*shown);
	// down from the root: the outermost clip placed in 3D (others in it are drawn flat in it)
	size_t k = steps.size();
	while (k-- > 0)
	{
		const ChainStep &st = steps[k];
		if (st.object && st.object->in3D() && k + 1 < steps.size())
		{
			Matrix below;
			for (size_t j = k; j-- > 0;)
				below = compose(below, steps[j].matrix);
			float lx, ly;
			transform(below, x, y, lx, ly);
			return projection(*st.object, above).apply(lx, ly, wx, wy);
		}
		above = compose(above, st.matrix);
	}
	transform(above, x, y, wx, wy);
	return true;
}

bool RA3AptPlayer::toLocal(const RA3AptObject &o, float wx, float wy, float &x, float &y)
{
	std::vector<ChainStep> steps;
	if (!chainOf(*this, o, steps))
		return false;
	const Shown *shown = nullptr;
	for (const Shown &s : m_shown)
		if (&s.root == steps.back().object)
			shown = &s;
	Matrix above = shown ? stageMatrix(*shown) : Matrix();
	if (shown)
		setPerspective(*shown);
	size_t k = steps.size();
	while (k-- > 0)
	{
		const ChainStep &st = steps[k];
		if (st.object && st.object->in3D() && k + 1 < steps.size())
		{
			float lx, ly;
			if (!projection(*st.object, above).inverse(wx, wy, lx, ly))
				return false;
			Matrix below, back;
			for (size_t j = k; j-- > 0;)
				below = compose(below, steps[j].matrix);
			if (!invert(below, back))
				return false;
			transform(back, lx, ly, x, y);
			return true;
		}
		above = compose(above, st.matrix);
	}
	Matrix back;
	if (!invert(above, back))
		return false;
	transform(back, wx, wy, x, y);
	return true;
}

//-------------------------------------------------------------------------------------------------
Matrix RA3AptPlayer::worldMatrix(const RA3AptObject &o)
{
	Matrix m = o.matrix;
	const RA3AptObject *at = &o;
	for (int n = 0; at->parent && n < 4 * MAX_NESTING; ++n)
	{
		const RA3AptClip *clip = at->parent;
		const RA3AptObject *owner = object(clip->owner());
		if (!owner)
			return m;
		if (owner->clip.get() != clip)
			m = compose(clip->ownerMatrix(), m);	// (a button's record clip)
		m = compose(owner->matrix, m);
		at = owner;
	}
	for (const Shown &s : m_shown)
		if (&s.root == at)
			return compose(stageMatrix(s), m);
	return m;
}

//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::bounds(const RA3AptObject &o, float &x0, float &y0, float &x1, float &y1)
{
	bool any = false;
	x0 = y0 = x1 = y1 = 0;
	if (!in3D(o))
	{
		const Matrix m = worldMatrix(o);
		if (!o.image.empty() || !o.surface.empty())
		{
			float box[4];
			imageBox(o, box);
			const float xs[4] = {box[0], box[2], box[2], box[0]}, ys[4] = {box[1], box[1], box[3], box[3]};
			for (int k = 0; k < 4; ++k)
			{
				float px, py;
				transform(m, xs[k], ys[k], px, py);
				grow(px, py, x0, y0, x1, y1, any);
			}
			return any;
		}
		extent(o.screen, o.character, o.clip.get(), m, x0, y0, x1, y1, any, 0);
		return any;
	}
	// (R7.7) in a clip placed in 3D: its own rectangle's corners into the window
	float lx0 = 0, ly0 = 0, lx1 = 0, ly1 = 0;
	bool local = false;
	if (!o.image.empty() || !o.surface.empty())
	{
		float box[4];
		imageBox(o, box);
		lx0 = box[0], ly0 = box[1], lx1 = box[2], ly1 = box[3];
		local = true;
	}
	else
		extent(o.screen, o.character, o.clip.get(), Matrix(), lx0, ly0, lx1, ly1, local, 0);
	if (!local)
		return false;
	const float xs[4] = {lx0, lx1, lx1, lx0}, ys[4] = {ly0, ly0, ly1, ly1};
	for (int k = 0; k < 4; ++k)
	{
		float px, py;
		if (toWindow(o, xs[k], ys[k], px, py))
			grow(px, py, x0, y0, x1, y1, any);
	}
	return any;
}

//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::localBounds(const RA3AptObject &o, float &x0, float &y0, float &x1, float &y1, bool shown)
{
	bool any = false;
	x0 = y0 = x1 = y1 = 0;
	if (!o.image.empty() || !o.surface.empty())
	{
		float box[4];
		imageBox(o, box);
		const float xs[4] = {box[0], box[2], box[2], box[0]}, ys[4] = {box[1], box[1], box[3], box[3]};
		for (int k = 0; k < 4; ++k)
		{
			float px, py;
			transform(o.matrix, xs[k], ys[k], px, py);
			grow(px, py, x0, y0, x1, y1, any);
		}
		return any;
	}
	m_shownExtent = shown;
	extent(o.screen, o.character, o.clip.get(), o.matrix, x0, y0, x1, y1, any, 0, &o);
	m_shownExtent = false;
	return any;
}

//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::hitTest(const RA3AptObject &o, float x, float y)
{
	if (!in3D(o))
		return contains(o.screen, o.character, o.clip.get(), &o, worldMatrix(o), x, y, 0);
	float lx, ly;
	return toLocal(o, x, y, lx, ly) && contains(o.screen, o.character, o.clip.get(), &o, Matrix(), lx, ly, 0);
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::listen(RA3AptObject &o, uint32_t kinds, bool on)
{
	if (on)
		o.events |= kinds;
	else
		o.events &= ~kinds;
	if (!(o.events & APT_MOUSE_TARGET) && m_hover == o.id && !m_pressed)
		m_hover = 0;
}

//-------------------------------------------------------------------------------------------------
UnicodeString RA3AptPlayer::text(const RA3AptObject &o, unsigned *style) const
{
	const Character *ch = o.character_();
	if (style)
		*style = 0;
	if (!ch || ch->type != CHARACTER_EDITTEXT)
		return UnicodeString();
	return textOf(*ch, &o, style);
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::queue(uint32_t object, uint32_t kind, int32_t arg)
{
	if (m_events.size() >= 4096)
		return;	// (nobody takes them)
	RA3AptEvent e;
	e.object = object;
	e.kind = kind;
	e.arg = arg;
	m_events.push_back(e);
}

//-------------------------------------------------------------------------------------------------
std::vector<RA3AptEvent> RA3AptPlayer::poll()
{
	std::vector<RA3AptEvent> events;
	events.swap(m_events);
	return events;
}

//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::hidden(const RA3AptObject &o) const
{
	if (o.name.empty())
		return false;
	for (const std::string &h : m_hidden)
		if (sameNoCase(o.name, h.c_str()))
			return true;
	return false;
}

//-------------------------------------------------------------------------------------------------
// the mouse
//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::clipContains(const RA3AptClip &clip, const Matrix &m, float x, float y, int nesting)
{
	if (nesting > MAX_NESTING)
		return false;
	const std::map<int32_t, RA3AptObject> &objects = clip.objects();
	for (std::map<int32_t, RA3AptObject>::const_reverse_iterator it = objects.rbegin(); it != objects.rend(); ++it)
	{
		const RA3AptObject &o = it->second;
		if (!o.visible || hidden(o) || o.clipDepth > 0)
			continue;
		Matrix mo = compose(m, o.matrix);
		float px = x, py = y;
		const bool flat3D = o.in3D() && m_layers == 0;	// (R7.7: its own coordinates)
		if (flat3D)
		{
			if (!projection(o, m).inverse(x, y, px, py))
				continue;
			mo = Matrix();
			++m_layers;
		}
		const bool inside = contains(o.screen, o.character, o.clip.get(), &o, mo, px, py, nesting + 1);
		if (flat3D)
			--m_layers;
		if (!inside)
			continue;
		// inside the masks over it?
		bool outside = false;
		for (const auto &kv : objects)
		{
			const RA3AptObject &mask = kv.second;
			if (kv.first >= it->first)
				break;
			if (mask.clipDepth >= it->first && mask.visible && !hidden(mask)
			    && !contains(mask.screen, mask.character, mask.clip.get(), &mask, compose(m, mask.matrix), x, y, nesting + 1))
				outside = true;
		}
		if (!outside)
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::contains(const Screen *screen, uint32_t character, const RA3AptClip *clip, const RA3AptObject *object,
                            const Matrix &m, float x, float y, int nesting)
{
	if (object && (!object->image.empty() || !object->surface.empty()))
	{
		float b[4];
		imageBox(*object, b);
		Rect box;
		box.x0 = b[0], box.y0 = b[1], box.x1 = b[2], box.y1 = b[3];
		return inRect(m, box, x, y);
	}
	if (!screen || character >= screen->movie.characters.size() || nesting > MAX_NESTING)
		return false;
	const Character &ch = screen->movie.characters[character];
	switch (ch.type)
	{
		case CHARACTER_SHAPE:
		{
			std::map<uint32_t, Geometry>::const_iterator g = screen->geometry.find(ch.geometry);
			if (g == screen->geometry.end())
				return false;
			for (const GeometryPart &part : g->second.parts)
			{
				if (part.kind == GeometryPart::LINE)
					continue;
				for (size_t k = 0; k + 2 < part.triangles.size(); k += 3)
				{
					float ax, ay, bx, by, cx, cy;
					transform(m, part.triangles[k].x, part.triangles[k].y, ax, ay);
					transform(m, part.triangles[k + 1].x, part.triangles[k + 1].y, bx, by);
					transform(m, part.triangles[k + 2].x, part.triangles[k + 2].y, cx, cy);
					if (inTriangle(x, y, ax, ay, bx, by, cx, cy))
						return true;
				}
			}
			return false;
		}
		case CHARACTER_EDITTEXT:
			return inRect(m, ch.bounds, x, y);
		case CHARACTER_BUTTON:
		{
			// its hit area; without one, its hit records
			for (size_t k = 0; k + 2 < ch.triangles.size(); k += 3)
			{
				const uint16_t a = ch.triangles[k], b = ch.triangles[k + 1], c = ch.triangles[k + 2];
				if (a >= ch.vertices.size() || b >= ch.vertices.size() || c >= ch.vertices.size())
					continue;
				float ax, ay, bx, by, cx, cy;
				transform(m, ch.vertices[a].x, ch.vertices[a].y, ax, ay);
				transform(m, ch.vertices[b].x, ch.vertices[b].y, bx, by);
				transform(m, ch.vertices[c].x, ch.vertices[c].y, cx, cy);
				if (inTriangle(x, y, ax, ay, bx, by, cx, cy))
					return true;
			}
			if (!ch.triangles.empty())
				return false;
			for (size_t k = 0; k < ch.records.size(); ++k)
			{
				const ButtonRecord &rec = ch.records[k];
				const Screen *rs = nullptr;
				uint32_t rc = 0;
				if (!(rec.states & BUTTON_HIT) || !resolve(screen, rec.character, rs, rc))
					continue;
				const RA3AptClip *recordClip = object && k < object->recordClips.size() ? object->recordClips[k].get() : nullptr;
				if (contains(rs, rc, recordClip, nullptr, compose(m, rec.matrix), x, y, nesting + 1))
					return true;
			}
			return false;
		}
		case CHARACTER_SPRITE:
		case CHARACTER_MOVIE:
			return clip && clipContains(*clip, m, x, y, nesting);
		default:
			return false;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::extent(const Screen *screen, uint32_t character, const RA3AptClip *clip, const Matrix &m, float &x0,
                          float &y0, float &x1, float &y1, bool &any, int nesting, const RA3AptObject *object)
{
	if (!screen || character >= screen->movie.characters.size() || nesting > MAX_NESTING)
		return;
	const Character &ch = screen->movie.characters[character];
	float px, py;
	if (ch.type == CHARACTER_BUTTON && m_shownExtent)
	{
		// (R10.7) as Flash: what the button shows now (its hit area is not drawn)
		const uint32_t states = object ? object->buttonStates : BUTTON_UP;
		for (size_t k = 0; k < ch.records.size(); ++k)
		{
			const ButtonRecord &rec = ch.records[k];
			const Screen *rs = nullptr;
			uint32_t rc = 0;
			if (!(rec.states & states) || !resolve(screen, rec.character, rs, rc))
				continue;
			const RA3AptClip *recordClip = object && k < object->recordClips.size() ? object->recordClips[k].get() : nullptr;
			extent(rs, rc, recordClip, compose(m, rec.matrix), x0, y0, x1, y1, any, nesting + 1);
		}
		return;
	}
	switch (ch.type)
	{
		case CHARACTER_SHAPE:
		case CHARACTER_EDITTEXT:
		case CHARACTER_BUTTON:
		{
			const Rect &r = ch.bounds;
			transform(m, r.x0, r.y0, px, py);
			grow(px, py, x0, y0, x1, y1, any);
			transform(m, r.x1, r.y0, px, py);
			grow(px, py, x0, y0, x1, y1, any);
			transform(m, r.x0, r.y1, px, py);
			grow(px, py, x0, y0, x1, y1, any);
			transform(m, r.x1, r.y1, px, py);
			grow(px, py, x0, y0, x1, y1, any);
			break;
		}
		case CHARACTER_SPRITE:
		case CHARACTER_MOVIE:
			if (clip)
				for (const auto &kv : clip->objects())
					if (kv.second.visible && !hidden(kv.second) && kv.second.clipDepth <= 0)
						extent(kv.second.screen, kv.second.character, kv.second.clip.get(), compose(m, kv.second.matrix), x0,
						       y0, x1, y1, any, nesting + 1, &kv.second);
			break;
		default:
			break;
	}
}

//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::hitClip(const RA3AptClip &clip, const Matrix &m, float x, float y, Hit &hit, int nesting)
{
	if (nesting > MAX_NESTING)
		return false;
	const std::map<int32_t, RA3AptObject> &objects = clip.objects();
	for (std::map<int32_t, RA3AptObject>::const_reverse_iterator it = objects.rbegin(); it != objects.rend(); ++it)
	{
		const RA3AptObject &o = it->second;
		if (!o.visible || hidden(o) || o.clipDepth > 0)
			continue;
		const Character *ch = o.character_();
		if (!ch)
			continue;
		// outside a mask over it: nothing of it is under the mouse
		bool outside = false;
		for (const auto &kv : objects)
		{
			const RA3AptObject &mask = kv.second;
			if (kv.first >= it->first)
				break;
			if (mask.clipDepth >= it->first && mask.visible && !hidden(mask)
			    && !contains(mask.screen, mask.character, mask.clip.get(), &mask, compose(m, mask.matrix), x, y, nesting + 1))
				outside = true;
		}
		if (outside)
			continue;
		// (R7.7) placed in 3D: the point in its own coordinates (what is in it is flat there)
		if (o.in3D() && m_layers == 0)
		{
			float px, py;
			if (!projection(o, m).inverse(x, y, px, py))
				continue;
			++m_layers;
			const bool found = hitObject(o, Matrix(), px, py, hit, nesting);
			--m_layers;
			if (found)
				return true;
			continue;
		}
		if (hitObject(o, compose(m, o.matrix), x, y, hit, nesting))
			return true;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (E225 12-11, UI-1: UI6-16, the playtest 12-09 issues 9 / 12) whether the mouse finds an object: enabled, or disabled but
// marked hoverDisabled by its script (its enter and leave only: mouseButton / mouseRightButton press and click nothing disabled).
// CSE_RA3_APT_HOVER_DISABLED_OLD=1: enabled only, as before
static bool ra3HoverDisabledOn()
{
	static const bool old = getenv("CSE_RA3_APT_HOVER_DISABLED_OLD") && getenv("CSE_RA3_APT_HOVER_DISABLED_OLD")[0] == '1';
	return !old;
}

static bool ra3MouseOn(const RA3AptObject &o)
{
	if (!o.enabled && o.clickDisabled && RA3AptObject::clickDisabledOn())
		return true;	// (E227 12-11)
	return o.enabled || (o.hoverDisabled && ra3HoverDisabledOn());
}

//-------------------------------------------------------------------------------------------------
// CustomSageEngine (E227 12-11, UI-2: the playtest 12-09 issues 13 / 18) a disabled object marked clickDisabled by its script: found by the
// mouse and pressed, clicked, right clicked as an enabled one, its look left as the script set it (showState: not for a disabled
// one); the original's command buttons send OnClicked whether enabled or not (E2). CSE_RA3_APT_CLICK_DISABLED_OLD=1: not used
bool RA3AptObject::clickDisabledOn()
{
	static const bool old = getenv("CSE_RA3_APT_CLICK_DISABLED_OLD") && getenv("CSE_RA3_APT_CLICK_DISABLED_OLD")[0] == '1';
	return !old;
}

static bool ra3Pressable(const RA3AptObject &o)
{
	return o.enabled || (o.clickDisabled && RA3AptObject::clickDisabledOn());
}

//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::hitObject(const RA3AptObject &o, const Matrix &mo, float x, float y, Hit &hit, int nesting)
{
	const Character *ch = o.character_();
	if (!ch)
		return false;
	if (!o.image.empty() || !o.surface.empty())
	{
		// (an image, a surface: its box)
		if (contains(o.screen, o.character, nullptr, &o, mo, x, y, nesting + 1))
		{
			hit.content = true;
			if (ra3MouseOn(o) && (o.events & APT_MOUSE_TARGET))	// (E225 12-11: was o.enabled)
			{
				hit.target = o.id;
				return true;
			}
		}
		return false;
	}
	switch (ch->type)
	{
		case CHARACTER_SHAPE:
			if (!hit.content && contains(o.screen, o.character, nullptr, &o, mo, x, y, nesting + 1))
				hit.content = true;
			break;
		case CHARACTER_BUTTON:
			if (ra3MouseOn(o) && contains(o.screen, o.character, nullptr, &o, mo, x, y, nesting + 1))	// (E225 12-11: was o.enabled)
			{
				hit.target = o.id;
				hit.content = true;
				return true;
			}
			break;
		case CHARACTER_SPRITE:
		case CHARACTER_MOVIE:
		{
			if (!o.clip)
				break;
			const bool target = ra3MouseOn(o) && (o.events & APT_MOUSE_TARGET) != 0;	// (E225 12-11: was o.enabled)
			const bool wheel = (o.events & APT_EVENT_WHEEL) != 0 && !hit.wheelSettled;
			if (target || wheel)
			{
				if (!clipContains(*o.clip, mo, x, y, nesting + 1))
					break;
				if (wheel)
					hit.wheel = o.id;
				if (target)
				{
					hit.target = o.id;
					hit.content = true;
					return true;
				}
			}
			const uint32_t wheelBefore = hit.wheel;
			const bool found = hitClip(*o.clip, mo, x, y, hit, nesting + 1);
			if (hit.wheel && (wheel || hit.wheel != wheelBefore))
				hit.wheelSettled = true;	// (the innermost under the mouse: a lower one does not take it)
			if (found)
				return true;
			break;
		}
		default:
			break;
	}
	return false;
}

//-------------------------------------------------------------------------------------------------
RA3AptPlayer::Hit RA3AptPlayer::hitAt(float x, float y)
{
	Hit hit;
	for (size_t i = m_shown.size(); i-- > 0;)
	{
		const Shown &s = m_shown[i];
		if (!s.root.visible || !s.root.clip)
			continue;
		setPerspective(s);
		if (hitClip(*s.root.clip, compose(stageMatrix(s), s.root.matrix), x, y, hit, 0))
			break;
	}
	return hit;
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::showState(uint32_t id, uint32_t state)
{
	RA3AptObject *o = object(id);
	if (!o || !o->enabled)
		return;	// (R7.6: a script disabled it: it shows what the script shows)
	const Character *ch = o->character_();
	if (ch && ch->type == CHARACTER_BUTTON)
		o->buttonStates = state;
	else if (o->clip)
	{
		const char *label = state == BUTTON_DOWN ? "_down" : state == BUTTON_OVER ? "_over" : "_up";
		if (o->clip->sprite() && o->clip->sprite()->labelFrame(label) >= 0)
			o->clip->gotoLabel(label);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::setHover(uint32_t target)
{
	if (m_pressed)
	{
		// while the button is held, only what it was pressed on is left and entered again
		const bool over = target == m_pressed;
		if (over != (m_hover == m_pressed))
		{
			m_hover = over ? m_pressed : 0;
			queue(m_pressed, over ? APT_EVENT_ENTER : APT_EVENT_LEAVE);
			showState(m_pressed, over ? BUTTON_DOWN : BUTTON_UP);
		}
		return;
	}
	if (target == m_hover)
		return;
	if (m_hover)
	{
		queue(m_hover, APT_EVENT_LEAVE);
		showState(m_hover, BUTTON_UP);
	}
	m_hover = target;
	if (m_hover)
	{
		queue(m_hover, APT_EVENT_ENTER);
		showState(m_hover, BUTTON_OVER);
	}
}

//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::mouseMove(int x, int y)
{
	m_mouseX = x;
	m_mouseY = y;
	const Hit hit = hitAt(static_cast<float>(x), static_cast<float>(y));
	setHover(hit.target);
	return hit.target != 0 || hit.content || m_pressed != 0;
}

//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::mouseButton(bool down)
{
	const Hit hit = hitAt(static_cast<float>(m_mouseX), static_cast<float>(m_mouseY));
	if (down)
	{
		setHover(hit.target);
		if (!hit.target)
			return hit.content;
		// CustomSageEngine (E225 12-11, UI-1: UI6-16) a disabled object under the mouse for its help box only (ra3MouseOn): not pressed
		if (!object(hit.target) || !ra3Pressable(*object(hit.target)))	// (E227 12-11: clickDisabled pressed too)
			return true;
		m_pressed = hit.target;
		queue(m_pressed, APT_EVENT_PRESS);
		showState(m_pressed, BUTTON_DOWN);
		return true;
	}
	if (!m_pressed)
	{
		setHover(hit.target);
		return hit.target != 0 || hit.content;
	}
	const uint32_t pressedOn = m_pressed;
	m_pressed = 0;
	if (hit.target == pressedOn)
	{
		queue(pressedOn, APT_EVENT_CLICK);
		showState(pressedOn, BUTTON_OVER);
	}
	else
	{
		queue(pressedOn, APT_EVENT_RELEASE_OUTSIDE);
		showState(pressedOn, BUTTON_UP);
		if (m_hover == pressedOn)
			m_hover = 0;
	}
	setHover(hit.target);
	return true;
}

//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::mouseRightButton(bool down)
{
	const Hit hit = hitAt(static_cast<float>(m_mouseX), static_cast<float>(m_mouseY));
	if (down)
		// (E225 12-11, UI-1: UI6-16) a disabled object under the mouse for its help box only: no right click (was: hit.target)
		m_rightPressed = hit.target && object(hit.target) && ra3Pressable(*object(hit.target)) ? hit.target : 0;	// (E227 12-11)
	else
	{
		if (hit.target && hit.target == m_rightPressed)
			queue(hit.target, APT_EVENT_RIGHT_CLICK);
		m_rightPressed = 0;
	}
	return hit.target != 0 || hit.content;
}

//-------------------------------------------------------------------------------------------------
bool RA3AptPlayer::mouseWheel(int notches)
{
	const Hit hit = hitAt(static_cast<float>(m_mouseX), static_cast<float>(m_mouseY));
	if (hit.wheel && notches)
		queue(hit.wheel, APT_EVENT_WHEEL, notches);
	return hit.wheel != 0 || hit.target != 0 || hit.content;
}

//-------------------------------------------------------------------------------------------------
// time and drawing
//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::update(double ms)
{
	++m_updates;
	for (size_t i = 0; i < m_shown.size(); ++i)
	{
		Shown &s = m_shown[i];
		if (!s.root.clip)
			continue;
		// the timelines, at the movie's frame rate (a few frames at most when drawing is slow); RA3_APT_STEP: one frame
		// each update but the first (tests: tools/sage/apt.py layout plays the same)
		if (m_step)
		{
			if (m_updates > 1)
				s.root.clip->advance();
			continue;
		}
		const double frameMs = s.screen->movie.msPerFrame ? static_cast<double>(s.screen->movie.msPerFrame) : 33.0;
		s.pendingMs += ms > 0 ? ms : 0;
		for (int steps = 0; s.pendingMs >= frameMs && steps < 4; ++steps)
		{
			s.root.clip->advance();
			s.pendingMs -= frameMs;
		}
		if (s.pendingMs >= frameMs)
			s.pendingMs = 0;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::draw(RA3AptCanvas &canvas, unsigned width, unsigned height)
{
	setViewport(width, height);
	++m_drawn;
	m_dumping = m_dumpFrame > 0 && m_drawn == static_cast<unsigned>(m_dumpFrame);
	m_rgbOverride = false;
	m_rgbOverrideColor = 0;
	for (const Shown &s : m_shown)
	{
		if (!s.root.clip || !s.root.visible)
			continue;
		// the stage scaled into the window, centred
		const Matrix stage = stageMatrix(s);
		setPerspective(s);
		if (m_dumping)
			dumpLine("screen %s frame %u (%s) scale %g", s.screen->name.c_str(), s.root.clip->frame(),
			         s.root.clip->playing() ? "playing" : "stopped", static_cast<double>(stage.m00));
		// Clip 4:3 Tiberium shell stages in widescreen windows so parked off-stage clips do not bleed into pillarboxes;
		// full-viewport in-game tactical screens anchor panels to the real window edges via SetDisplayResolution.
		const bool isTacticalScreen = cc3TacticalHudOn() && s.file.size() >= 8 && _strnicmp(s.file.c_str(), "tactical", 8) == 0;
		const bool clipStage = Sage::tiberiumGame() && !isTacticalScreen && (stage.tx > 0.5f || stage.ty > 0.5f);
		std::vector<RA3AptCanvas::Vertex> stageMask;
		if (clipStage)
		{
			float stageW = 1024.0f, stageH = 768.0f;
			stageSize(s.file, s.screen, stageW, stageH);
			const float sx0 = stage.tx, sy0 = stage.ty;
			const float sx1 = stage.tx + stageW * stage.m00, sy1 = stage.ty + stageH * stage.m11;
			const RA3AptCanvas::Vertex quad[6] = {
				{sx0, sy0, 0, 0, 0xffffffffu, 1}, {sx1, sy0, 0, 0, 0xffffffffu, 1}, {sx1, sy1, 0, 0, 0xffffffffu, 1},
				{sx0, sy0, 0, 0, 0xffffffffu, 1}, {sx1, sy1, 0, 0, 0xffffffffu, 1}, {sx0, sy1, 0, 0, 0xffffffffu, 1},
			};
			stageMask.assign(quad, quad + 6);
			canvas.mask(stageMask.data(), stageMask.size(), true);
			pushTextClip(canvas, stageMask);
		}
		drawClip(canvas, *s.root.clip, compose(stage, s.root.matrix), s.root.color);
		if (clipStage)
		{
			popTextClip(canvas);
			canvas.mask(stageMask.data(), stageMask.size(), false);
		}
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::drawClip(RA3AptCanvas &canvas, const RA3AptClip &clip, const Matrix &m, uint32_t color)
{
	std::vector<Mask> masks;	// the masks over the depths drawn now
	for (const auto &kv : clip.objects())
	{
		const int32_t depth = kv.first;
		const RA3AptObject &o = kv.second;
		while (!masks.empty() && depth > masks.back().clipDepth)
		{
			canvas.mask(masks.back().triangles.data(), masks.back().triangles.size(), false);
			masks.pop_back();
			popTextClip(canvas);
		}
		if (!o.visible || hidden(o))
			continue;
		const Matrix mo = compose(m, o.matrix);
		if (o.clipDepth > 0)
		{
			Mask mask;
			mask.clipDepth = o.clipDepth;
			collect(o.screen, o.character, o.clip.get(), mo, mask.triangles, 0);
			if (m_dumping)
				dumpLine("mask %s:%u depth %d..%d triangles %u", o.screen ? o.screen->name.c_str() : "?", o.character,
				         depth, o.clipDepth, static_cast<unsigned>(mask.triangles.size() / 3));
			canvas.mask(mask.triangles.data(), mask.triangles.size(), true);
			pushTextClip(canvas, mask.triangles);
			masks.push_back(std::move(mask));
			continue;
		}
		const size_t pathLength = m_path.size();
		if (m_dumping)
		{
			char part[64];
			snprintf(part, sizeof(part), "/%s#%d", o.name.empty() ? "" : o.name.c_str(), depth);
			m_path += part;
		}
		// (R7.7) placed in 3D: drawn flat into a layer, put in the window in perspective
		if (!(o.in3D() && drawIn3D(canvas, o, m, multiply(color, o.color))))
			drawObject(canvas, o, mo, multiply(color, o.color));
		m_path.resize(pathLength);
	}
	while (!masks.empty())
	{
		canvas.mask(masks.back().triangles.data(), masks.back().triangles.size(), false);
		masks.pop_back();
		popTextClip(canvas);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::pushTextClip(RA3AptCanvas &canvas, const std::vector<RA3AptCanvas::Vertex> &triangles)
{
	TextClip c;
	bool any = false;
	for (const RA3AptCanvas::Vertex &v : triangles)
		grow(v.x, v.y, c.x0, c.y0, c.x1, c.y1, any);
	if (!any)
		c.x0 = c.y0 = c.x1 = c.y1 = 0;
	if (!m_textClips.empty())
	{
		const TextClip &o = m_textClips.back();
		c.x0 = c.x0 > o.x0 ? c.x0 : o.x0;
		c.y0 = c.y0 > o.y0 ? c.y0 : o.y0;
		c.x1 = c.x1 < o.x1 ? c.x1 : o.x1;
		c.y1 = c.y1 < o.y1 ? c.y1 : o.y1;
	}
	if (c.x1 < c.x0)
		c.x1 = c.x0;
	if (c.y1 < c.y0)
		c.y1 = c.y0;
	m_textClips.push_back(c);
	canvas.textClip(true, c.x0, c.y0, c.x1, c.y1);
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::popTextClip(RA3AptCanvas &canvas)
{
	if (!m_textClips.empty())
		m_textClips.pop_back();
	if (m_textClips.empty())
		canvas.textClip(false, 0, 0, 0, 0);
	else
		canvas.textClip(true, m_textClips.back().x0, m_textClips.back().y0, m_textClips.back().x1, m_textClips.back().y1);
}

namespace
{
/// Flash authoring placeholder shapes for custom-render components (GameWindowGadgets::View3D, GameMovie,
/// TickerCustomRender, or construct _type RenderImage / View3D / GameMovie): only define imageBox bounds and must not
/// draw their solid teal/white authoring rectangle when neither o.image nor o.surface is bound.
bool isUnboundCustomRenderGadget(const RA3AptObject &o)
{
	if (o.params)
	{
		for (const auto &kv : *o.params)
		{
			if (kv.first == "_type" &&
			    (sameNoCase(kv.second, "View3D") || sameNoCase(kv.second, "GameMovie") ||
			     sameNoCase(kv.second, "RenderImage") || sameNoCase(kv.second, "RenderImageDisabled") ||
			     sameNoCase(kv.second, "TickerCustomRender")))
				return true;
		}
	}
	if (o.screen)
	{
		static const char *const kGadgetExports[] = {"View3D", "GameMovie", "TickerCustomRender"};
		for (const char *exp : kGadgetExports)
		{
			const int32_t id = o.screen->movie.exported(exp);
			if (id >= 0 && static_cast<uint32_t>(id) == o.character)
				return true;
		}
	}
	return false;
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::drawObject(RA3AptCanvas &canvas, const RA3AptObject &o, const Matrix &m, uint32_t color)
{
	const bool prevRgbOverride = m_rgbOverride;
	const uint32_t prevRgbColor = m_rgbOverrideColor;
	if (o.rgbSet && !m_rgbOverride)
	{
		m_rgbOverride = true;
		m_rgbOverrideColor = o.rgbColor & 0x00ffffffu;
	}
	float box[4];
	if (!o.image.empty())
	{
		imageBox(o, box);
		// (R10.12) a RenderImageDisabled clip (a command button's disabledImage): its image in shades of grey
		bool gray = false;
		if (o.params)
			for (const auto &kv : *o.params)
				gray = gray || (kv.first == "_type" && kv.second == "RenderImageDisabled");
		if (gray)
			canvas.grayscale(true);
		drawGameImage(canvas, o.image, box, m, color);
		if (gray)
			canvas.grayscale(false);
	}
	else if (!o.surface.empty())
	{
		// (R7.6) what the game draws itself: in the box's rectangle on the window
		float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
		bool any = false;
		imageBox(o, box);
		const float xs[4] = {box[0], box[2], box[2], box[0]}, ys[4] = {box[1], box[1], box[3], box[3]};
		for (int k = 0; k < 4; ++k)
		{
			float px, py;
			transform(m, xs[k], ys[k], px, py);
			grow(px, py, x0, y0, x1, y1, any);
		}
		if (m_dumping)
			dumpLine("surface %s \"%s\" %.1f %.1f %.1f %.1f", m_path.c_str(), o.surface.c_str(), x0, y0, x1, y1);
		if ((color >> 24) != 0)
		{
			if (o.surface == "credits")
			{
				const RA3AptCanvas::Vertex clipTri[3] = {
					{x0, y0, 0, 0, 0, 1},
					{x1, y0, 0, 0, 0, 1},
					{x1, y1, 0, 0, 0, 1},
				};
				pushTextClip(canvas, std::vector<RA3AptCanvas::Vertex>(clipTri, clipTri + 3));
				RA3Profile::drawCredits(canvas, x0, y0, x1, y1, color);
				popTextClip(canvas);
			}
			else if (o.surface == "subtitles")
			{
				const RA3AptCanvas::Vertex clipTri[3] = {
					{x0, y0, 0, 0, 0, 1},
					{x1, y0, 0, 0, 0, 1},
					{x1, y1, 0, 0, 0, 1},
				};
				pushTextClip(canvas, std::vector<RA3AptCanvas::Vertex>(clipTri, clipTri + 3));
				RA3Tutorial::drawSubtitles(canvas, x0, y0, x1, y1, color);
				popTextClip(canvas);
			}
			else if (o.surface == "counters")
				RA3Tutorial::drawCounterRows(canvas, x0, y0, y1, color);
			else
			{
				canvas.surface(o.surface, x0, y0, x1, y1);
			}
			// (R10.8) what the radar leaves to the interface: its special icons (images of the interface's), each at its
			// own size, its top left where the radar says
			if (o.surface == "radar" && TheRadar)
				if (const std::vector<Radar::Picture> *pictures = TheRadar->pictures())
					for (const Radar::Picture &p : *pictures)
						if (const GameImage *g = gameImage(p.image.str()))
						{
							const float at[4] = {p.x, p.y, p.x + g->width, p.y + g->height};
							drawGameImage(canvas, p.image.str(), at, Matrix(), multiply(p.color, color));
						}
		}
	}
	else if (!isUnboundCustomRenderGadget(o))
		drawCharacter(canvas, o.screen, o.character, o.clip.get(), &o, m, color);
	if (!o.lines.empty())
		drawLines(canvas, o, m, color);
	if (!o.pictures.empty())
		drawPictures(canvas, o, m, color);
	m_rgbOverride = prevRgbOverride;
	m_rgbOverrideColor = prevRgbColor;
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::drawLines(RA3AptCanvas &canvas, const RA3AptObject &o, const Matrix &m, uint32_t color)
{
	std::vector<RA3AptCanvas::Vertex> v;
	for (const RA3AptObject::Line &line : o.lines)
	{
		const uint32_t c = multiply(line.color, color);
		if (line.points.size() < 4)
			continue;
		v.clear();
		for (size_t k = 0; k + 3 < line.points.size(); k += 2)
		{
			RA3AptCanvas::Vertex a, b;
			transform(m, line.points[k], line.points[k + 1], a.x, a.y);
			transform(m, line.points[k + 2], line.points[k + 3], b.x, b.y);
			a.color = b.color = c;
			v.push_back(a);
			v.push_back(b);
		}
		if (m_dumping)
			dumpLine("lines %s n=%u from %.1f,%.1f to %.1f,%.1f color %08x", m_path.c_str(), static_cast<unsigned>(v.size() / 2),
			         static_cast<double>(v.front().x), static_cast<double>(v.front().y), static_cast<double>(v.back().x),
			         static_cast<double>(v.back().y), c);
		if ((c >> 24) != 0)
			canvas.lines(v.data(), v.size(), line.width * scaleOf(m));
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::drawPictures(RA3AptCanvas &canvas, const RA3AptObject &o, const Matrix &m, uint32_t color)
{
	for (const RA3AptObject::Picture &pic : o.pictures)
	{
		if (pic.image.empty() || pic.scale <= 0.0f)
			continue;
		const GameImage *g = gameImage(pic.image);
		if (!g)
			continue;
		const float hw = g->width * pic.scale * 0.5f;
		const float hh = g->height * pic.scale * 0.5f;
		const float box[4] = {pic.x - hw, pic.y - hh, pic.x + hw, pic.y + hh};
		drawGameImage(canvas, pic.image, box, m, multiply(pic.color, color));
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::drawCharacter(RA3AptCanvas &canvas, const Screen *screen, uint32_t character, const RA3AptClip *clip,
                                 const RA3AptObject *object, const Matrix &m, uint32_t color)
{
	if (!screen || character >= screen->movie.characters.size())
		return;
	const Character &ch = screen->movie.characters[character];
	switch (ch.type)
	{
		case CHARACTER_SHAPE:
			drawShape(&canvas, screen, ch, m, color, nullptr);
			break;
		case CHARACTER_SPRITE:
		case CHARACTER_MOVIE:	// (a screen loaded into a clip)
			if (clip)
				drawClip(canvas, *clip, m, color);
			break;
		case CHARACTER_BUTTON:
		{
			const uint32_t states = object ? object->buttonStates : BUTTON_UP;
			for (size_t k = 0; k < ch.records.size(); ++k)
			{
				const ButtonRecord &rec = ch.records[k];
				if (!(rec.states & states))
					continue;
				const Screen *rs = nullptr;
				uint32_t rc = 0;
				if (!resolve(screen, rec.character, rs, rc))
					continue;
				uint32_t mul = 0;
				for (int q = 0; q < 4; ++q)
				{
					const float f = rec.multiply[q] < 0 ? 0.0f : (rec.multiply[q] > 1 ? 1.0f : rec.multiply[q]);
					const uint32_t v = static_cast<uint32_t>(f * 255.0f + 0.5f);
					mul |= v << (q == 3 ? 24 : 16 - 8 * q);	// (r, g, b, a) as ARGB
				}
				const RA3AptClip *recordClip = object && k < object->recordClips.size() ? object->recordClips[k].get() : nullptr;
				drawCharacter(canvas, rs, rc, recordClip, nullptr, compose(m, rec.matrix), multiply(color, mul));
			}
			break;
		}
		case CHARACTER_EDITTEXT:
		{
			unsigned style = 0;
			const UnicodeString text = textOf(ch, object, &style);
			if (text.isEmpty())
				break;
			// the rectangle in the window (its corners' extremes)
			float xs[4], ys[4];
			transform(m, ch.bounds.x0, ch.bounds.y0, xs[0], ys[0]);
			transform(m, ch.bounds.x1, ch.bounds.y0, xs[1], ys[1]);
			transform(m, ch.bounds.x0, ch.bounds.y1, xs[2], ys[2]);
			transform(m, ch.bounds.x1, ch.bounds.y1, xs[3], ys[3]);
			float x0 = xs[0], x1 = xs[0], y0 = ys[0], y1 = ys[0];
			for (int k = 1; k < 4; ++k)
			{
				x0 = xs[k] < x0 ? xs[k] : x0;
				x1 = xs[k] > x1 ? xs[k] : x1;
				y0 = ys[k] < y0 ? ys[k] : y0;
				y1 = ys[k] > y1 ? ys[k] : y1;
			}
			AsciiString font("Arial");
			const Screen *fs = nullptr;
			uint32_t fc = 0;
			if (object && !object->font.empty())
				font = object->font.c_str();	// (R7.7) a script's
			else if (resolve(screen, ch.font, fs, fc) && fs->movie.characters[fc].type == CHARACTER_FONT && !fs->movie.characters[fc].text.empty())
				font = fs->movie.characters[fc].text.c_str();
			const float height = (object && object->fontHeight > 0 ? object->fontHeight : ch.height) * scaleOf(m);
			// (R7.7) a script's colour for it instead of its own
			const uint32_t c = multiply(object && object->textColor ? object->textColor : ch.color, color);
			if (m_dumping)
			{
				AsciiString a;
				a.translate(text);
				dumpLine("text %s %s:%u \"%s\" font \"%s\" %g color %08x box %g,%g,%g,%g align %u", m_path.c_str(),
				         screen->name.c_str(), character,
				         a.str(), font.str(), static_cast<double>(height), c, static_cast<double>(x0), static_cast<double>(y0),
				         static_cast<double>(x1), static_cast<double>(y1), ch.align);
			}
			// (R10.7) inside Flash's gutter: 2 units of the field's all round (the window's pixels: times its scale).
			// CC3 1.9 / KW 1.2 W3DAptDisplayString (0x00793586 / 0x007812C8): native EditText uses raw ch.bounds without a 2px
			// gutter, wraps only when ch.wordWrap != 0, and vertically centers when (!ch.multiline || !ch.wordWrap).
			const bool cc3NativeText = RA3Profile::tiberiumCampaignUiActive();
			float gutter = (cc3NativeText || (object && object->noGutter)) ? 0.0f : (2.0f * scaleOf(m));
			if (x1 - x0 <= 2 * gutter || y1 - y0 <= 2 * gutter)
				gutter = 0;
			// CustomSageEngine (Playtest-6 #6: the help box's Chinese lines touched, Flash's EditText lines 2 units apart) a wrapped
			// field's lines its leading apart; CSE_RA3_HELPBOX_HEIGHT_LEADING_OLD=1: none, as before
			static const bool leadingOld = getenv("CSE_RA3_HELPBOX_HEIGHT_LEADING_OLD") && getenv("CSE_RA3_HELPBOX_HEIGHT_LEADING_OLD")[0] == '1';
			if ((c >> 24) != 0 && TheGlobalData && TheGlobalData->m_ra3Only && !leadingOld && (ch.wordWrap || ch.multiline))
				canvas.textLeading(2.0f * scaleOf(m));
			const bool wrapText = cc3NativeText ? ch.wordWrap : (ch.wordWrap || ch.multiline);
			const bool wantVCenter = (object && object->vcenter >= 0)
				? (object->vcenter != 0)
				: (cc3NativeText && (!ch.multiline || !ch.wordWrap));
			if ((c >> 24) != 0 && wantVCenter)
				canvas.textVerticalCenter(true);
			if ((c >> 24) != 0)
				canvas.text(text, font, height, c, x0 + gutter, y0 + gutter, x1 - gutter, y1 - gutter, ch.align,
				            wrapText, style);
			// CustomSageEngine (E182 12-07, the interface package: the tooltip's blocks) how tall its text came out, in its own units
			float drawnWidth = 0, drawnHeight = 0;
			if (object && (c >> 24) != 0 && canvas.lastTextSize(drawnWidth, drawnHeight) && scaleOf(m) > 0)
				object->textHeight = drawnHeight / scaleOf(m) + 4.0f;
			// CustomSageEngine (E225 12-11, UI-1) ... and how wide (hud/helpbox.lua: a title's hot key after it)
			if (object && (c >> 24) != 0 && canvas.lastTextSize(drawnWidth, drawnHeight) && scaleOf(m) > 0)
				object->textWidth = drawnWidth / scaleOf(m);
			break;
		}
		default:
			break;
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::drawShape(RA3AptCanvas *canvas, const Screen *screen, const Character &shape, const Matrix &m,
                             uint32_t color, std::vector<RA3AptCanvas::Vertex> *maskOut)
{
	std::map<uint32_t, Geometry>::const_iterator g = screen->geometry.find(shape.geometry);
	if (g == screen->geometry.end())
		return;
	std::vector<RA3AptCanvas::Vertex> v;
	for (const GeometryPart &part : g->second.parts)
	{
		const std::vector<Point> &points = part.kind == GeometryPart::LINE ? part.lines : part.triangles;
		if (points.empty())
			continue;
		if (maskOut && part.kind == GeometryPart::LINE)
			continue;
		const Sage::Asset *texture = nullptr;
		if (part.kind == GeometryPart::TEXTURE && !maskOut)
		{
			texture = imageTexture(screen, part.image);
			if (!texture)
				continue;	// (an image the game gives at run time, R7.4)
		}
		uint32_t c = multiply(part.color, color);
		if (m_rgbOverride && !maskOut)
		{
			const uint32_t a = (((part.color >> 24) & 255) * ((color >> 24) & 255) + 127) / 255;
			c = (a << 24) | m_rgbOverrideColor;
		}
		v.resize(points.size());
		float x0 = 1e30f, y0 = 1e30f, x1 = -1e30f, y1 = -1e30f;
		for (size_t k = 0; k < points.size(); ++k)
		{
			transform(m, points[k].x, points[k].y, v[k].x, v[k].y);
			transform(part.texture, points[k].x, points[k].y, v[k].u, v[k].v);
			v[k].color = c;
			x0 = v[k].x < x0 ? v[k].x : x0;
			y0 = v[k].y < y0 ? v[k].y : y0;
			x1 = v[k].x > x1 ? v[k].x : x1;
			y1 = v[k].y > y1 ? v[k].y : y1;
		}
		if (maskOut)
		{
			maskOut->insert(maskOut->end(), v.begin(), v.end());
			continue;
		}
		if (m_dumping)
			dumpLine("%s %s %s:%u n=%u box %g,%g,%g,%g color %08x%s%s", part.kind == GeometryPart::LINE ? "line" :
			         texture ? "texture" : "solid", m_path.c_str(), screen->name.c_str(), shape.geometry,
			         static_cast<unsigned>(points.size() / (part.kind == GeometryPart::LINE ? 2 : 3)), static_cast<double>(x0),
			         static_cast<double>(y0), static_cast<double>(x1), static_cast<double>(y1), c, texture ? " " : "",
			         texture ? texture->instanceName() : "");
		if ((c >> 24) == 0)
			continue;	// (invisible)
		if (!canvas)
			continue;
		if (part.kind == GeometryPart::LINE)
			canvas->lines(v.data(), v.size(), part.width * scaleOf(m));
		else
			canvas->triangles(v.data(), v.size(), texture, part.wrap);
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::collect(const Screen *screen, uint32_t character, const RA3AptClip *clip, const Matrix &m,
                           std::vector<RA3AptCanvas::Vertex> &out, int depth)
{
	if (!screen || character >= screen->movie.characters.size() || depth > MAX_NESTING)
		return;
	const Character &ch = screen->movie.characters[character];
	switch (ch.type)
	{
		case CHARACTER_SHAPE:
			drawShape(nullptr, screen, ch, m, 0xffffffff, &out);
			break;
		case CHARACTER_SPRITE:
		case CHARACTER_MOVIE:
			if (clip)
				for (const auto &kv : clip->objects())
					if (kv.second.visible && !hidden(kv.second))
						collect(kv.second.screen, kv.second.character, kv.second.clip.get(), compose(m, kv.second.matrix),
						        out, depth + 1);
			break;
		case CHARACTER_BUTTON:
			for (const ButtonRecord &rec : ch.records)
			{
				const Screen *rs = nullptr;
				uint32_t rc = 0;
				if ((rec.states & BUTTON_UP) && resolve(screen, rec.character, rs, rc))
					collect(rs, rc, nullptr, compose(m, rec.matrix), out, depth + 1);
			}
			break;
		default:
			break;
	}
}
