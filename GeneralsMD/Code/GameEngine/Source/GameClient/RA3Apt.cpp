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

// RA3Apt.cpp -- OpenCNC (Red Alert 3, R7.3): see RA3Apt.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameClient/RA3Apt.h"

#include "Common/GlobalData.h"
#include "Common/SageAssetManager.h"
#include "GameClient/GameText.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>

using namespace Sage::Apt;

namespace
{

const int MAX_NESTING = 32;		// movie clips in movie clips (a loop in the data would never end)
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

} // namespace

//-------------------------------------------------------------------------------------------------
const Character *RA3AptObject::character_() const
{
	if (!screen || character >= screen->movie.characters.size())
		return nullptr;
	return &screen->movie.characters[character];
}

//-------------------------------------------------------------------------------------------------
RA3AptClip::RA3AptClip(RA3AptPlayer &player, const Screen *screen, const Character *sprite) :
	m_player(player),
	m_screen(screen),
	m_sprite(sprite)
{
	apply(0, m_objects, nullptr);
	runControls(0);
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
void RA3AptClip::apply(uint32_t frame, std::map<int32_t, RA3AptObject> &list, std::map<int32_t, RA3AptObject> *reuse)
{
	if (!m_sprite || frame >= m_sprite->frames.size())
		return;
	for (const FrameItem &it : m_sprite->frames[frame].items)
	{
		if (it.type == ITEM_REMOVE)
		{
			list.erase(it.depth);
			continue;
		}
		if (it.type != ITEM_PLACE)
			continue;
		std::map<int32_t, RA3AptObject>::iterator there = list.find(it.depth);
		if (!(it.flags & PLACE_CHARACTER))
		{
			// changes the object there
			if (there == list.end())
				continue;
			RA3AptObject &o = there->second;
			if (it.flags & PLACE_MATRIX)
				o.matrix = it.matrix;
			if (it.flags & PLACE_COLOR)
				o.color = it.color;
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
		if (replaces)
		{
			o.matrix = there->second.matrix;
			o.color = there->second.color;
			o.ratio = there->second.ratio;
			o.name = there->second.name;
			o.clipDepth = there->second.clipDepth;
		}
		if (it.flags & PLACE_MATRIX)
			o.matrix = it.matrix;
		if (it.flags & PLACE_COLOR)
			o.color = it.color;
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
			list.erase(it.depth);
			continue;
		}
		o.screen = s;
		o.character = c;
		// the same character at the same depth (before a jump, or replaced by itself): its timeline goes on
		RA3AptObject *keep = nullptr;
		std::map<int32_t, RA3AptObject>::iterator before;
		if (reuse && (before = reuse->find(it.depth)) != reuse->end() && before->second.screen == s && before->second.character == c)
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
			o.text = keep->text;
		}
		const Character *ch = o.character_();
		if (ch && ch->type == CHARACTER_SPRITE && !o.clip)
			o.clip = m_player.newClip(s, c);
		if (ch && ch->type == CHARACTER_BUTTON && o.recordClips.empty())
		{
			// the movie clips its records show have timelines of their own
			o.recordClips.resize(ch->records.size());
			for (size_t k = 0; k < ch->records.size(); ++k)
			{
				const Screen *rs = nullptr;
				uint32_t rc = 0;
				if (m_player.resolve(s, ch->records[k].character, rs, rc) && rs->movie.characters[rc].type == CHARACTER_SPRITE)
					o.recordClips[k] = m_player.newClip(rs, rc);
			}
		}
		list[it.depth] = std::move(o);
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
	// the display list of the frame, from the first frame; what stays at its depth keeps its timeline
	std::map<int32_t, RA3AptObject> before;
	before.swap(m_objects);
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
bool RA3AptClip::gotoFrame(uint32_t frame, bool play)
{
	if (frame >= frameCount())
		return false;
	m_playing = play;
	if (frame != m_frame)
	{
		jump(frame);
		runControls(frame);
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
RA3AptPlayer::RA3AptPlayer()
{
	if (TheSageAssetManager)
	{
		m_db.reset(new Sage::AssetDatabase(TheSageAssetManager->files()));
		m_library.reset(new Library(*m_db));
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
RA3AptPlayer *RA3AptPlayer::instance()
{
	static std::unique_ptr<RA3AptPlayer> s_player;
	if (!s_player && TheSageAssetManager)
		s_player.reset(new RA3AptPlayer);
	return s_player.get();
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
	s.root.reset(new RA3AptClip(*this, screen, &screen->movie.characters[0]));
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
RA3AptClip *RA3AptPlayer::root(const char *file)
{
	for (Shown &s : m_shown)
		if (_stricmp(s.file.c_str(), file) == 0)
			return s.root.get();
	return nullptr;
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
void RA3AptPlayer::draw(RA3AptCanvas &canvas, unsigned width, unsigned height)
{
	const unsigned long now = timeGetTime();
	const double elapsed = m_lastTime ? static_cast<double>(now - m_lastTime) : 0.0;
	m_lastTime = now;
	++m_drawn;
	m_dumping = m_dumpFrame > 0 && m_drawn == static_cast<unsigned>(m_dumpFrame);
	for (Shown &s : m_shown)
	{
		// the timelines, at the movie's frame rate (a few frames at most when drawing is slow); RA3_APT_STEP: one frame
		// each time it is drawn (tests: tools/sage/apt.py layout plays the same)
		if (m_step)
		{
			if (m_drawn > 1)
				s.root->advance();
		}
		else
		{
			const double ms = s.screen->movie.msPerFrame ? static_cast<double>(s.screen->movie.msPerFrame) : 33.0;
			s.pendingMs += elapsed;
			for (int steps = 0; s.pendingMs >= ms && steps < 4; ++steps)
			{
				s.root->advance();
				s.pendingMs -= ms;
			}
			if (s.pendingMs >= ms)
				s.pendingMs = 0;
		}
		// the stage scaled into the window, centred
		const float stageW = s.screen->movie.width ? static_cast<float>(s.screen->movie.width) : 1024.0f;
		const float stageH = s.screen->movie.height ? static_cast<float>(s.screen->movie.height) : 768.0f;
		const float scale = width / stageW < height / stageH ? width / stageW : height / stageH;
		Matrix m;
		m.m00 = m.m11 = scale;
		m.tx = (width - stageW * scale) * 0.5f;
		m.ty = (height - stageH * scale) * 0.5f;
		if (m_dumping)
			dumpLine("screen %s frame %u (%s) scale %g", s.screen->name.c_str(), s.root->frame(),
			         s.root->playing() ? "playing" : "stopped", static_cast<double>(scale));
		drawClip(canvas, *s.root, m, 0xffffffff);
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
		}
		if (!o.visible)
			continue;
		bool hidden = false;
		for (const std::string &h : m_hidden)
			if (sameNoCase(o.name, h.c_str()))
				hidden = true;
		if (hidden)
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
		drawObject(canvas, o, mo, multiply(color, o.color));
		m_path.resize(pathLength);
	}
	while (!masks.empty())
	{
		canvas.mask(masks.back().triangles.data(), masks.back().triangles.size(), false);
		masks.pop_back();
	}
}

//-------------------------------------------------------------------------------------------------
void RA3AptPlayer::drawObject(RA3AptCanvas &canvas, const RA3AptObject &o, const Matrix &m, uint32_t color)
{
	drawCharacter(canvas, o.screen, o.character, o.clip.get(), &o, m, color);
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
			// the initial text: "$KEY" a string of the game's (Red Alert 3's gamestrings.csf); "&Outline" /
			// "&DropShadow" at the end: drawn so
			UnicodeString text;
			std::string initial = ch.text;
			unsigned style = 0;
			const size_t amp = initial.rfind('&');
			if (amp != std::string::npos && (sameNoCase(initial.substr(amp), "&Outline") || sameNoCase(initial.substr(amp), "&DropShadow")))
			{
				style = 1;
				initial.resize(amp);
			}
			if (object && object->textSet)
				text = object->text;
			else if (!initial.empty() && initial[0] == '$' && TheGameText)
			{
				// (a key without a category is one of the interface's: "$TabMap" is APT:TABMAP)
				std::string key = initial.substr(1);
				if (key.find(':') == std::string::npos)
					key = "APT:" + key;
				Bool exists = FALSE;
				text = TheGameText->fetch(key.c_str(), &exists);
				if (!exists)
					text.translate(AsciiString(initial.c_str()));
			}
			else
				text.translate(AsciiString(initial.c_str()));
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
			if (resolve(screen, ch.font, fs, fc) && fs->movie.characters[fc].type == CHARACTER_FONT && !fs->movie.characters[fc].text.empty())
				font = fs->movie.characters[fc].text.c_str();
			const float height = ch.height * scaleOf(m);
			const uint32_t c = multiply(ch.color, color);
			if (m_dumping)
			{
				AsciiString a;
				a.translate(text);
				dumpLine("text %s %s:%u \"%s\" font \"%s\" %g color %08x box %g,%g,%g,%g align %u", m_path.c_str(),
				         screen->name.c_str(), character,
				         a.str(), font.str(), static_cast<double>(height), c, static_cast<double>(x0), static_cast<double>(y0),
				         static_cast<double>(x1), static_cast<double>(y1), ch.align);
			}
			if ((c >> 24) != 0)
				canvas.text(text, font, height, c, x0, y0, x1, y1, ch.align, ch.wordWrap || ch.multiline, style);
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
		const uint32_t c = multiply(part.color, color);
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
			canvas->triangles(v.data(), v.size(), texture);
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
			if (clip)
				for (const auto &kv : clip->objects())
					if (kv.second.visible)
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
