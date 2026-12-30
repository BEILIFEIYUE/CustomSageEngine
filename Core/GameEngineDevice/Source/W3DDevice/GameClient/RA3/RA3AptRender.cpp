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

// RA3AptRender.cpp -- OpenCNC (Red Alert 3, R7.3): see RA3AptRender.h.

#include <windows.h>

#include "W3DDevice/GameClient/RA3/RA3AptRender.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"

#include "Common/Debug.h"
#include "Common/File.h"
#include "Common/FileSystem.h"
#include "Common/GlobalData.h"
#include "Common/PerfStats.h"
#include "Common/RA3Profile.h"
#include "Common/SageAssetDatabase.h"
#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageXmlView.h"
#include "Common/Radar.h"
#include "Common/SageW3D.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/RA3Apt.h"
#include "GameClient/RA3Movie.h"
#include "GameClient/RA3UI.h"
#include "GameClient/Display.h"			// (E182 12-07, the interface package: the overhead ammo pips)
#include "GameClient/RA3TacticalUIData.h"
#include "GameClient/RA3UIData.h"
#include "gfxprogram.h"
#include "gfxtypes.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace
{

/// OpenCNC (E225 12-11, UI-1: the playtest 12-09 issues 6 / 17) a wrapped field's text with Chinese or Japanese in it, broken into
/// lines as the original's (the user's screenshots 12-09 Q5,6, Q9, Q12, Q16, Q37: E3): between any two of those characters, as
/// many as the field's width takes (the font's own spacing: DisplayString::getWidth, which Render2DSentenceClass places them by,
/// its line full at >= the width as its word wrap's); a closing mark never starts a line: the character before it goes down
/// with it (Q9: a line of 15, then its last character and the full stop after it), an opening mark never ends one
/// (words of other letters at spaces, as the renderer's word wrap did (a word longer than the line left whole)). Where the lines may end is
/// 1.12's own (RA3LineBreaks.inl); GGC_RA3_LINE_BREAKS_OLD=1: by the marks below.
/// GGC_RA3_APT_CJK_WRAP_OLD=1: as before (spaces only: such a text one line, out of its field)
bool ra3CjkWrapOn()
{
	static const bool old = getenv("GGC_RA3_APT_CJK_WRAP_OLD") && getenv("GGC_RA3_APT_CJK_WRAP_OLD")[0] == '1';
	return !old;
}

bool ra3Cjk(WideChar c)
{
	return (c >= 0x2018 && c <= 0x201D) || c == 0x2014 || c == 0x2026 || (c >= 0x2E80 && c <= 0x2FFF)
		|| (c >= 0x3000 && c <= 0x31FF) || (c >= 0x3400 && c <= 0x4DBF) || (c >= 0x4E00 && c <= 0x9FFF)
		|| (c >= 0xF900 && c <= 0xFAFF) || (c >= 0xFF00 && c <= 0xFFEF);
}

bool ra3NoLineStart(WideChar c)
{
	static const WideChar marks[] = {0x3001, 0x3002, 0xFF0C, 0xFF0E, 0xFF1A, 0xFF1B, 0xFF01, 0xFF1F, 0xFF09, 0x300D, 0x300F, 0x3011,
									 0x300B, 0x3009, 0x3015, 0x3017, 0x3019, 0x301B, 0xFF5E, 0x30FC, 0x30FB, 0x2019, 0x201D, 0};
	for (const WideChar *m = marks; *m; ++m)
		if (*m == c)
			return true;
	return false;
}

bool ra3NoLineEnd(WideChar c)
{
	static const WideChar marks[] = {0xFF08, 0x300C, 0x300E, 0x3010, 0x300A, 0x3008, 0x3014, 0x2018, 0x201C, 0};
	for (const WideChar *m = marks; *m; ++m)
		if (*m == c)
			return true;
	return false;
}

bool ra3HasCjk(const UnicodeString &text)
{
	for (const WideChar *p = text.str(); p && *p; ++p)
		if (ra3Cjk(*p))
			return true;
	return false;
}

#include "RA3LineBreaks.inl"

/// the text with its line breaks ('\n'): each line as long as it may be; the spaces a line ends with go
UnicodeString ra3BrokenLines(DisplayString &measure, const UnicodeString &text, int width)
{
	const int n = text.getLength();
	if (n <= 0 || n > 4000 || width <= 0)
		return text;
	const WideChar *p = text.str();
	std::vector<int> at(n + 1, 0);	// the width of the first k characters
	for (int k = 1; k <= n; ++k)
		at[k] = measure.getWidth(k);
	std::vector<unsigned char> may;
	RA3LineBreaks::find(p, n, may);
	std::vector<WideChar> out;
	out.reserve(n + n / 8 + 2);
	const auto line = [&out, p](int from, int to, bool ends)
	{
		while (to > from && (p[to - 1] == L' ' || p[to - 1] == L'\n' || p[to - 1] == L'\r'))
			--to;
		out.insert(out.end(), p + from, p + to);
		if (ends)
			out.push_back(L'\n');
	};
	int begin = 0, last = 0;		// the line's first character, the last place it may end at
	for (int k = 1; k <= n; ++k)
	{
		if (p[k - 1] != L' ' && p[k - 1] != L'\n' && at[k] - at[begin] >= width && last > begin)
		{
			line(begin, last, true);
			begin = last;
		}
		if (k < n && may[k] == 2)
		{
			line(begin, k, true);
			begin = last = k;
		}
		else if (k < n && may[k] == 1)
			last = k;
	}
	line(begin, n, false);
	out.push_back(0);
	return UnicodeString(out.data());
}

bool ra3LineBreaksOn()
{
	static const bool old = getenv("GGC_RA3_LINE_BREAKS_OLD") && getenv("GGC_RA3_LINE_BREAKS_OLD")[0] == '1';
	return !old && Sage::isRedAlert3Family();
}

/// the text with its line breaks ('\n') where the lines end; measure: a display string of the field's font holding the text
UnicodeString ra3CjkLines(DisplayString &measure, const UnicodeString &text, int width)
{
	if (ra3LineBreaksOn())
		return ra3BrokenLines(measure, text, width);
	const int n = text.getLength();
	if (n <= 0 || n > 4000 || width <= 0)
		return text;
	const WideChar *p = text.str();
	std::vector<int> at(n + 1, 0);	// the width of the first k characters
	for (int k = 1; k <= n; ++k)
		at[k] = measure.getWidth(k);
	std::vector<WideChar> out;
	out.reserve(n + n / 8 + 2);
	int lineW = 0, units = 0;		// the line's width and units so far
	int prevI = -1, prevJ = -1;		// the last unit put on the line
	for (int i = 0; i < n;)
	{
		const WideChar c = p[i];
		if (c == L'\n')
		{
			out.push_back(c);
			lineW = units = 0;
			prevI = prevJ = -1;
			++i;
			continue;
		}
		if (c == L' ')
		{
			const int w = at[i + 1] - at[i];
			if (units > 0 && lineW + w < width)
			{
				out.push_back(c);
				lineW += w;
			}
			else if (units > 0)
			{
				out.push_back(L'\n');	// (the line full at a space: it ends there, the space goes)
				lineW = units = 0;
				prevI = prevJ = -1;
			}
			++i;
			continue;
		}
		// a unit: one Chinese / Japanese character, or a word of other letters (up to a space, a line's end or such a character)
		int j = i + 1;
		if (!ra3Cjk(c))
			while (j < n && p[j] != L' ' && p[j] != L'\n' && !ra3Cjk(p[j]))
				++j;
		const int w = at[j] - at[i];
		if (units > 0 && lineW + w >= width)
		{
			const bool single = prevI >= 0 && prevJ == prevI + 1 && ra3Cjk(p[prevI]) && !out.empty() && out.back() == p[prevI];
			if (single && units > 1 && ((ra3NoLineStart(c) && !ra3NoLineStart(p[prevI])) || ra3NoLineEnd(p[prevI])))
			{
				// (the character before goes down with this one)
				out.back() = L'\n';
				out.push_back(p[prevI]);
				lineW = at[prevJ] - at[prevI];
				units = 1;
			}
			else
			{
				while (!out.empty() && out.back() == L' ')
					out.pop_back();
				out.push_back(L'\n');
				lineW = units = 0;
			}
		}
		out.insert(out.end(), p + i, p + j);
		lineW += w;
		++units;
		prevI = i;
		prevJ = j;
		i = j;
	}
	out.push_back(0);
	return UnicodeString(out.data());
}

/// a vertex as the backend takes it: window pixels (XYZRHW), D3D colour (ARGB), texture coordinates
struct GpuVertex
{
	float x, y, z, rhw;
	uint32_t color;
	float u, v;
};

/// (R10.7) the language's font substitutions (FontSubstitution: the locale stream's, e.g. the Chinese data's
/// globaldata/fontsubstitution.xml: Red Alert, Red Alert Extended -> AR Heiti Bold B5; Lucida Sans, Arial... -> AR
/// Heiti2 Medium B5): a font name, then by size (Substitute Size, ascending) the font to use and its size
struct FontSubstitute
{
	float size;				///< the size asked for (the breakpoint)
	std::string font;
	float fontSize;			///< ... the size given the font there (between two breakpoints: in proportion)
	bool bold;
};

const std::map<std::string, std::vector<FontSubstitute>> &fontSubstitutions()
{
	static std::map<std::string, std::vector<FontSubstitute>> table;
	static bool read = false;
	if (read || !TheSageAssetManager)
		return table;
	read = true;
	const Sage::XmlLayout *layout = Sage::structLayout();
	Sage::AssetDatabase &db = TheSageAssetManager->database();
	for (const Sage::Asset *listed : layout ? db.all(Sage::hash("FontSubstitution")) : std::vector<const Sage::Asset *>())
	{
		const Sage::Asset *a = db.find(listed->typeId, listed->instanceId);
		if (!a || !db.ensureData(a))
			continue;
		const Sage::XmlView v = Sage::XmlView::of(a, *layout);
		std::string name = v.valid() ? v.string("Name") : std::string();
		if (name.empty())
			continue;
		std::vector<FontSubstitute> subs;
		for (const Sage::XmlView &item : v.list("Substitute"))
		{
			const Sage::XmlView f = item.child("Font");
			if (!f.valid() || f.string("Name").empty())
				continue;
			FontSubstitute sub;
			sub.size = static_cast<float>(item.integer("Size"));
			sub.font = f.string("Name");
			sub.fontSize = static_cast<float>(f.integer("Size"));
			sub.bold = f.boolean("Bold");
			subs.push_back(sub);
		}
		std::sort(subs.begin(), subs.end(), [](const FontSubstitute &x, const FontSubstitute &y) { return x.size < y.size; });
		if (subs.empty())
			continue;
		for (char &c : name)
			c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
		std::string sizes;
		for (const FontSubstitute &sub : subs)
		{
			char one[64];
			snprintf(one, sizeof(one), " %g->%g%s", sub.size, sub.fontSize, sub.bold ? "b" : "");
			sizes += one;
		}
		fprintf(stderr, "[ra3apt] font %s: %s (size%s)\n", v.string("Name").c_str(), subs.front().font.c_str(), sizes.c_str());
		table[name] = subs;
	}

	// Command & Conquer 3 / Kane's Wrath store font substitutions in data\ini\fontsubstitution.ini
	if (table.empty())
	{
		File *f = TheSageAssetManager->openGameFile("data\\ini\\fontsubstitution.ini", File::READ | File::BINARY);
		if (!f && TheFileSystem)
			f = TheFileSystem->openFile("data\\ini\\fontsubstitution.ini", File::READ | File::BINARY);
		if (f)
		{
			const Int sz = f->size();
			std::vector<uint8_t> raw(sz > 0 ? static_cast<size_t>(sz) : 1);
			const bool ok = sz > 0 && f->read(raw.data(), sz) == sz;
			f->close();
			if (ok && Sage::isRefPack(raw.data(), raw.size()))
			{
				std::vector<uint8_t> expanded;
				std::string err;
				if (Sage::refPackDecompress(raw.data(), raw.size(), expanded, err))
					raw.swap(expanded);
			}
			if (ok)
			{
				std::string text(reinterpret_cast<const char *>(raw.data()), raw.size());
				std::string curName;
				std::vector<FontSubstitute> curSubs;
				auto flushIniFont = [&]()
				{
					if (curName.empty() || curSubs.empty())
						return;
					std::sort(curSubs.begin(), curSubs.end(),
					          [](const FontSubstitute &x, const FontSubstitute &y) { return x.size < y.size; });
					std::string low, compact;
					for (char ch : curName)
					{
						const char lc = static_cast<char>(tolower(static_cast<unsigned char>(ch)));
						low.push_back(lc);
						if (lc != ' ')
							compact.push_back(lc);
					}
					table[low] = curSubs;
					if (!compact.empty() && table.find(compact) == table.end())
						table[compact] = curSubs;
					fprintf(stderr, "[ra3apt] ini font %s: %s (%u breakpoints)\n",
					        curName.c_str(), curSubs.front().font.c_str(), static_cast<unsigned>(curSubs.size()));
				};
				size_t pos = 0;
				while (pos < text.size())
				{
					size_t eol = text.find('\n', pos);
					if (eol == std::string::npos)
						eol = text.size();
					std::string line = text.substr(pos, eol - pos);
					pos = eol + 1;
					const size_t semi = line.find(';');
					if (semi != std::string::npos)
						line.resize(semi);
					size_t b = 0, e = line.size();
					while (b < e && (line[b] == ' ' || line[b] == '\t' || line[b] == '\r'))
						++b;
					while (e > b && (line[e - 1] == ' ' || line[e - 1] == '\t' || line[e - 1] == '\r'))
						--e;
					line = line.substr(b, e - b);
					if (line.empty())
						continue;
					if (_strnicmp(line.c_str(), "FontSubstitution", 16) == 0)
					{
						flushIniFont();
						curName.clear();
						curSubs.clear();
						size_t p = 16;
						while (p < line.size() && (line[p] == ' ' || line[p] == '\t'))
							++p;
						if (p < line.size() && line[p] == '"')
						{
							const size_t q = line.find('"', p + 1);
							curName = q != std::string::npos ? line.substr(p + 1, q - p - 1) : line.substr(p + 1);
						}
						else
							curName = line.substr(p);
					}
					else if (_stricmp(line.c_str(), "End") == 0)
					{
						flushIniFont();
						curName.clear();
						curSubs.clear();
					}
					else if (!curName.empty() && _strnicmp(line.c_str(), "Size", 4) == 0)
					{
						const size_t eq = line.find('=');
						if (eq == std::string::npos)
							continue;
						const float reqSz = static_cast<float>(atof(line.c_str() + 4));
						const char *rhs = line.c_str() + eq + 1;
						char *afterNum = nullptr;
						const float givSz = static_cast<float>(strtod(rhs, &afterNum));
						if (!afterNum || reqSz <= 0.0f || givSz <= 0.0f)
							continue;
						while (*afterNum == ' ' || *afterNum == '\t')
							++afterNum;
						bool isBold = false;
						if (_strnicmp(afterNum, "+BOLD", 5) == 0)
						{
							isBold = true;
							afterNum += 5;
						}
						else if (_strnicmp(afterNum, "-BOLD", 5) == 0)
						{
							afterNum += 5;
						}
						while (*afterNum == ' ' || *afterNum == '\t')
							++afterNum;
						std::string target = afterNum;
						if (target.size() >= 2 && target.front() == '"' && target.back() == '"')
							target = target.substr(1, target.size() - 2);
						if (_stricmp(target.c_str(), "RussellSquare") == 0)
							target = "Russell Square";
						if (!target.empty())
						{
							FontSubstitute sub;
							sub.size = reqSz;
							sub.font = target;
							sub.fontSize = givSz;
							sub.bold = isBold;
							curSubs.push_back(sub);
						}
					}
				}
				flushIniFont();
			}
		}
	}
	return table;
}

/// the font the language puts for a font of the interface (empty: none), its size (size: asked for, then given) and
/// whether bold
AsciiString substituteFont(const AsciiString &font, float &size, Bool &bold)
{
	std::string name = font.str(), compact;
	for (char &c : name)
	{
		c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
		if (c != ' ')
			compact.push_back(c);
	}
	const std::map<std::string, std::vector<FontSubstitute>> &table = fontSubstitutions();
	auto it = table.find(name);
	if (it == table.end() && !compact.empty())
		it = table.find(compact);
	if (it == table.end())
	{
		if (compact == "russellsquare")
			return AsciiString("Russell Square");
		return AsciiString::TheEmptyString;
	}
	const std::vector<FontSubstitute> &subs = it->second;
	size_t k = 0;
	while (k + 1 < subs.size() && subs[k].size < size)
		++k;
	const FontSubstitute &hi = subs[k];
	float given = hi.size > 0 ? size * hi.fontSize / hi.size : size;
	if (k > 0 && subs[k].size > subs[k - 1].size && size > subs[k - 1].size)
	{
		const FontSubstitute &lo = subs[k - 1];
		const float t = (size - lo.size) / (hi.size - lo.size);
		given = lo.fontSize + (hi.fontSize - lo.fontSize) * t;
	}
	size = given > 0 ? given : size;
	bold = hi.bold ? TRUE : FALSE;
	return AsciiString(hi.font.c_str());
}

// (R11.3, the user's issue 29) the layers of clips placed in 3D are drawn at twice the window's size (its pixels land
// on 2 x 2 of theirs: VK8_SetRenderTargetScale) and sampled down when put in the window: supersampled. The main menu's
// airship, its title and the edges of its shapes were jagged, the picture being drawn without smoothing and shrunk in
// perspective. GGC_RA3_LAYER_SS=<1..4> another factor (1: as before); a window too large for it (more than 8192 pixels
// across at that factor) has them at a smaller one.
unsigned layerScaleFor(unsigned width, unsigned height)
{
	static unsigned wanted = 0;
	if (!wanted)
	{
		const char *v = getenv("GGC_RA3_LAYER_SS");
		const int n = v && *v ? atoi(v) : 2;
		wanted = n < 1 ? 1u : n > 4 ? 4u : static_cast<unsigned>(n);
	}
	unsigned k = wanted;
	while (k > 1 && (width * k > 8192 || height * k > 8192))
		--k;
	return k;
}

class Canvas : public RA3AptCanvas
{
public:
	/// (2026-10-28) the map's streams are about to go: the atlases of their assets (their textures are destroyed)
	void forgetAtlases(const std::unordered_set<const Sage::Asset *> &going)
	{
		for (std::map<const Sage::Asset *, Atlas>::iterator it = m_atlases.begin(); it != m_atlases.end();)
			if (going.count(it->first))
				it = m_atlases.erase(it);
			else
				++it;
	}

	void begin(unsigned width, unsigned height)
	{
		m_width = width;
		m_height = height;
		m_level = 0;
		m_stencilCleared = false;
		++m_frame;
		m_nextLayer = 0;
		if (m_layerWidth != width || m_layerHeight != height)
		{
			// (R7.7) the window changed: new layers at its size
			for (VK8_Texture t : m_layerTargets)
				if (t)
					VK8_DestroyTexture(t);
			m_layerTargets.clear();
			m_layerWidth = width;
			m_layerHeight = height;
			m_layerScale = layerScaleFor(width, height);
		}
	}

	void end()
	{
		// text not drawn for a while: its strings go back
		for (std::map<std::string, Text>::iterator it = m_texts.begin(); it != m_texts.end();)
		{
			if (m_frame - it->second.used > 120)
			{
				if (TheDisplayStringManager)
				{
					TheDisplayStringManager->freeDisplayString(it->second.string);
					for (size_t l = 0; l < it->second.lines.size(); ++l)
						TheDisplayStringManager->freeDisplayString(it->second.lines[l]);
				}
				it = m_texts.erase(it);
			}
			else
				++it;
		}
	}

	virtual void triangles(const Vertex *v, size_t count, const Sage::Asset *texture, bool wrap = false) override
	{
		if (count < 3)
			return;
		VK8_Texture tex = 0;
		float w = 1, h = 1;
		if (texture)
		{
			const Atlas &a = atlas(texture);
			if (!a.texture)
				return;
			tex = a.texture;
			w = a.width;
			h = a.height;
		}
		m_vertices.resize(count);
		for (size_t k = 0; k < count; ++k)
		{
			GpuVertex &g = m_vertices[k];
			g.x = v[k].x;
			g.y = v[k].y;
			g.z = 0;
			g.rhw = v[k].w > 0 ? 1.0f / v[k].w : 1.0f;
			g.color = v[k].color;
			g.u = v[k].u / w;
			g.v = v[k].v / h;
		}
		submit(tex, DRAW, wrap);
	}

	// OpenCNC (E182 12-07, the interface package) the size of what text() drew last
	virtual bool lastTextSize(float &width, float &height) const override
	{
		width = m_lastTextWidth;
		height = m_lastTextHeight;
		return m_lastTextKnown;
	}

	// OpenCNC (Playtest-6 #6) the next text()'s leading (window pixels)
	virtual void textLeading(float pixels) override
	{
		m_textLeading = pixels;
	}

	// CC3 1.9 W3DAptDisplayString (0x00793586 / 0x007812C8): vertically center the next text() in [y0..y1]
	virtual void textVerticalCenter(bool on) override
	{
		m_textVerticalCenter = on;
	}

	// OpenCNC (E182 12-07, the interface package: R47D-11, the overhead ammo pips: RA3UIData::overlayDrawer) a part of a texture over
	// the scene, outside the interface's frame: in the window's pixels (its size given), no mask, no layer, its colours
	void overlay(const Sage::Asset *texture, const float uv[4], const float box[4], uint32_t argb, unsigned width, unsigned height)
	{
		const Atlas &a = atlas(texture);
		if (!a.texture || width < 2 || height < 2)
			return;
		const unsigned savedWidth = m_width, savedHeight = m_height, savedLevel = m_level;
		const bool savedLayer = m_inLayer, savedGray = m_gray;
		m_width = width;
		m_height = height;
		m_level = 0;
		m_inLayer = false;
		m_gray = false;
		const float xs[4] = {box[0], box[2], box[2], box[0]}, ys[4] = {box[1], box[1], box[3], box[3]};
		const float us[4] = {uv[0], uv[2], uv[2], uv[0]}, vs[4] = {uv[1], uv[1], uv[3], uv[3]};
		static const int CORNERS[6] = {0, 1, 2, 0, 2, 3};
		m_vertices.resize(6);
		for (int k = 0; k < 6; ++k)
		{
			GpuVertex &g = m_vertices[k];
			const int c = CORNERS[k];
			g.x = xs[c];
			g.y = ys[c];
			g.z = 0;
			g.rhw = 1.0f;
			g.color = argb;
			g.u = us[c] / a.width;
			g.v = vs[c] / a.height;
		}
		submit(a.texture, DRAW);
		m_width = savedWidth;
		m_height = savedHeight;
		m_level = savedLevel;
		m_inLayer = savedLayer;
		m_gray = savedGray;
	}

	virtual void grayscale(bool on) override
	{
		m_gray = on;
	}

	virtual void textClip(bool on, float x0, float y0, float x1, float y1) override
	{
		m_textClipOn = on;
		m_textClip.lo.x = static_cast<Int>(floorf(x0));
		m_textClip.lo.y = static_cast<Int>(floorf(y0));
		m_textClip.hi.x = static_cast<Int>(ceilf(x1));
		m_textClip.hi.y = static_cast<Int>(ceilf(y1));
	}

	// (R7.7) a picture file of the game's (a map's preview): its texture is made once (RA3Render::fileTexture)
	virtual void fileTriangles(const Vertex *v, size_t count, const std::string &file) override
	{
		if (count < 3)
			return;
		const VK8_Texture tex = static_cast<VK8_Texture>(RA3Render::fileTexture(file.c_str()));
		if (!tex)
			return;
		m_vertices.resize(count);
		for (size_t k = 0; k < count; ++k)
		{
			GpuVertex &g = m_vertices[k];
			g.x = v[k].x;
			g.y = v[k].y;
			g.z = 0;
			g.rhw = v[k].w > 0 ? 1.0f / v[k].w : 1.0f;
			g.color = v[k].color;
			g.u = v[k].u;
			g.v = v[k].v;
		}
		submit(tex, DRAW);
	}

	// (R7.7) a clip placed in 3D: drawn flat into a picture of the window's size, then put in the window through four
	// corners in perspective. Into the picture, colours go with their alpha (premultiplied): ONE, INVSRCALPHA puts it
	// in the window as it would have been drawn there.
	virtual bool beginLayer() override
	{
		if (m_inLayer || !VK8_IsReady() || m_width < 2 || m_height < 2)
			return false;
		if (m_nextLayer >= m_layerTargets.size())
			m_layerTargets.push_back(VK8_CreateRenderTarget(m_width * m_layerScale, m_height * m_layerScale));
		const VK8_Texture target = m_layerTargets[m_nextLayer];
		if (!target || !VK8_SetRenderTarget(target, 0))
			return false;
		// (R11.3) what is drawn in the window's pixels (here, and the text, the radar, a movie: Render2D) lands on the
		// layer's larger picture
		VK8_SetRenderTargetScale(static_cast<float>(m_layerScale));
		++m_nextLayer;
		m_layerTexture = target;
		VK8_Clear(GFXCLEAR_TARGET | GFXCLEAR_STENCIL | GFXCLEAR_ZBUFFER, 0x00000000, 1.0f, 0, nullptr, 0);
		m_savedLevel = m_level;
		m_savedStencilCleared = m_stencilCleared;
		m_level = 0;
		m_stencilCleared = true;
		m_inLayer = true;
		return true;
	}

	virtual void endLayer(const Vertex *corners, size_t count, uint32_t color) override
	{
		if (!m_inLayer)
			return;
		m_inLayer = false;
		VK8_SetRenderTarget(0, 0);
		m_level = m_savedLevel;
		m_stencilCleared = m_savedStencilCleared;
		// a fan of triangles through the corners, the colour multiplier with its alpha (premultiplied)
		if (count < 3)
			return;
		const uint32_t a = color >> 24;
		const uint32_t pre = (a << 24) | ((((color >> 16) & 255) * a / 255) << 16) | ((((color >> 8) & 255) * a / 255) << 8)
		                   | ((color & 255) * a / 255);
		m_vertices.resize(3 * (count - 2));
		for (size_t k = 0; k < m_vertices.size(); ++k)
		{
			const size_t t = k / 3, corner = k % 3 == 0 ? 0 : t + k % 3;
			const Vertex &c = corners[corner];
			GpuVertex &g = m_vertices[k];
			g.x = c.x;
			g.y = c.y;
			g.z = 0;
			g.rhw = c.w > 0 ? 1.0f / c.w : 1.0f;
			g.color = pre;
			g.u = c.u / static_cast<float>(m_layerWidth);
			g.v = c.v / static_cast<float>(m_layerHeight);
		}
		submit(m_layerTexture, COMPOSITE);
	}

	virtual void lines(const Vertex *v, size_t count, float width) override
	{
		// each line as a quad of its width (at least a pixel)
		const float half = (width < 1 ? 1.0f : width) * 0.5f;
		std::vector<Vertex> quads;
		for (size_t k = 0; k + 1 < count; k += 2)
		{
			const float dx = v[k + 1].x - v[k].x, dy = v[k + 1].y - v[k].y;
			const float len = sqrtf(dx * dx + dy * dy);
			if (len <= 0)
				continue;
			const float nx = -dy / len * half, ny = dx / len * half;
			Vertex a = v[k], b = v[k], c = v[k + 1], d = v[k + 1];
			a.x += nx; a.y += ny;
			b.x -= nx; b.y -= ny;
			c.x += nx; c.y += ny;
			d.x -= nx; d.y -= ny;
			const Vertex q[6] = {a, b, c, c, b, d};
			quads.insert(quads.end(), q, q + 6);
		}
		if (!quads.empty())
			triangles(quads.data(), quads.size(), nullptr);
	}

	virtual void mask(const Vertex *v, size_t count, bool push) override
	{
		if (!push && m_level == 0)
			return;
		if (!m_stencilCleared)
		{
			// (what the scene left in the stencil buffer)
			VK8_Clear(GFXCLEAR_STENCIL, 0, 1.0f, 0, nullptr, 0);
			m_stencilCleared = true;
		}
		if (count >= 3)
		{
			m_vertices.resize(count);
			for (size_t k = 0; k < count; ++k)
			{
				GpuVertex &g = m_vertices[k];
				g.x = v[k].x;
				g.y = v[k].y;
				g.z = 0;
				g.rhw = 1;
				g.color = 0xffffffff;
				g.u = g.v = 0;
			}
			submit(0, push ? MASK_PUSH : MASK_POP);
		}
		if (push)
			++m_level;
		else
			--m_level;
	}

	virtual void text(const UnicodeString &text, const AsciiString &font, float height, uint32_t color, float x0, float y0,
	                  float x1, float y1, unsigned align, bool wrap, unsigned style) override
	{
		m_lastTextKnown = false;	// (E182 12-07: lastTextSize)
		// OpenCNC (Playtest-6 #6) the leading given for this text (RA3AptPlayer: its field's 2 units), used once
		const int leading = m_textLeading > 0 ? static_cast<int>(floorf(m_textLeading + 0.5f)) : 0;
		m_textLeading = 0;
		const bool vcenter = m_textVerticalCenter;
		m_textVerticalCenter = false;
		if (!TheDisplayStringManager || !TheFontLibrary || height < 1)
			return;
		// (R10.7) the language's fonts for the interface's (the locale stream's FontSubstitution: the Chinese data's
		// Heiti for Red Alert, Lucida Sans...); (R7.7) else the interface's "Red Alert" is the game's Red Alert Extended
		// (data\fonts)
		float size = height;
		Bool bold = FALSE;
		AsciiString face = substituteFont(font, size, bold);
		if (face.isEmpty())
			face = font.compareNoCase("Red Alert") == 0 ? AsciiString("Red Alert Extended") : font;
		{
			static std::map<std::string, int> logged;
			char sizes[48];
			snprintf(sizes, sizeof(sizes), " (%g -> %g)", height, size);
			const std::string pair = std::string(font.str()) + " -> " + face.str() + sizes;
			if (logged.size() < 64 && ++logged[pair] == 1)
				fprintf(stderr, "[ra3apt] text font %s\n", pair.c_str());
		}
		// (GDI fonts: pixels = points * 96 / 72)
		int points = static_cast<int>(size * 0.75f + 0.5f);
		if (points < 1)
			points = 1;
		const int wrapWidth = wrap ? static_cast<int>(x1 - x0) : 0;
		char key[128];
		snprintf(key, sizeof(key), "%s|%d|%d|%d|%u|%d|", face.str(), points, bold ? 1 : 0, wrapWidth, align, leading);
		AsciiString a;
		a.translate(text);
		const std::string k = std::string(key) + a.str();
		std::map<std::string, Text>::iterator it = m_texts.find(k);
		if (it == m_texts.end())
		{
			Text t;
			t.string = TheDisplayStringManager->newDisplayString();
			if (!t.string)
				return;
			t.string->setFont(TheFontLibrary->getFont(face, points, bold));
			if (wrapWidth > 0)
			{
				t.string->setWordWrap(wrapWidth);
				if (align == 2 && RA3Profile::tiberiumCampaignUiActive())
					t.string->setWordWrapCentered(TRUE);
			}
			t.string->setAlignLineStart(align == 0 ? TRUE : FALSE);
			t.string->setText(text);
			// OpenCNC (E225 12-11, UI-1: issues 6 / 17) Chinese / Japanese broken between their characters (ra3CjkLines; the
			// string holds the text unbroken first: its widths); GGC_RA3_APT_CJK_WRAP_OLD=1: as before
			if (wrapWidth > 0 && ra3CjkWrapOn() && ra3HasCjk(text))
			{
				t.broken = true;
				if (align == 2)
					t.string->setWordWrapCentered(TRUE);	// (a centred field: each line centred, as Render2DSentenceClass does)
				t.string->setText(ra3CjkLines(*t.string, text, wrapWidth));
				// OpenCNC (Playtest-6 #6: Flash's EditText lines a leading apart, the Chinese font's lines touched) its lines
				// each a string of their own, drawn the leading apart (none given: the one string, as before)
				if (leading > 0)
				{
					const UnicodeString broken = t.string->getText();
					const WideChar *p = broken.str();
					const int n = broken.getLength();
					int from = 0;
					for (int i = 0; i <= n; ++i)
					{
						if (i < n && p[i] != L'\n')
							continue;
						UnicodeString line;
						for (int j = from; j < i; ++j)
							line.concat(p[j]);
						from = i + 1;
						DisplayString *ls = TheDisplayStringManager->newDisplayString();
						if (!ls)
							break;
						ls->setFont(TheFontLibrary->getFont(face, points, bold));
						ls->setAlignLineStart(align == 0 ? TRUE : FALSE);
						ls->setText(line);
						t.lines.push_back(ls);
					}
					t.leading = leading;
				}
			}
			// (12-24, the jammed radar's message) a text with line ends of its own, each of its lines within the field: each aligned by
			// itself (they were placed by the width of all in one line). GGC_RA3_APT_LINES_OLD=1: as before
			static const bool linesOld = getenv("GGC_RA3_APT_LINES_OLD") && getenv("GGC_RA3_APT_LINES_OLD")[0] == '1';
			if (!linesOld && !t.broken && align != 0 && wcschr(text.str(), L'\n') != nullptr)
			{
				UnicodeString line;
				bool fits = true;
				t.leading = leading;
				for (const WideChar *p = text.str(); ; ++p)
				{
					if (*p != L'\n' && *p != 0)
					{
						if (*p != L'\r')
							line.concat(*p);
						continue;
					}
					DisplayString *ls = TheDisplayStringManager->newDisplayString();
					if (!ls)
						break;
					ls->setFont(TheFontLibrary->getFont(face, points, bold));
					ls->setAlignLineStart(FALSE);
					ls->setText(line);
					t.lines.push_back(ls);
					fits = fits && (wrapWidth <= 0 || ls->getWidth() <= wrapWidth);
					line.clear();
					if (*p == 0)
						break;
				}
				if (!fits)
				{
					for (DisplayString *ls : t.lines)
						TheDisplayStringManager->freeDisplayString(ls);
					t.lines.clear();
				}
			}
			it = m_texts.insert(std::make_pair(k, t)).first;
		}
		it->second.used = m_frame;
		DisplayString *s = it->second.string;
		// OpenCNC (Playtest-6 #6) its lines one by one, the leading apart: each aligned in the field, the size theirs
		if (it->second.lines.size() > 1)
		{
			const std::vector<DisplayString *> &lines = it->second.lines;
			Int widest = 0, total = 0;
			for (size_t l = 0; l < lines.size(); ++l)
			{
				Int lw = 0, lh = 0;
				lines[l]->getSize(&lw, &lh);
				if (lh <= 0)
					lh = lines[l]->getFont() ? lines[l]->getFont()->height : 0;
				widest = lw > widest ? lw : widest;
				total += lh + (l > 0 ? it->second.leading : 0);
			}
			m_lastTextWidth = static_cast<float>(widest);
			m_lastTextHeight = static_cast<float>(total);
			m_lastTextKnown = true;
			const Color lineShadow = style ? (color & 0xff000000u) : 0;
			IRegion2D lineClip;
			if (m_textClipOn)
				lineClip = m_textClip;
			else
			{
				lineClip.lo.x = lineClip.lo.y = -100000;
				lineClip.hi.x = lineClip.hi.y = 100000;
			}
			float tx = 0.0f, ty = 0.0f;
			if (RA3TacticalUIData::tacticalUIDataOn() && RA3TacticalUIData::fontTranslation(face.str(), tx, ty))
			{
				tx *= size;
				ty *= size;
			}
			float lineY = vcenter ? (y0 + ((y1 - y0) - m_lastTextHeight) * 0.5f) : y0;
			for (size_t l = 0; l < lines.size(); ++l)
			{
				Int lw = 0, lh = 0;
				lines[l]->getSize(&lw, &lh);
				if (lh <= 0)
					lh = lines[l]->getFont() ? lines[l]->getFont()->height : 0;
				float lineX = x0;
				if (align == 1)
					lineX = x1 - static_cast<float>(lw);
				else if (align == 2)
					lineX = (x0 + x1 - static_cast<float>(lw)) * 0.5f;
				lines[l]->setClipRegion(&lineClip);
				const Int lx = static_cast<Int>(floorf(lineX + tx + 0.5f));
				const Int ly = static_cast<Int>(floorf(lineY + ty + 0.5f));
				if (style == 1)
					lines[l]->drawOutlined(lx, ly, color, lineShadow);
				else
					lines[l]->draw(lx, ly, color, lineShadow);
				lineY += static_cast<float>(lh + it->second.leading);
			}
			return;
		}
		// OpenCNC (E182 12-07, the interface package: the tooltip's blocks sized to their text) its size as drawn (its lines wrapped)
		{
			Int drawnWidth = 0, drawnHeight = 0;
			s->getSize(&drawnWidth, &drawnHeight);
			m_lastTextWidth = static_cast<float>(drawnWidth);
			m_lastTextHeight = static_cast<float>(drawnHeight);
			m_lastTextKnown = true;
		}
		// (R10.7: the rectangle is inside the field's gutter already)
		float x = x0;
		// OpenCNC (E225 12-11, UI-1 phase B: a centred message box's Chinese text went off the window) a text broken into lines here:
		// its widest line's width (its lines centred in it), not all its letters' in one line (was: const, getWidth only)
		float textWidth = static_cast<float>(s->getWidth());
		if (it->second.broken || (wrapWidth > 0 && RA3Profile::tiberiumCampaignUiActive()))
		{
			Int brokenW = 0, brokenH = 0;
			s->getSize(&brokenW, &brokenH);
			textWidth = static_cast<float>(brokenW);
		}
		if (align == 1)
			x = x1 - textWidth;
		else if (align == 2)
			x = (x0 + x1 - textWidth) * 0.5f;
		// (outlined and drop-shadowed text: a black shadow a pixel down and right)
		const Color shadow = style ? (color & 0xff000000u) : 0;
		// (R7.7) inside the masks' rectangle, if any (the text renderer has no stencil)
		IRegion2D clip;
		if (m_textClipOn)
			clip = m_textClip;
		else
		{
			clip.lo.x = clip.lo.y = -100000;
			clip.hi.x = clip.hi.y = 100000;
		}
		s->setClipRegion(&clip);
		float drawX = x;
		float drawY = vcenter ? (y0 + ((y1 - y0) - m_lastTextHeight) * 0.5f) : y0;
		if (RA3TacticalUIData::tacticalUIDataOn())
		{
			float tx = 0.0f, ty = 0.0f;
			if (RA3TacticalUIData::fontTranslation(face.str(), tx, ty))
			{
				drawX += tx * size;
				drawY += ty * size;
			}
		}
		const Int px = static_cast<Int>(floorf(drawX + 0.5f));
		const Int py = static_cast<Int>(floorf(drawY + 0.5f));
		if (style == 1)
			s->drawOutlined(px, py, color, shadow);
		else
			s->draw(px, py, color, shadow);
	}

	virtual void surface(const std::string &name, float x0, float y0, float x1, float y1) override
	{
		// (R7.6) the radar (W3DRadar: the terrain, the objects, the shroud, its events and the view's box)
		if (name == "radar" && TheRadar)
		{
			const Int x = static_cast<Int>(floorf(x0 + 0.5f)), y = static_cast<Int>(floorf(y0 + 0.5f));
			const Int w = static_cast<Int>(floorf(x1 + 0.5f)) - x, h = static_cast<Int>(floorf(y1 + 0.5f)) - y;
			if (w > 0 && h > 0)
				TheRadar->draw(x, y, w, h);
		}
		// (R11.3) a movie the interface shows in a box (the unit profile's: GameClient/RA3Movie.h)
		else if (name == "movie")
			RA3Movie::draw(static_cast<Int>(floorf(x0 + 0.5f)), static_cast<Int>(floorf(y0 + 0.5f)),
			               static_cast<Int>(floorf(x1 + 0.5f)), static_cast<Int>(floorf(y1 + 0.5f)));
	}

private:
	enum Mode
	{
		DRAW,
		MASK_PUSH,
		MASK_POP,
		COMPOSITE,		///< (R7.7) a layer's picture (premultiplied)
	};
	struct Atlas
	{
		VK8_Texture texture = 0;
		float width = 1, height = 1;
	};
	struct Text
	{
		DisplayString *string = nullptr;
		unsigned used = 0;
		bool broken = false;	// OpenCNC (E225 12-11, UI-1) its lines broken here (ra3CjkLines)
		std::vector<DisplayString *> lines;	// OpenCNC (Playtest-6 #6) those lines, each its own, when a leading was given
		int leading = 0;
	};

	const Atlas &atlas(const Sage::Asset *a)
	{
		std::map<const Sage::Asset *, Atlas>::iterator it = m_atlases.find(a);
		if (it != m_atlases.end())
			return it->second;
		Atlas at;
		// (R7.7: an OnDemandTexture too, its DDS file from its cdata file)
		unsigned w = 0, h = 0;
		at.texture = RA3Render::assetTexture(a, w, h);
		at.width = w ? static_cast<float>(w) : 1.0f;
		at.height = h ? static_cast<float>(h) : 1.0f;
		return m_atlases[a] = at;
	}

	void submit(VK8_Texture texture, Mode mode, bool wrap = false)
	{
		VK8_DrawCall call;
		memset(&call, 0, sizeof(call));
		call.layout.stride = sizeof(GpuVertex);
		call.layout.positionType = VK8_POSITION_XYZRHW;
		call.layout.diffuseOffset = 16;
		call.layout.specularOffset = -1;
		call.layout.normalOffset = 0;
		call.layout.texCoordOffset[0] = 20;
		call.layout.texCoordSize[0] = 2;
		for (int t = 1; t < VK8_MAX_TEXCOORDS; ++t)
			call.layout.texCoordOffset[t] = -1;
		call.topology = VK8_TOPOLOGY_TRIANGLE_LIST;
		call.vertices = m_vertices.data();
		call.vertexCount = static_cast<unsigned>(m_vertices.size());
		for (int i = 0; i < 4; ++i)
			call.wvp[i * 5] = call.worldView[i * 5] = 1.0f;
		call.viewport.width = m_width;
		call.viewport.height = m_height;
		call.viewport.maxZ = 1.0f;

		VK8_RenderState &s = call.state;
		s.cullMode = VK8_CULL_NONE;
		s.fillMode = GFXFILL_SOLID;
		s.zEnable = 0;
		s.zWriteEnable = 0;
		s.zFunc = GFXCMP_ALWAYS;
		s.alphaBlendEnable = 1;
		s.srcBlend = mode == COMPOSITE ? GFXBLEND_ONE : GFXBLEND_SRCALPHA;
		s.destBlend = GFXBLEND_INVSRCALPHA;
		s.blendOp = GFXBLENDOP_ADD;
		if (m_inLayer)
		{
			// (into a layer: its alpha as coverage, the colours premultiplied)
			s.srcBlendAlpha = GFXBLEND_ONE;
			s.destBlendAlpha = GFXBLEND_INVSRCALPHA;
		}
		s.alphaFunc = GFXCMP_ALWAYS;
		s.colorWriteMask = (mode == DRAW || mode == COMPOSITE) ? 0xF : 0;
		s.textureFactor = 0xffffffff;
		s.stencilFunc = GFXCMP_EQUAL;
		s.stencilRef = m_level;
		s.stencilMask = 0xFF;
		s.stencilWriteMask = (mode == DRAW || mode == COMPOSITE) ? 0 : 0xFF;
		s.stencilFail = GFXSTENCILOP_KEEP;
		s.stencilZFail = GFXSTENCILOP_KEEP;
		s.stencilPass = mode == MASK_PUSH ? GFXSTENCILOP_INCRSAT : mode == MASK_POP ? GFXSTENCILOP_DECRSAT : GFXSTENCILOP_KEEP;
		s.stencilEnable = ((mode != DRAW && mode != COMPOSITE) || m_level > 0) ? 1 : 0;

		for (int t = 0; t < VK8_MAX_STAGES; ++t)
		{
			VK8_TextureStage &st = call.stages[t];
			st.colorOp = GFXTOP_DISABLE;
			st.alphaOp = GFXTOP_DISABLE;
			st.colorArg1 = st.alphaArg1 = GFXTA_TEXTURE;
			st.colorArg2 = st.alphaArg2 = GFXTA_CURRENT;
			st.resultArg = GFXTA_CURRENT;
			st.texCoordIndex = static_cast<unsigned>(t);
			st.addressU = st.addressV = (t == 0 && wrap) ? GFXTADDRESS_WRAP : GFXTADDRESS_CLAMP;
			st.magFilter = st.minFilter = GFXTEXF_LINEAR;
			st.mipFilter = GFXTEXF_NONE;
			st.maxAnisotropy = 1;
		}
		VK8_TextureStage &st = call.stages[0];
		if (texture && m_gray && mode == DRAW)
		{
			// (R10.12) in shades of grey, as Render2DClass's grayscale images: 0.5 + texture / 2 (into the temporary
			// register, with the texture's alpha times the vertices'), its dot product with the texture factor (whose
			// colour is 0.5 + the brightness weights / 4: 0.299, 0.587, 0.114), times the vertices' colour, the alpha
			// kept
			s.textureFactor = 0x80A5CA8E;
			st.texture = texture;
			st.colorOp = GFXTOP_MULTIPLYADD;
			st.colorArg0 = GFXTA_TFACTOR | GFXTA_ALPHAREPLICATE;
			st.colorArg1 = GFXTA_TEXTURE;
			st.colorArg2 = GFXTA_TFACTOR | GFXTA_ALPHAREPLICATE;
			st.alphaOp = GFXTOP_MODULATE;
			st.alphaArg1 = GFXTA_TEXTURE;
			st.alphaArg2 = GFXTA_DIFFUSE;
			st.resultArg = GFXTA_TEMP;
			VK8_TextureStage &dot = call.stages[1];
			dot.colorOp = GFXTOP_DOTPRODUCT3;
			dot.colorArg1 = GFXTA_TEMP;
			dot.colorArg2 = GFXTA_TFACTOR;
			dot.alphaOp = GFXTOP_SELECTARG1;
			dot.alphaArg1 = GFXTA_TEMP;
			VK8_TextureStage &tint = call.stages[2];
			tint.colorOp = GFXTOP_MODULATE;
			tint.colorArg1 = GFXTA_CURRENT;
			tint.colorArg2 = GFXTA_DIFFUSE;
			tint.alphaOp = GFXTOP_SELECTARG1;
			tint.alphaArg1 = GFXTA_TEMP;
		}
		else if (texture)
		{
			st.texture = texture;
			st.colorOp = st.alphaOp = GFXTOP_MODULATE;
			st.colorArg1 = st.alphaArg1 = GFXTA_TEXTURE;
			st.colorArg2 = st.alphaArg2 = GFXTA_DIFFUSE;
		}
		else
		{
			st.colorOp = st.alphaOp = GFXTOP_SELECTARG1;
			st.colorArg1 = st.alphaArg1 = GFXTA_DIFFUSE;
		}
		VK8_DrawPrimitives(&call);
	}

	unsigned m_width = 0, m_height = 0;
	unsigned m_level = 0;			///< masks over what is drawn now
	bool m_stencilCleared = false;
	// (R7.7) layers: render targets of the window's size, one for each clip in 3D drawn this frame
	std::vector<VK8_Texture> m_layerTargets;
	unsigned m_layerWidth = 0, m_layerHeight = 0;
	unsigned m_layerScale = 1;		///< (R11.3) the layers' pictures: the window's size times this
	size_t m_nextLayer = 0;
	VK8_Texture m_layerTexture = 0;
	bool m_inLayer = false;
	bool m_gray = false;		///< (R10.12) the textured triangles in shades of grey (grayscale)
	bool m_lastTextKnown = false;	///< (E182 12-07) lastTextSize: what text() drew last
	float m_textLeading = 0;	///< OpenCNC (Playtest-6 #6) textLeading: the next text()'s
	bool m_textVerticalCenter = false;	///< CC3 1.9 W3DAptDisplayString (0x007812C8): center next text() in [y0..y1]
	float m_lastTextWidth = 0, m_lastTextHeight = 0;
	unsigned m_savedLevel = 0;
	bool m_savedStencilCleared = false;
	unsigned m_frame = 0;
	std::vector<GpuVertex> m_vertices;
	std::map<const Sage::Asset *, Atlas> m_atlases;
	std::map<std::string, Text> m_texts;
	bool m_textClipOn = false;		///< (R7.7) texts keep inside m_textClip (masks)
	IRegion2D m_textClip;
};

Canvas g_canvas;

void forgetAtlases(const std::unordered_set<const Sage::Asset *> &going)
{
	g_canvas.forgetAtlases(going);
}
const bool s_forgets = (RA3Render::whenMapAssetsGo(&forgetAtlases), true);
/// OpenCNC (E182 12-07, the interface package: R47D-11) the drawables' overhead ammo pips (Drawable.cpp): RA3UIData::overlayDrawer
void drawOverlay(const Sage::Asset *texture, const float uv[4], const float box[4], uint32_t argb)
{
	if (texture && VK8_IsReady() && TheDisplay)
		g_canvas.overlay(texture, uv, box, argb, TheDisplay->getWidth(), TheDisplay->getHeight());
}
const bool s_overlay = (RA3UIData::overlayDrawer = &drawOverlay, true);

/// (R7.7) the game's fonts (Misc.big: data\fonts\*.ttf, RefPack-compressed) for this process only, so that the
/// interface's text fields get them by name: Red Alert Extended, Lucida Sans (and Demibold, Unicode), Courier New.
/// (0.2.6) Command & Conquer 3's and Kane's Wrath's: Russell Square (russellsquare.ttf, at the top of Misc.big);
/// Tiberian Twilight's: every data\fonts\*.ttf.
void registerFonts()
{
	static bool done = false;
	if (done || !TheFileSystem)
		return;
	done = true;
	std::vector<std::string> fonts;
	const Sage::Game game = Sage::currentGame();
	if (game == Sage::Game::TiberiumWars || game == Sage::Game::KanesWrath)
	{
		fonts.push_back("russellsquare.ttf");
		FilenameList list;
		TheFileSystem->getFileListInDirectory("data\\fonts\\", "*.ttf", list, FALSE);
		for (FilenameList::const_iterator it = list.begin(); it != list.end(); ++it)
			fonts.push_back(it->str());
	}
	else if (game == Sage::Game::TiberianTwilight)
	{
		FilenameList list;
		TheFileSystem->getFileListInDirectory("data\\fonts\\", "*.ttf", list, FALSE);
		for (FilenameList::const_iterator it = list.begin(); it != list.end(); ++it)
			fonts.push_back(it->str());
	}
	else
	{
		fonts = {"data\\fonts\\red alert extended.ttf", "data\\fonts\\lsans.ttf", "data\\fonts\\lsansd.ttf",
		         "data\\fonts\\l_10646.ttf", "data\\fonts\\cour.ttf", "data\\fonts\\courbd.ttf"};
		// (R10.7) and the language's (the Chinese data's AR Heiti: data\fonts\bhei00m.ttf, bhei01b.ttf)
		FilenameList list;
		TheFileSystem->getFileListInDirectory("data\\fonts\\", "*.ttf", list, FALSE);
		for (FilenameList::const_iterator it = list.begin(); it != list.end(); ++it)
		{
			AsciiString lower = *it;
			lower.toLower();
			bool known = false;
			for (const std::string &f : fonts)
				known = known || lower.endsWith(f.c_str() + strlen("data\\fonts\\"));
			if (!known)
				fonts.push_back(it->str());
		}
	}
	int added = 0;
	for (const std::string &name : fonts)
	{
		File *f = TheFileSystem->openFile(name.c_str(), File::READ | File::BINARY);
		if (!f)
			continue;
		const Int size = f->size();
		std::vector<uint8_t> data(size > 0 ? static_cast<size_t>(size) : 1);
		const bool read = size > 0 && f->read(data.data(), size) == size;
		f->close();
		if (!read)
			continue;
		if (Sage::isRefPack(data.data(), data.size()))
		{
			std::vector<uint8_t> expanded;
			std::string error;
			if (!Sage::refPackDecompress(data.data(), data.size(), expanded, error))
				continue;
			data.swap(expanded);
		}
		DWORD fonts = 0;
		if (AddFontMemResourceEx(data.data(), static_cast<DWORD>(data.size()), nullptr, &fonts) && fonts > 0)
			++added;
	}
	DEBUG_LOG(("RA3AptRender: %d of the game's fonts added", added));
	fprintf(stderr, "[ra3apt] %d of the game's fonts added\n", added);
}

} // namespace

void RA3AptRender::draw(unsigned screenWidth, unsigned screenHeight)
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only)
		return;
	RA3UI *ui = RA3UI::instance();
	if (!ui)
		return;
	registerFonts();
	{
		PerfStats::PartScope perf(PerfStats::PART_UI_SCRIPTS);	// (R7.8 (4) -perfReport)
		ui->update(screenWidth, screenHeight);
	}
	RA3AptPlayer &player = ui->player();
	if (player.empty() || !VK8_IsReady())
		return;
	g_canvas.begin(screenWidth, screenHeight);
	player.draw(g_canvas, screenWidth, screenHeight);
	g_canvas.end();
}
