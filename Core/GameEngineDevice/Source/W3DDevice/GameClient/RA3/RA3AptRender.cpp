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
#include "Common/SageAssetDatabase.h"
#include "Common/SageGame.h"
#include "Common/Radar.h"
#include "Common/SageW3D.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/RA3Apt.h"
#include "GameClient/RA3UI.h"
#include "gfxprogram.h"
#include "gfxtypes.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace
{

/// a vertex as the backend takes it: window pixels (XYZRHW), D3D colour (ARGB), texture coordinates
struct GpuVertex
{
	float x, y, z, rhw;
	uint32_t color;
	float u, v;
};

class Canvas : public RA3AptCanvas
{
public:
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
					TheDisplayStringManager->freeDisplayString(it->second.string);
				it = m_texts.erase(it);
			}
			else
				++it;
		}
	}

	virtual void triangles(const Vertex *v, size_t count, const Sage::Asset *texture) override
	{
		if (count < 3)
			return;
		float w = 1, h = 1;
		VK8_Texture tex = 0;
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
		submit(tex, DRAW);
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
			m_layerTargets.push_back(VK8_CreateRenderTarget(m_width, m_height));
		const VK8_Texture target = m_layerTargets[m_nextLayer];
		if (!target || !VK8_SetRenderTarget(target, 0))
			return false;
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

	virtual void endLayer(const Vertex corners[4], uint32_t color) override
	{
		if (!m_inLayer)
			return;
		m_inLayer = false;
		VK8_SetRenderTarget(0, 0);
		m_level = m_savedLevel;
		m_stencilCleared = m_savedStencilCleared;
		// two triangles through the corners, the colour multiplier with its alpha (premultiplied)
		const uint32_t a = color >> 24;
		const uint32_t pre = (a << 24) | ((((color >> 16) & 255) * a / 255) << 16) | ((((color >> 8) & 255) * a / 255) << 8)
		                   | ((color & 255) * a / 255);
		const int order[6] = {0, 1, 2, 0, 2, 3};
		m_vertices.resize(6);
		for (int k = 0; k < 6; ++k)
		{
			const Vertex &c = corners[order[k]];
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
		if (!TheDisplayStringManager || !TheFontLibrary || height < 1)
			return;
		// (R7.7) the interface's "Red Alert" is the game's Red Alert Extended (data\fonts)
		const AsciiString face = font.compareNoCase("Red Alert") == 0 ? AsciiString("Red Alert Extended") : font;
		// (GDI fonts: pixels = points * 96 / 72)
		int points = static_cast<int>(height * 0.75f + 0.5f);
		if (points < 1)
			points = 1;
		const int wrapWidth = wrap ? static_cast<int>(x1 - x0) : 0;
		char key[96];
		snprintf(key, sizeof(key), "%s|%d|%d|", face.str(), points, wrapWidth);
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
			t.string->setFont(TheFontLibrary->getFont(face, points, FALSE));
			if (wrapWidth > 0)
				t.string->setWordWrap(wrapWidth);
			t.string->setText(text);
			it = m_texts.insert(std::make_pair(k, t)).first;
		}
		it->second.used = m_frame;
		DisplayString *s = it->second.string;
		// (Flash's text fields keep 2 pixels of their font's 12 free around the text)
		const float gutter = height / 6.0f;
		float x = x0 + gutter;
		const float textWidth = static_cast<float>(s->getWidth());
		if (align == 1)
			x = x1 - gutter - textWidth;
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
		s->draw(static_cast<Int>(floorf(x + 0.5f)), static_cast<Int>(floorf(y0 + gutter + 0.5f)), color, shadow);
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

	void submit(VK8_Texture texture, Mode mode)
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
			st.addressU = st.addressV = GFXTADDRESS_CLAMP;
			st.magFilter = st.minFilter = GFXTEXF_LINEAR;
			st.mipFilter = GFXTEXF_NONE;
			st.maxAnisotropy = 1;
		}
		VK8_TextureStage &st = call.stages[0];
		if (texture)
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
	size_t m_nextLayer = 0;
	VK8_Texture m_layerTexture = 0;
	bool m_inLayer = false;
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
		fonts.push_back("russellsquare.ttf");
	else if (game == Sage::Game::TiberianTwilight)
	{
		FilenameList list;
		TheFileSystem->getFileListInDirectory("data\\fonts\\", "*.ttf", list, FALSE);
		for (FilenameList::const_iterator it = list.begin(); it != list.end(); ++it)
			fonts.push_back(it->str());
	}
	else
		fonts = {"data\\fonts\\red alert extended.ttf", "data\\fonts\\lsans.ttf", "data\\fonts\\lsansd.ttf",
		         "data\\fonts\\l_10646.ttf", "data\\fonts\\cour.ttf", "data\\fonts\\courbd.ttf"};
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
