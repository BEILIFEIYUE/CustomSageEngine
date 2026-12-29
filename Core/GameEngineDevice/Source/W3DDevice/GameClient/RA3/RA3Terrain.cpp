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

// RA3Terrain.cpp -- Red Alert 3 terrain textures for the engine's terrain. See RA3Terrain.h.

#include "W3DDevice/GameClient/RA3/RA3Terrain.h"

#include "Common/SageAssetManager.h"

#include <cstdio>
#include <cstring>

namespace RA3Terrain
{

namespace
{

uint32_t rd32(const uint8_t *p)
{
	uint32_t v;
	memcpy(&v, p, 4);
	return v;
}

uint16_t rd16(const uint8_t *p)
{
	return static_cast<uint16_t>(p[0] | (p[1] << 8));
}

// --- DXT (BC1 / BC3) -------------------------------------------------------------------------
void color565(uint16_t v, uint8_t out[3])
{
	const unsigned r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
	out[0] = static_cast<uint8_t>((b << 3) | (b >> 2));
	out[1] = static_cast<uint8_t>((g << 2) | (g >> 4));
	out[2] = static_cast<uint8_t>((r << 3) | (r >> 2));
}

/// one 4x4 block into 16 BGRA pixels; alpha: the BC3 alpha block (nullptr for BC1)
void decodeBlock(const uint8_t *colour, const uint8_t *alpha, uint8_t out[16][4])
{
	const uint16_t c0 = rd16(colour), c1 = rd16(colour + 2);
	uint8_t pal[4][4];
	color565(c0, pal[0]);
	color565(c1, pal[1]);
	pal[0][3] = pal[1][3] = 255;
	if (alpha || c0 > c1)
	{
		for (int k = 0; k < 3; ++k)
		{
			pal[2][k] = static_cast<uint8_t>((2 * pal[0][k] + pal[1][k]) / 3);
			pal[3][k] = static_cast<uint8_t>((pal[0][k] + 2 * pal[1][k]) / 3);
		}
		pal[2][3] = pal[3][3] = 255;
	}
	else
	{
		for (int k = 0; k < 3; ++k)
			pal[2][k] = static_cast<uint8_t>((pal[0][k] + pal[1][k]) / 2);
		pal[2][3] = 255;
		pal[3][0] = pal[3][1] = pal[3][2] = pal[3][3] = 0;
	}
	const uint32_t bits = rd32(colour + 4);
	for (int i = 0; i < 16; ++i)
		memcpy(out[i], pal[(bits >> (2 * i)) & 3], 4);
	if (!alpha)
		return;
	unsigned a[8];
	a[0] = alpha[0];
	a[1] = alpha[1];
	if (a[0] > a[1])
		for (int i = 1; i < 7; ++i)
			a[i + 1] = ((7 - i) * a[0] + i * a[1]) / 7;
	else
	{
		for (int i = 1; i < 5; ++i)
			a[i + 1] = ((5 - i) * a[0] + i * a[1]) / 5;
		a[6] = 0;
		a[7] = 255;
	}
	uint64_t abits = 0;
	for (int i = 0; i < 6; ++i)
		abits |= static_cast<uint64_t>(alpha[2 + i]) << (8 * i);
	for (int i = 0; i < 16; ++i)
		out[i][3] = static_cast<uint8_t>(a[(abits >> (3 * i)) & 7]);
}

struct Region
{
	const uint8_t *dds = nullptr;
	uint32_t ddsSize = 0;
	int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
};

/// the atlas region of a texture of the loaded map(s)
bool findRegion(const char *name, Region &out)
{
	SageAssetManager *mgr = SageAssetManager::mapManager();
	if (!mgr)
		return false;
	const uint32_t id = Sage::instanceHash(name);
	Sage::AssetDatabase &db = mgr->database();
	for (const Sage::Asset *a : db.all(Sage::hash("TerrainTextureAtlas")))
	{
		if (!db.ensureData(a) || a->size < 28)
			continue;
		const uint32_t count = a->u32(4);
		const uint8_t *tiles = static_cast<const uint8_t *>(a->pointer(8));
		const uint8_t *dds = static_cast<const uint8_t *>(a->pointer(12));
		const uint32_t ddsSize = a->u32(16);
		if (!tiles || !dds || static_cast<uint64_t>(tiles - a->data) + 12ull * count > a->size ||
		    static_cast<uint64_t>(dds - a->data) + ddsSize > a->size)
			continue;
		for (uint32_t i = 0; i < count; ++i)
		{
			const uint8_t *t = tiles + 12 * i;
			if (rd32(t) != id)
				continue;
			out.dds = dds;
			out.ddsSize = ddsSize;
			out.x0 = rd16(t + 4);
			out.y0 = rd16(t + 6);
			out.x1 = rd16(t + 8);
			out.y1 = rd16(t + 10);
			return out.x1 > out.x0 && out.y1 > out.y0;
		}
	}
	return false;
}

} // namespace

bool atlas(Atlas &out)
{
	SageAssetManager *mgr = SageAssetManager::mapManager();
	if (!mgr)
		return false;
	Sage::AssetDatabase &db = mgr->database();
	for (const Sage::Asset *a : db.all(Sage::hash("TerrainTextureAtlas")))
	{
		if (!db.ensureData(a) || a->size < 28)
			continue;
		const uint8_t *base = static_cast<const uint8_t *>(a->pointer(12));
		const uint8_t *normal = static_cast<const uint8_t *>(a->pointer(20));
		const uint32_t baseSize = a->u32(16), normalSize = a->u32(24);
		if (!base || !normal || static_cast<uint64_t>(base - a->data) + baseSize > a->size ||
		    static_cast<uint64_t>(normal - a->data) + normalSize > a->size || baseSize < 128 || normalSize < 128 ||
		    memcmp(base, "DDS ", 4) != 0 || memcmp(normal, "DDS ", 4) != 0)
			continue;
		out.base = base;
		out.baseSize = baseSize;
		out.normal = normal;
		out.normalSize = normalSize;
		out.height = static_cast<int>(rd32(base + 12));
		out.width = static_cast<int>(rd32(base + 16));
		return out.width > 0 && out.height > 0;
	}
	return false;
}

bool atlasRegion(const char *name, int &x0, int &y0, int &x1, int &y1)
{
	Region r;
	if (!name || !findRegion(name, r))
		return false;
	x0 = r.x0;
	y0 = r.y0;
	x1 = r.x1;
	y1 = r.y1;
	return true;
}

bool ddsPixels(const uint8_t *dds, uint32_t size, int &width, int &height, std::vector<uint8_t> &bgra)
{
	if (!dds || size < 128 || memcmp(dds, "DDS ", 4) != 0 || !(rd32(dds + 80) & 4))
		return false;
	const uint32_t h = rd32(dds + 12), w = rd32(dds + 16), fourcc = rd32(dds + 84);
	const bool bc1 = fourcc == 0x31545844, bc3 = fourcc == 0x35545844 || fourcc == 0x34545844;
	const uint32_t blockBytes = bc1 ? 8 : 16, across = (w + 3) / 4, down = (h + 3) / 4;
	if ((!bc1 && !bc3) || w == 0 || h == 0 || w > 4096 || h > 4096 || 128ull + static_cast<uint64_t>(across) * down * blockBytes > size)
		return false;
	width = static_cast<int>(w);
	height = static_cast<int>(h);
	bgra.resize(static_cast<size_t>(w) * h * 4);
	uint8_t px[16][4];
	for (uint32_t by = 0; by < down; ++by)
		for (uint32_t bx = 0; bx < across; ++bx)
		{
			const uint8_t *b = dds + 128 + (static_cast<size_t>(by) * across + bx) * blockBytes;
			decodeBlock(bc1 ? b : b + 8, bc1 ? nullptr : b, px);
			for (uint32_t i = 0; i < 16; ++i)
			{
				const uint32_t x = bx * 4 + (i & 3), y = by * 4 + (i >> 2);
				if (x < w && y < h)
					memcpy(&bgra[(static_cast<size_t>(y) * w + x) * 4], px[i], 4);
			}
		}
	return true;
}

bool texturePixels(const char *name, int size, std::vector<uint8_t> &bgra)
{
	Region r;
	if (!name || size <= 0 || !findRegion(name, r) || r.ddsSize < 128 || memcmp(r.dds, "DDS ", 4) != 0)
		return false;
	const uint32_t height = rd32(r.dds + 12), width = rd32(r.dds + 16);
	const uint32_t pfFlags = rd32(r.dds + 80), fourcc = rd32(r.dds + 84);
	const bool bc1 = (pfFlags & 4) && fourcc == 0x31545844;                                    // DXT1
	const bool bc3 = (pfFlags & 4) && (fourcc == 0x35545844 || fourcc == 0x34545844);          // DXT5 / DXT4
	if ((!bc1 && !bc3) || r.x1 > static_cast<int>(width) || r.y1 > static_cast<int>(height))
		return false;
	const uint32_t blockBytes = bc1 ? 8 : 16;
	const uint32_t blocksPerRow = (width + 3) / 4;
	if (128ull + static_cast<uint64_t>(blocksPerRow) * ((height + 3) / 4) * blockBytes > r.ddsSize)
		return false;
	const uint8_t *data = r.dds + 128;

	// the region, top row first (as in the atlas)
	const int w = r.x1 - r.x0, h = r.y1 - r.y0;
	std::vector<uint8_t> region(static_cast<size_t>(w) * h * 4);
	uint8_t px[16][4];
	for (int by = r.y0 / 4; by < (r.y1 + 3) / 4; ++by)
		for (int bx = r.x0 / 4; bx < (r.x1 + 3) / 4; ++bx)
		{
			const uint8_t *b = data + (static_cast<size_t>(by) * blocksPerRow + bx) * blockBytes;
			decodeBlock(bc1 ? b : b + 8, bc1 ? nullptr : b, px);
			for (int i = 0; i < 16; ++i)
			{
				const int x = bx * 4 + (i & 3) - r.x0, y = by * 4 + (i >> 2) - r.y0;
				if (x >= 0 && y >= 0 && x < w && y < h)
					memcpy(&region[(static_cast<size_t>(y) * w + x) * 4], px[i], 4);
			}
		}

	// to size x size, bottom row first; the textures are opaque
	bgra.resize(static_cast<size_t>(size) * size * 4);
	for (int y = 0; y < size; ++y)
		for (int x = 0; x < size; ++x)
		{
			const int sx = x * w / size, sy = (size - 1 - y) * h / size;
			uint8_t *d = &bgra[(static_cast<size_t>(y) * size + x) * 4];
			memcpy(d, &region[(static_cast<size_t>(sy) * w + sx) * 4], 4);
			d[3] = 255;
		}
	return true;
}

MapEnvironment &mapEnvironment()
{
	static MapEnvironment env;
	return env;
}

MapPostEffects &mapPostEffects()
{
	static MapPostEffects effects;
	return effects;
}

MapWaterSettings &mapWaterSettings()
{
	static MapWaterSettings settings;
	return settings;
}

void reset()
{
	mapEnvironment() = MapEnvironment();
	mapPostEffects() = MapPostEffects();
	mapWaterSettings() = MapWaterSettings();
}

} // namespace RA3Terrain
