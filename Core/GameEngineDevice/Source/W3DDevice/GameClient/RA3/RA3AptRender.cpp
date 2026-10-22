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
#include "Common/GlobalData.h"
#include "Common/SageW3D.h"
#include "GameClient/DisplayString.h"
#include "GameClient/DisplayStringManager.h"
#include "GameClient/GameFont.h"
#include "GameClient/RA3Apt.h"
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
			g.rhw = 1;
			g.color = v[k].color;
			g.u = v[k].u / w;
			g.v = v[k].v / h;
		}
		submit(tex, DRAW);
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
		// (GDI fonts: pixels = points * 96 / 72)
		int points = static_cast<int>(height * 0.75f + 0.5f);
		if (points < 1)
			points = 1;
		const int wrapWidth = wrap ? static_cast<int>(x1 - x0) : 0;
		char key[96];
		snprintf(key, sizeof(key), "%s|%d|%d|", font.str(), points, wrapWidth);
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
			t.string->setFont(TheFontLibrary->getFont(font, points, FALSE));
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
		s->draw(static_cast<Int>(floorf(x + 0.5f)), static_cast<Int>(floorf(y0 + gutter + 0.5f)), color, shadow);
	}

private:
	enum Mode
	{
		DRAW,
		MASK_PUSH,
		MASK_POP,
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
		const uint8_t *dds = nullptr;
		uint32_t size = 0;
		if (Sage::textureDDS(*a, dds, size))
		{
			uint32_t w = 0, h = 0;
			memcpy(&h, dds + 12, 4);
			memcpy(&w, dds + 16, 4);
			at.width = w ? static_cast<float>(w) : 1.0f;
			at.height = h ? static_cast<float>(h) : 1.0f;
			at.texture = RA3Render::assetTexture(a);
		}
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
		s.srcBlend = GFXBLEND_SRCALPHA;
		s.destBlend = GFXBLEND_INVSRCALPHA;
		s.blendOp = GFXBLENDOP_ADD;
		s.alphaFunc = GFXCMP_ALWAYS;
		s.colorWriteMask = mode == DRAW ? 0xF : 0;
		s.textureFactor = 0xffffffff;
		s.stencilFunc = GFXCMP_EQUAL;
		s.stencilRef = m_level;
		s.stencilMask = 0xFF;
		s.stencilWriteMask = mode == DRAW ? 0 : 0xFF;
		s.stencilFail = GFXSTENCILOP_KEEP;
		s.stencilZFail = GFXSTENCILOP_KEEP;
		s.stencilPass = mode == MASK_PUSH ? GFXSTENCILOP_INCRSAT : mode == MASK_POP ? GFXSTENCILOP_DECRSAT : GFXSTENCILOP_KEEP;
		s.stencilEnable = (mode != DRAW || m_level > 0) ? 1 : 0;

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
	unsigned m_frame = 0;
	std::vector<GpuVertex> m_vertices;
	std::map<const Sage::Asset *, Atlas> m_atlases;
	std::map<std::string, Text> m_texts;
};

Canvas g_canvas;
bool g_started = false;

void say(const char *fmt, const char *arg)
{
	DEBUG_LOG((fmt, arg));
	fprintf(stderr, "[ra3apt] ");
	fprintf(stderr, fmt, arg);
	fprintf(stderr, "\n");
	fflush(stderr);
}

/// -ra3apt <screen>[@<frame or label>][,...]
void start(RA3AptPlayer &player)
{
	const std::string list = TheGlobalData->m_ra3Apt.str();
	for (size_t s = 0; s <= list.size();)
	{
		size_t e = list.find(',', s);
		if (e == std::string::npos)
			e = list.size();
		const std::string one = list.substr(s, e - s);
		s = e + 1;
		if (one.empty())
			continue;
		const size_t at = one.find('@');
		const std::string file = one.substr(0, at);
		if (!player.show(file.c_str()))
		{
			say("cannot show %s", (file + ": " + player.lastError()).c_str());
			continue;
		}
		say("showing %s", file.c_str());
		if (at != std::string::npos)
		{
			const std::string where = one.substr(at + 1);
			RA3AptClip *root = player.root(file.c_str());
			const bool ok = !where.empty() && where.find_first_not_of("0123456789") == std::string::npos
				? root->gotoFrame(static_cast<uint32_t>(atoi(where.c_str())))
				: root->gotoLabel(where.c_str());
			if (!ok)
				say("no frame %s", where.c_str());
		}
	}
}

} // namespace

void RA3AptRender::draw(unsigned screenWidth, unsigned screenHeight)
{
	if (!TheGlobalData || !TheGlobalData->m_ra3Only)
		return;
	if (!g_started && TheGlobalData->m_ra3Apt.isEmpty())
		return;
	RA3AptPlayer *player = RA3AptPlayer::instance();
	if (!player)
		return;
	if (!g_started)
	{
		g_started = true;
		start(*player);
	}
	if (player->empty() || !VK8_IsReady())
		return;
	g_canvas.begin(screenWidth, screenHeight);
	player->draw(g_canvas, screenWidth, screenHeight);
	g_canvas.end();
}
