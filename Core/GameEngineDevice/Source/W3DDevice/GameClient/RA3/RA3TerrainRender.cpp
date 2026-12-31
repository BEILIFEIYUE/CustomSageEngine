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

// RA3TerrainRender.cpp -- see RA3TerrainRender.h.

#include <windows.h>

#include <string>

#include <string>

#include "GameLogic/RA3Scripts.h"
#include "W3DDevice/GameClient/W3DWorldExtension.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"

#include "Common/MapObject.h"
#include "Common/SageAssetDatabase.h"
#include "Common/SageAssetManager.h"
#include "Common/SageTokenized.h"
#include "Common/SageW3D.h"
#include "Common/SageGame.h"
#include "GameClient/ClientRandomValue.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3Terrain.h"
#include "W3DDevice/GameClient/RA3/RA3TrackMarks.h"
#include "W3DDevice/GameClient/TileData.h"
#include "W3DDevice/GameClient/WorldHeightMap.h"
#include "WW3D2/camera.h"
#include "WW3D2/ww3d.h"
#include "WWMath/matrix4.h"

#include "gfxprogram.h"

#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <string>
#include <vector>

extern "C" void VK8_DumpNextFrame(const char *name);

namespace RA3TerrainRender
{

namespace
{

const int CHUNK = 32;                 // cells per chunk side

// (windows.h has min / max macros)
inline int lesser(int a, int b) { return a < b ? a : b; }
inline int greater(int a, int b) { return a > b ? a : b; }
inline float lesserf(float a, float b) { return a < b ? a : b; }
inline float greaterf(float a, float b) { return a > b ? a : b; }
const float UV_SCALE = 30000.0f;      // Terrain.fx divides the texture coordinates by this

struct Vertex
{
	float position[4];                // x, y, z, weight 1 + 1
	uint8_t normal[4];                // (n + 1) * 100, weight 2 + 1
	float uv[3][2];                   // tile, blend 1, blend 2 (atlas UV * 30000)
};
static_assert(sizeof(Vertex) == 44, "the vertex layout the attributes describe");

/// a vertex of a cliff cell (Terrain.fx technique Cliff, VS_Default: unpacked, the texture's own UVs)
struct CliffVertex
{
	float position[3];
	float normal[3];
	float uv[2];
};
static_assert(sizeof(CliffVertex) == 32, "the vertex layout the attributes describe");

/// a chunk's cliff cells of one texture class
struct CliffPart
{
	int textureClass = -1;
	unsigned long long vertexBuffer = 0, indexBuffer = 0;
	unsigned vertexCount = 0, indexCount = 0;
};

struct Chunk
{
	bool built = false;
	unsigned long long vertexBuffer = 0, indexBuffer = 0;
	unsigned vertexCount = 0, indexCount = 0;
	std::vector<CliffPart> cliffs;
	float lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
};

/// the stand-alone texture of a class a cliff cell uses (its TGA in Terrain.big) and its normal map
struct CliffTexture
{
	bool tried = false;
	unsigned long long base = 0, normal = 0;
};

/// a texture class's tiles in the atlas
struct ClassPlace
{
	bool valid = false;
	int firstTile = 0, numTiles = 0, width = 1;     // in tiles
	float x0 = 0, y0 = 0;                           // atlas pixels, top left
	float tilePixels = 64;
};

/// (V4, step 3) a scorch mark (TerrainScorch)
struct Scorch
{
	float x = 0, y = 0, radius = 10;
	int type = 1;                                   // 1..16
	float turnX = 1, turnY = 0;                     // its angle's cosine and sine
	float turn = 0;
};

/// (V4, step 3) a decal for a while (DynamicDecal)
struct Decal
{
	float x = 0, y = 0;
	DecalSpec spec;
	unsigned long long texture = 0;
	float start = 0;                                // effect seconds it shows from
};

struct State
{
	std::deque<Scorch> scorches;
	std::deque<Decal> decals;
	unsigned long long scorchBase = 0, scorchNormal = 0;
	bool scorchLooked = false;
	std::vector<signed char> textureClassKind;     // per texture class: its TerrainClassType (-1 not looked up)
	WorldHeightMap *map = nullptr;
	int width = 0, height = 0;                      // vertices
	int chunksX = 0, chunksY = 0;
	std::vector<Chunk> chunks;
	unsigned long long baseTexture = 0, normalTexture = 0;
	float atlasWidth = 1, atlasHeight = 1;
	std::vector<ClassPlace> classes;
	std::vector<short> tileClass;                   // tile (index >> 2) -> class, -1 none
	std::vector<CliffTexture> cliffTextures;        // per class
	int cliffCells = 0;
	bool failed = false;                            // this map cannot be drawn this way
	bool logged = false;
};
State g;

void destroy()
{
	for (Chunk &c : g.chunks)
	{
		RA3Render::destroyBuffer(c.vertexBuffer);
		RA3Render::destroyBuffer(c.indexBuffer);
		for (CliffPart &p : c.cliffs)
		{
			RA3Render::destroyBuffer(p.vertexBuffer);
			RA3Render::destroyBuffer(p.indexBuffer);
		}
	}
	for (CliffTexture &t : g.cliffTextures)
	{
		RA3Render::destroyTexture(t.base);
		RA3Render::destroyTexture(t.normal);
	}
	RA3Render::destroyTexture(g.baseTexture);
	RA3Render::destroyTexture(g.normalTexture);
	g = State();
}

/// the atlas textures and where each texture class sits in the atlas
bool prepare(WorldHeightMap *map)
{
	RA3Terrain::Atlas atlas;
	if (!RA3Terrain::atlas(atlas))
		return false;
	g.baseTexture = RA3Render::createTexture(atlas.base, atlas.baseSize, "terrain atlas");
	g.normalTexture = RA3Render::createTexture(atlas.normal, atlas.normalSize, "terrain normal atlas");
	if (!g.baseTexture || !g.normalTexture)
		return false;
	g.atlasWidth = (float)atlas.width;
	g.atlasHeight = (float)atlas.height;
	g.tileClass.assign(NUM_SOURCE_TILES, -1);
	int placed = 0;
	for (Int i = 0; i < map->getTextureClassCount(); ++i)
	{
		const TXTextureClass &tc = map->getTextureClassInfo(i);
		ClassPlace place;
		int x0, y0, x1, y1;
		if (tc.width > 0 && RA3Terrain::atlasRegion(tc.name.str(), x0, y0, x1, y1))
		{
			place.valid = true;
			place.firstTile = tc.firstTile;
			place.numTiles = tc.numTiles;
			place.width = tc.width;
			place.x0 = (float)x0;
			place.y0 = (float)y0;
			place.tilePixels = (float)(x1 - x0) / tc.width;
			for (int t = tc.firstTile; t < tc.firstTile + tc.numTiles && t < NUM_SOURCE_TILES; ++t)
				if (t >= 0)
					g.tileClass[t] = (short)i;
			++placed;
		}
		g.classes.push_back(place);
	}
	g.cliffTextures.assign(g.classes.size(), CliffTexture());
	fprintf(stderr, "[ra3terrain] atlas %dx%d, %d of %d textures placed\n", atlas.width, atlas.height, placed,
	        (int)map->getTextureClassCount());
	fflush(stderr);
	return placed > 0;
}

/// a 24 / 32-bit uncompressed TGA (RefPack-compressed in the archive) as a DDS (A8R8G8B8 with
/// mipmaps, rows top down) in memory; empty when it cannot be read
std::vector<uint8_t> tgaAsDDS(const std::string &path)
{
	std::vector<uint8_t> file, out;
	SageAssetManager *mgr = SageAssetManager::mapManager();
	if (!mgr || !mgr->files().read(path, file))
	{
		if (!TheSageAssetManager || mgr == TheSageAssetManager || !TheSageAssetManager->files().read(path, file))
			return out;
	}
	if (Sage::isRefPack(file.data(), file.size()))
	{
		std::vector<uint8_t> expanded;
		std::string error;
		if (!Sage::refPackDecompress(file.data(), file.size(), expanded, error))
			return out;
		file.swap(expanded);
	}
	if (file.size() < 18)
		return out;
	const unsigned idLength = file[0], colorMap = file[1], type = file[2];
	const unsigned w = file[12] | (file[13] << 8), h = file[14] | (file[15] << 8), bpp = file[16], desc = file[17];
	const size_t pixelBytes = bpp / 8;
	const size_t start = 18 + idLength;
	if (colorMap || type != 2 || (bpp != 24 && bpp != 32) || !w || !h || w > 4096 || h > 4096 ||
	    file.size() < start + (size_t)w * h * pixelBytes)
		return out;
	// level 0, BGRA, top row first
	std::vector<uint8_t> level((size_t)w * h * 4);
	const bool topDown = (desc & 0x20) != 0;
	for (unsigned y = 0; y < h; ++y)
	{
		const uint8_t *src = &file[start + (size_t)(topDown ? y : h - 1 - y) * w * pixelBytes];
		uint8_t *dst = &level[(size_t)y * w * 4];
		for (unsigned x = 0; x < w; ++x, src += pixelBytes, dst += 4)
		{
			dst[0] = src[0];
			dst[1] = src[1];
			dst[2] = src[2];
			dst[3] = pixelBytes == 4 ? src[3] : 255;
		}
	}
	unsigned levels = 1;
	for (unsigned m = w > h ? w : h; m > 1; m >>= 1)
		++levels;
	out.assign(128, 0);
	auto put = [&](size_t off, uint32_t v) { memcpy(&out[off], &v, 4); };
	memcpy(&out[0], "DDS ", 4);
	put(4, 124);
	put(8, 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000);     // caps, height, width, pixel format, mipmap count
	put(12, h);
	put(16, w);
	put(28, levels);
	put(76, 32);
	put(80, 0x41);                                    // RGB with alpha
	put(88, 32);
	put(92, 0x00ff0000);
	put(96, 0x0000ff00);
	put(100, 0x000000ff);
	put(104, 0xff000000);
	put(108, 0x1000 | 0x400000 | 0x8);
	unsigned lw = w, lh = h;
	for (unsigned m = 0; m < levels; ++m)
	{
		out.insert(out.end(), level.begin(), level.end());
		if (m + 1 == levels)
			break;
		// the next level: 2 x 2 box filter
		const unsigned nw = lw > 1 ? lw / 2 : 1, nh = lh > 1 ? lh / 2 : 1;
		std::vector<uint8_t> next((size_t)nw * nh * 4);
		for (unsigned y = 0; y < nh; ++y)
			for (unsigned x = 0; x < nw; ++x)
				for (unsigned c = 0; c < 4; ++c)
				{
					const unsigned x0 = lesser(2 * x, lw - 1), x1 = lesser(2 * x + 1, lw - 1);
					const unsigned y0 = lesser(2 * y, lh - 1), y1 = lesser(2 * y + 1, lh - 1);
					const unsigned sum = level[((size_t)y0 * lw + x0) * 4 + c] + level[((size_t)y0 * lw + x1) * 4 + c] +
					                     level[((size_t)y1 * lw + x0) * 4 + c] + level[((size_t)y1 * lw + x1) * 4 + c];
					next[((size_t)y * nw + x) * 4 + c] = (uint8_t)((sum + 2) / 4);
				}
		level.swap(next);
		lw = nw;
		lh = nh;
	}
	return out;
}

/// the stand-alone textures of a class (for its cliff cells): the TerrainAsset's texture is
/// art\terrain\<name>.tga or T<name>.tga (Terrain.xml), its normal map <that>_nrm.tga
const CliffTexture *cliffTexture(int textureClass, const WorldHeightMap *map)
{
	if (textureClass < 0 || textureClass >= (int)g.cliffTextures.size())
		return nullptr;
	CliffTexture &t = g.cliffTextures[textureClass];
	if (!t.tried)
	{
		t.tried = true;
		std::string name = map->getTextureClassInfo(textureClass).name.str();
		for (char &ch : name)
			ch = (char)tolower((unsigned char)ch);
		for (const char *prefix : {"", "t"})
		{
			const std::string base = std::string("art\\terrain\\") + prefix + name;
			std::vector<uint8_t> dds = tgaAsDDS(base + ".tga");
			if (dds.empty())
				continue;
			std::vector<uint8_t> nrm = tgaAsDDS(base + "_nrm.tga");
			t.base = RA3Render::createTexture(dds.data(), dds.size(), (base + ".tga").c_str());
			t.normal = nrm.empty() ? 0 : RA3Render::createTexture(nrm.data(), nrm.size(), (base + "_nrm.tga").c_str());
			break;
		}
		fprintf(stderr, "[ra3terrain] cliff texture %s: %s\n", name.c_str(), t.base ? (t.normal ? "found" : "found, no normal map") : "missing");
		fflush(stderr);
	}
	return t.base ? &t : nullptr;
}

/// the atlas UVs (* UV_SCALE) of a cell's corners (SW, SE, NE, NW) for a tile index; false when unknown
bool cellUV(Short tileIndex, float uv[4][2])
{
	const int tile = tileIndex >> 2;
	if (tile < 0 || tile >= (int)g.tileClass.size() || g.tileClass[tile] < 0)
		return false;
	const ClassPlace &c = g.classes[g.tileClass[tile]];
	const int t = tile - c.firstTile, col = t % c.width, row = t / c.width;
	const float cell = c.tilePixels / 2;
	// tile rows count from the bottom of the texture (TileData order); bit 1: the right half,
	// bit 2: the upper half of the tile
	const float px = c.x0 + col * c.tilePixels + ((tileIndex & 1) ? cell : 0);
	const float top = c.y0 + (c.width - row - 1) * c.tilePixels + ((tileIndex & 2) ? 0 : cell);
	const float u0 = px / g.atlasWidth * UV_SCALE, u1 = (px + cell) / g.atlasWidth * UV_SCALE;
	const float vTop = top / g.atlasHeight * UV_SCALE, vBottom = (top + cell) / g.atlasHeight * UV_SCALE;
	uv[0][0] = u0; uv[0][1] = vBottom;     // SW
	uv[1][0] = u1; uv[1][1] = vBottom;     // SE
	uv[2][0] = u1; uv[2][1] = vTop;        // NE
	uv[3][0] = u0; uv[3][1] = vTop;        // NW
	return true;
}

/// the blend weights at the corners (SW, SE, NE, NW) of a blend layer (Terrain.fx BLENDWEIGHT_LUT,
/// minus 1); 0 everywhere for none
void blendWeights(const TBlendTileInfo &b, float w[4])
{
	const bool inv = (b.inverted & INVERTED_MASK) != 0, lng = b.longDiagonal != 0;
	static const float NONE[4] = {0, 0, 0, 0};
	static const float H[2][4] = {{0, 1, 1, 0}, {1, 0, 0, 1}};
	static const float V[2][4] = {{0, 0, 1, 1}, {1, 1, 0, 0}};
	static const float RD[2][2][4] = {{{-1, 0, 1, 0}, {0, 1, 0, -1}}, {{0, 1, 2, 1}, {1, 2, 1, 0}}};
	static const float LD[2][2][4] = {{{0, -1, 0, 1}, {1, 0, -1, 0}}, {{1, 0, 1, 2}, {2, 1, 0, 1}}};
	const float *src = NONE;
	if (b.customBlendEdgeClass >= 0)
		src = NONE;
	else if (b.horiz)
		src = H[inv];
	else if (b.vert)
		src = V[inv];
	else if (b.rightDiagonal)
		src = RD[lng][inv];
	else if (b.leftDiagonal)
		src = LD[lng][inv];
	memcpy(w, src, sizeof(float) * 4);
}

float heightAt(WorldHeightMap *map, int x, int y)
{
	x = x < 0 ? 0 : (x >= g.width ? g.width - 1 : x);
	y = y < 0 ? 0 : (y >= g.height ? g.height - 1 : y);
	return map->getHeight(x, y) * MAP_HEIGHT_SCALE;
}

void build(WorldHeightMap *map, int chunkX, int chunkY, Chunk &c)
{
	c.built = true;
	const int border = map->getBorderSizeInline();
	const int x0 = chunkX * CHUNK, y0 = chunkY * CHUNK;
	const int x1 = lesser(x0 + CHUNK, g.width - 1), y1 = lesser(y0 + CHUNK, g.height - 1);
	std::vector<Vertex> vertices;
	std::vector<uint16_t> indices;
	vertices.reserve((size_t)(x1 - x0) * (y1 - y0) * 4);
	indices.reserve((size_t)(x1 - x0) * (y1 - y0) * 6);
	c.lo[0] = c.lo[1] = c.lo[2] = 1e30f;
	c.hi[0] = c.hi[1] = c.hi[2] = -1e30f;
	static const int CX[4] = {0, 1, 1, 0}, CY[4] = {0, 0, 1, 1};     // SW, SE, NE, NW
	// cliff cells by texture class: their vertices and indices
	std::vector<int> cliffClasses;
	std::vector<std::vector<CliffVertex>> cliffVertices;
	std::vector<std::vector<uint16_t>> cliffIndices;
	const int cliffInfoCount = map->getCliffInfoCount();
	for (int y = y0; y < y1; ++y)
		for (int x = x0; x < x1; ++x)
		{
			const int ndx = y * g.width + x;
			float uv[3][4][2];
			if (!cellUV(map->getTileIndexAt(ndx), uv[0]))
				continue;
			float w[2][4] = {{0, 0, 0, 0}, {0, 0, 0, 0}};
			const Short blends[2] = {map->getBlendIndexAt(ndx), map->getExtraBlendIndexAt(ndx)};
			for (int layer = 0; layer < 2; ++layer)
			{
				memcpy(uv[1 + layer], uv[0], sizeof(uv[0]));
				if (blends[layer] <= 0)
					continue;
				const TBlendTileInfo &b = map->getBlendTileInfo(blends[layer]);
				if (cellUV((Short)b.blendNdx, uv[1 + layer]))
					blendWeights(b, w[layer]);
			}
			// the corners: positions and the normals from the slope around them
			float pos[4][3], nrm[4][3];
			for (int k = 0; k < 4; ++k)
			{
				const int vx = x + CX[k], vy = y + CY[k];
				pos[k][0] = (vx - border) * MAP_XY_FACTOR;
				pos[k][1] = (vy - border) * MAP_XY_FACTOR;
				pos[k][2] = heightAt(map, vx, vy);
				const float dx = (heightAt(map, vx + 1, vy) - heightAt(map, vx - 1, vy)) / (2 * MAP_XY_FACTOR);
				const float dy = (heightAt(map, vx, vy + 1) - heightAt(map, vx, vy - 1)) / (2 * MAP_XY_FACTOR);
				const float len = sqrtf(dx * dx + dy * dy + 1);
				nrm[k][0] = -dx / len;
				nrm[k][1] = -dy / len;
				nrm[k][2] = 1 / len;
				for (int j = 0; j < 3; ++j)
				{
					c.lo[j] = lesserf(c.lo[j], pos[k][j]);
					c.hi[j] = greaterf(c.hi[j], pos[k][j]);
				}
			}
			// two triangles, split along the diagonal the map chose for the cell (as the engine does);
			// counter-clockwise seen from above
			static const uint16_t SPLIT[2][6] = {{0, 1, 2, 0, 2, 3}, {0, 1, 3, 1, 2, 3}};
			const uint16_t *q = SPLIT[map->getFlipState(x, y) ? 1 : 0];
			const uint16_t first = (uint16_t)vertices.size();
			for (int k = 0; k < 4; ++k)
			{
				Vertex v;
				memcpy(v.position, pos[k], sizeof(pos[k]));
				v.position[3] = w[0][k] + 1;
				for (int j = 0; j < 3; ++j)
					v.normal[j] = (uint8_t)lroundf((nrm[k][j] + 1) * 100);
				v.normal[3] = (uint8_t)(w[1][k] + 1);
				for (int layer = 0; layer < 3; ++layer)
				{
					v.uv[layer][0] = uv[layer][k][0];
					v.uv[layer][1] = uv[layer][k][1];
				}
				vertices.push_back(v);
			}
			for (int i = 0; i < 6; ++i)
				indices.push_back((uint16_t)(first + q[i]));

			// a cliff cell: its texture again, mapped as the map says (in units of the texture,
			// repeating), drawn over the tile (technique Cliff)
			const int cliff = map->getCliffInfoIndexAt(ndx);
			if (cliff > 0 && cliff < cliffInfoCount)
			{
				const TCliffInfo &info = map->getCliffInfo(cliff);
				const int tile = info.tileIndex >> 2;
				const int cls = tile >= 0 && tile < (int)g.tileClass.size() ? g.tileClass[tile] : -1;
				if (cliffTexture(cls, map))
				{
					size_t part = 0;
					while (part < cliffClasses.size() && cliffClasses[part] != cls)
						++part;
					if (part == cliffClasses.size())
					{
						cliffClasses.push_back(cls);
						cliffVertices.emplace_back();
						cliffIndices.emplace_back();
					}
					std::vector<CliffVertex> &cv = cliffVertices[part];
					const float cu[4] = {info.u0, info.u1, info.u2, info.u3}, cvv[4] = {info.v0, info.v1, info.v2, info.v3};
					const uint16_t cfirst = (uint16_t)cv.size();
					for (int k = 0; k < 4; ++k)
					{
						CliffVertex v;
						memcpy(v.position, pos[k], sizeof(pos[k]));
						memcpy(v.normal, nrm[k], sizeof(nrm[k]));
						v.uv[0] = cu[k];
						v.uv[1] = cvv[k];
						cv.push_back(v);
					}
					for (int i = 0; i < 6; ++i)
						cliffIndices[part].push_back((uint16_t)(cfirst + q[i]));
					++g.cliffCells;
				}
			}
		}
	for (size_t part = 0; part < cliffClasses.size(); ++part)
	{
		CliffPart p;
		p.textureClass = cliffClasses[part];
		p.vertexBuffer = RA3Render::createBuffer(cliffVertices[part].data(), cliffVertices[part].size() * sizeof(CliffVertex));
		p.indexBuffer = RA3Render::createBuffer(cliffIndices[part].data(), cliffIndices[part].size() * sizeof(uint16_t));
		p.vertexCount = (unsigned)cliffVertices[part].size();
		p.indexCount = (unsigned)cliffIndices[part].size();
		if (p.vertexBuffer && p.indexBuffer)
			c.cliffs.push_back(p);
		else
		{
			RA3Render::destroyBuffer(p.vertexBuffer);
			RA3Render::destroyBuffer(p.indexBuffer);
		}
	}
	if (indices.empty())
		return;
	c.vertexBuffer = RA3Render::createBuffer(vertices.data(), vertices.size() * sizeof(Vertex));
	c.indexBuffer = RA3Render::createBuffer(indices.data(), indices.size() * sizeof(uint16_t));
	if (!c.vertexBuffer || !c.indexBuffer)
	{
		RA3Render::destroyBuffer(c.vertexBuffer);
		RA3Render::destroyBuffer(c.indexBuffer);
		c.vertexBuffer = c.indexBuffer = 0;
		return;
	}
	c.vertexCount = (unsigned)vertices.size();
	c.indexCount = (unsigned)indices.size();
}

/// whether a box can be seen: not all of its corners outside one clip plane (D3D clip space)
bool visible(const RA3Render::Mat &vp, const float lo[3], const float hi[3])
{
	int outside[6] = {0, 0, 0, 0, 0, 0};
	for (int k = 0; k < 8; ++k)
	{
		const float p[3] = {(k & 1) ? hi[0] : lo[0], (k & 2) ? hi[1] : lo[1], (k & 4) ? hi[2] : lo[2]};
		float c[4];
		for (int j = 0; j < 4; ++j)
			c[j] = p[0] * vp.m[0][j] + p[1] * vp.m[1][j] + p[2] * vp.m[2][j] + vp.m[3][j];
		outside[0] += c[0] < -c[3];
		outside[1] += c[0] > c[3];
		outside[2] += c[1] < -c[3];
		outside[3] += c[1] > c[3];
		outside[4] += c[2] < 0;
		outside[5] += c[2] > c[3];
	}
	for (int i = 0; i < 6; ++i)
		if (outside[i] == 8)
			return false;
	return true;
}


bool drawView(WorldHeightMap *map, const RA3Render::View &view, bool reflection, float waterLevel = 200.0f);

/// the chunk at (cx, cy) when a view sees it (built the first time it is seen), else null
Chunk *seenChunk(WorldHeightMap *map, int cx, int cy, const RA3Render::Mat &viewProj, unsigned &built)
{
	Chunk &c = g.chunks[(size_t)cy * g.chunksX + cx];
	if (!c.built)
	{
		// (the box of a chunk not built yet: its cells' area, any height)
		const int border = map->getBorderSizeInline();
		const float lo[3] = {(cx * CHUNK - border) * MAP_XY_FACTOR, (cy * CHUNK - border) * MAP_XY_FACTOR, -1000};
		const float hi[3] = {((cx + 1) * CHUNK - border) * MAP_XY_FACTOR, ((cy + 1) * CHUNK - border) * MAP_XY_FACTOR, 5000};
		if (!visible(viewProj, lo, hi))
			return nullptr;
		build(map, cx, cy, c);
		++built;
	}
	return c.indexCount && visible(viewProj, c.lo, c.hi) ? &c : nullptr;
}

} // namespace

// (as RA3ModelDraw::renderPass)
void makeView(CameraClass *camera, RA3Render::View &view)
{
	Matrix3D v;
	camera->Get_View_Matrix(&v);
	Matrix4x4 p;
	camera->Get_Gfx_Projection_Matrix(&p);
	const Matrix4x4 v4(v);
	const Matrix4x4 vp = p * v4;                // column vectors: clip = P * V * world
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 4; ++j)
		{
			view.viewProj.m[i][j] = vp[j][i];
			view.viewMat.m[i][j] = v4[j][i];
			view.proj.m[i][j] = p[j][i];
		}
	view.hasCameraMatrices = true;
	const Vector3 eye = camera->Get_Position();
	view.eye[0] = eye.X;
	view.eye[1] = eye.Y;
	view.eye[2] = eye.Z;
	int width = 0, height = 0, bits = 0;
	bool windowed = true;
	WW3D::Get_Render_Target_Resolution(width, height, bits, windowed);
	Vector2 vmin, vmax;
	camera->Get_Viewport(vmin, vmax);
	view.x = (unsigned)(vmin.X * width);
	view.y = (unsigned)(vmin.Y * height);
	view.width = (unsigned)((vmax.X - vmin.X) * width);
	view.height = (unsigned)((vmax.Y - vmin.Y) * height);
	camera->Get_Zbuffer_Range(view.minZ, view.maxZ);
	view.time = RA3Render::effectTime();   // (not the machine's uptime: see RA3Render::clientSeconds)
}

void cameraMatrices(CameraClass *camera, RA3Render::Mat &view, RA3Render::Mat &projection)
{
	Matrix3D v;
	camera->Get_View_Matrix(&v);
	Matrix4x4 p;
	camera->Get_Gfx_Projection_Matrix(&p);
	const Matrix4x4 v4(v);
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 4; ++j)
		{
			view.m[i][j] = v4[j][i];       // (row vectors: the transposes)
			projection.m[i][j] = p[j][i];
		}
}

bool draw(WorldHeightMap *map, CameraClass *camera)
{
	if (!map || !camera || !RA3Render::ready())
		return false;
	if (map != g.map || map->getXExtent() != g.width || map->getYExtent() != g.height)
	{
		destroy();
		g.map = map;
		g.width = map->getXExtent();
		g.height = map->getYExtent();
		g.chunksX = (g.width - 1 + CHUNK - 1) / CHUNK;
		g.chunksY = (g.height - 1 + CHUNK - 1) / CHUNK;
		g.chunks.assign((size_t)greater(0, g.chunksX * g.chunksY), Chunk());
		g.failed = g.chunks.empty() || !prepare(map);
	}
	if (g.failed)
		return false;
	if (RA3Scripts::terrainHidden())
		return true;
	RA3Render::View view;
	makeView(camera, view);
	// CSE_RA3_BURST=<from>,<count>[,<every>]: count of the frames drawn from the from-th on (every every-th) saved as
	// VK8_DUMP_DIR\burst_<n>_<ms>.jpg (<ms>: the effects' time), to see how the clouds and the waves move from frame to frame
	static int burstFrom = -1, burstCount = 0, burstEvery = 1, drawn = 0;
	if (burstFrom < 0)
	{
		burstFrom = 0;
		if (const char *e = getenv("CSE_RA3_BURST"))
			if (sscanf(e, "%d,%d,%d", &burstFrom, &burstCount, &burstEvery) < 2)
				burstCount = 0;
		if (burstEvery < 1)
			burstEvery = 1;
	}
	if (burstCount > 0 && drawn >= burstFrom && drawn < burstFrom + burstCount * burstEvery && (drawn - burstFrom) % burstEvery == 0)
	{
		char name[64];
		snprintf(name, sizeof(name), "burst_%04d_%08u.jpg", (drawn - burstFrom) / burstEvery, (unsigned)(view.time * 1000.0f + 0.5f));
		VK8_DumpNextFrame(name);
	}
	++drawn;
	return drawView(map, view, false);
}

void drawReflection(const RA3Render::View &view, float waterLevel)
{
	if (g.map && !g.failed && !g.chunks.empty() && !RA3Scripts::terrainHidden())
		drawView(g.map, view, true, waterLevel);
}

namespace
{

/// (R10.19) the point lights that reach a chunk (its box's sphere): the glow of muzzle flashes and fires on the ground
void pointLightsOf(RA3Render::EffectDraw &fx, const Chunk &c)
{
	float center[3], r2 = 0;
	for (int k = 0; k < 3; ++k)
	{
		center[k] = 0.5f * (c.lo[k] + c.hi[k]);
		const float h = 0.5f * (c.hi[k] - c.lo[k]);
		r2 += h * h;
	}
	fx.pointLightsAt(center, sqrtf(r2));
}

/// (V4, step 3) the scorch marks (TerrainScorch): each a grid over the ground around it (its height and normal looked up
/// at every vertex, as the original's terrain-hugging decal), drawn with Terrain.fx technique Scorch (VS_TerrainScorch:
/// position, packed normal, colour, UV * 30000, packed tangent and binormal; blended over the ground with a depth bias)
/// and EXScorch01 (16 marks, 4 x 4) with its normal map. CSE_RA3_SCORCH=0: none
struct ScorchVertex
{
	float position[4];
	uint8_t normal[4];
	uint8_t color[4];
	float uv[2];
	uint8_t tangent[4];
	uint8_t binormal[4];
};

#include "RA3TerrainRenderOld.inl"

//-------------------------------------------------------------------------------------------------
/// CSE_RA3_SCORCH_MARKS_OLD=1 (and Command & Conquer 3, Kane's Wrath): a scorch mark at any height but none over water, never turned, on a grid of its own, the oldest first
static bool scorchMarksOn()
{
	static const bool old = getenv("CSE_RA3_SCORCH_MARKS_OLD") && getenv("CSE_RA3_SCORCH_MARKS_OLD")[0] == '1';
	return !old && RA3Pathfinder::ra3Rules4Game() && !Sage::tiberiumGame();
}

//-------------------------------------------------------------------------------------------------
/** 5DE5D0, 5D11D0 (E1): the newest first, each over the grid's own corners round it, a foot above them; the picture spans those and is turned by
	* its angle; no more than 24576 corners and 147450 indices together */
void scorchGrids(WorldHeightMap *map, std::vector<ScorchVertex> &vertices, std::vector<uint32_t> &indices)
{
	auto pack = [](float v) { return (uint8_t)(int)((v + 1.0f) * 100.0f); };
	const int border = map->getBorderSizeInline(), across = map->getXExtent(), up = map->getYExtent();
	for (size_t at = g.scorches.size(); at-- > 0; )
	{
		const Scorch &s = g.scorches[at];
		const int tile = s.type - 1;
		const float left = (float)(tile & 3) * 0.25f, top = (float)(tile / 4) * 0.25f;
		const int x0 = greater(-1 - (int)((s.x - s.radius) * -0.1f), -border), y0 = greater(-1 - (int)((s.y - s.radius) * -0.1f), -border);
		const int x1 = lesser((int)ceilf((s.x + s.radius) * 0.1f) + 1, across - border), y1 = lesser((int)ceilf((s.y + s.radius) * 0.1f) + 1, up - border);
		const int w = x1 - x0, h = y1 - y0;
		if (w < 2 || h < 2)
			continue;
		if (vertices.size() + w * h > 24576 || indices.size() + (w - 1) * (h - 1) * 6 > 147450)
			break;
		const uint32_t first = (uint32_t)vertices.size();
		const float du = 1.0f / ((w - 1) * 10.0f) * 0.25f, dv = 1.0f / ((h - 1) * 10.0f) * 0.25f;
		for (int y = y0; y < y1; ++y)
			for (int x = x0; x < x1; ++x)
			{
				ScorchVertex v;
				v.position[0] = x * 10.0f;
				v.position[1] = y * 10.0f;
				v.position[2] = (float)(int)(heightAt(map, x + border, y + border) + 1.0f);
				v.position[3] = 1;
				const float a = (x - x0) * 10.0f * du - 0.125f, b = (y - y0) * 10.0f * dv - 0.125f;
				v.uv[0] = (a * s.turnX - b * s.turnY + left + 0.125f) * UV_SCALE;
				v.uv[1] = (a * s.turnY + b * s.turnX + top + 0.125f) * UV_SCALE;
				Coord3D n;
				n.set(0, 0, 1);
				TheTerrainLogic->getGroundHeight(v.position[0], v.position[1], &n);
				const Vector3 normal(n.x, n.y, n.z);
				Vector3 along(-(n.z * s.turnY), n.z * s.turnX, n.x * s.turnY - n.y * s.turnX), across_;
				along.Normalize();
				Vector3::Cross_Product(normal, along, &across_);
				across_.Normalize();
				v.color[0] = v.color[1] = v.color[2] = v.color[3] = 255;
				for (int k = 0; k < 3; ++k)
				{
					v.normal[k] = pack(normal[k]);
					v.tangent[k] = pack(across_[k]);
					v.binormal[k] = pack(along[k]);
				}
				v.normal[3] = v.tangent[3] = v.binormal[3] = 0;
				vertices.push_back(v);
			}
		for (int j = 0; j + 1 < h; ++j)
			for (int i = 0; i + 1 < w; ++i)
			{
				const uint32_t a = first + j * w + i, b = a + 1, d = a + w, e = d + 1;
				const bool flip = map->getFlipState(border + x0 + i, border + y0 + j) != FALSE;
				const uint32_t quad[6] = {flip ? b : a, flip ? d : e, flip ? a : d, flip ? b : a, flip ? e : b, flip ? d : e};
				for (uint32_t k : quad)
					indices.push_back(k);
			}
	}
}

void drawScorches(const RA3Render::View &view)
{
	static const bool on = !getenv("CSE_RA3_SCORCH") || getenv("CSE_RA3_SCORCH")[0] != '0';
	if (!on || g.scorches.empty() || !TheTerrainLogic)
		return;
	if (!g.scorchLooked)
	{
		g.scorchLooked = true;
		const Sage::Asset *base = TheSageAssetManager ? TheSageAssetManager->find("Texture", "EXScorch01") : nullptr;
		const Sage::Asset *normal = TheSageAssetManager ? TheSageAssetManager->find("Texture", "EXScorch01_NRM") : nullptr;
		g.scorchBase = base ? RA3Render::assetTexture(base) : 0;
		g.scorchNormal = normal ? RA3Render::assetTexture(normal) : 0;
		fprintf(stderr, "[ra3terrain] scorch marks: EXScorch01 %s, normal map %s\n", g.scorchBase ? "found" : "MISSING",
		        g.scorchNormal ? "found" : "missing");
		fflush(stderr);
	}
	if (!g.scorchBase)
		return;
	static std::vector<ScorchVertex> vertices;
	static std::vector<uint32_t> indices;
	vertices.clear();
	indices.clear();
	if (scorchMarksOn() && g.map)
		scorchGrids(g.map, vertices, indices);
	else
		scorchGridsOld(view, vertices, indices);
	if (vertices.empty())
		return;
	RA3Render::EffectDraw fx;
	if (!fx.begin("Terrain", "Scorch", view, true))
		return;
	fx.texture("Terrain.BaseTexture", g.scorchBase);
	if (g.scorchNormal)
		fx.texture("Terrain.NormalTexture", g.scorchNormal);
	static const RA3Render::Attribute ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT4, offsetof(ScorchVertex, position)},
		{"NORMAL0", VK8_ATTR_UBYTE4N, offsetof(ScorchVertex, normal)},
		{"COLOR0", VK8_ATTR_UBYTE4N, offsetof(ScorchVertex, color)},
		{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(ScorchVertex, uv)},
		{"TANGENT0", VK8_ATTR_UBYTE4N, offsetof(ScorchVertex, tangent)},
		{"BINORMAL0", VK8_ATTR_UBYTE4N, offsetof(ScorchVertex, binormal)},
	};
	fx.drawClient(ATTRIBUTES, 6, sizeof(ScorchVertex), vertices.data(), (unsigned)vertices.size(), indices.data(),
	              (unsigned)indices.size(), 4);
}

/// the decals' clock: seconds (the effects' clock without its rate)
float decalSeconds()
{
	const float rate = RA3Render::effectTimeRate();
	return rate > 0 ? RA3Render::effectTime() / rate : RA3Render::effectTime();
}

struct DecalVertex
{
	float position[3];
	float uv[2];
	float color[4];
};

/// (V4, step 3) the decals (DynamicDecal), each a grid lying on the ground, Decal.fx technique Alpha or Add
void drawDecals(const RA3Render::View &view)
{
	static const bool on = !getenv("CSE_RA3_DECALS") || getenv("CSE_RA3_DECALS")[0] != '0';
	if (!on || g.decals.empty() || !TheTerrainLogic)
		return;
	const float now = decalSeconds();
	static std::vector<DecalVertex> vertices;
	static std::vector<uint16_t> indices;
	for (size_t k = 0; k < g.decals.size();)
	{
		const Decal &d = g.decals[k];
		const DecalSpec &s = d.spec;
		const float age = now - d.start;
		if (age >= s.lifetime)
		{
			g.decals.erase(g.decals.begin() + k);
			continue;
		}
		++k;
		if (age < 0 || !d.texture)
			continue;
		// the opacity now
		float opacity;
		if (age < s.fadeOne)
			opacity = s.opacityStart + (s.opacityPeak - s.opacityStart) * (age / s.fadeOne);
		else if (age < s.fadeOne + s.peakTime)
			opacity = s.opacityPeak;
		else if (age < s.fadeOne + s.peakTime + s.fadeTwo)
			opacity = s.opacityPeak + (s.opacityEnd - s.opacityPeak) * ((age - s.fadeOne - s.peakTime) / s.fadeTwo);
		else
			opacity = s.opacityEnd;
		if (opacity <= 0.002f)
			continue;
		// (seen: by its centre and size against the view)
		const float half = s.size * 0.5f;
		const float c[4] = {d.x, d.y, TheTerrainLogic->getGroundHeight(d.x, d.y), 1};
		float clip[4] = {0, 0, 0, 0};
		for (int j = 0; j < 4; ++j)
			for (int i = 0; i < 4; ++i)
				clip[j] += c[i] * view.viewProj.m[i][j];
		if (clip[3] <= 0)
			continue;
		const float margin = half * 2 * fabsf(view.viewProj.m[0][0]) + 0.2f * clip[3];
		if (clip[0] < -clip[3] - margin || clip[0] > clip[3] + margin || clip[1] < -clip[3] - margin || clip[1] > clip[3] + margin)
			continue;
		vertices.clear();
		indices.clear();
		const int n = lesser(8, greater(2, (int)ceilf(s.size / 10.0f)));
		const float ca = cosf(s.angle), sa = sinf(s.angle);
		float color[4];
		const W3DWorldExtension &world = W3DWorldExtension::get();
		for (int i = 0; i < 3; ++i)
			color[i] = world.decalChannelToScene(s.color[i] < 0 ? 0 : s.color[i] > 1 ? 1 : s.color[i]);
		color[3] = opacity > 1 ? 1 : opacity;
		for (int j = 0; j <= n; ++j)
			for (int i = 0; i <= n; ++i)
			{
				const float fu = (float)i / n, fv = (float)j / n;
				const float lx = (fu * 2 - 1) * half, ly = (fv * 2 - 1) * half;
				const float x = d.x + lx * ca - ly * sa, y = d.y + lx * sa + ly * ca;
				DecalVertex v;
				v.position[0] = x;
				v.position[1] = y;
				v.position[2] = TheTerrainLogic->getGroundHeight(x, y) + 0.15f;
				v.uv[0] = fu;
				v.uv[1] = 1 - fv;
				memcpy(v.color, color, sizeof(color));
				vertices.push_back(v);
			}
		for (int j = 0; j < n; ++j)
			for (int i = 0; i < n; ++i)
			{
				const uint16_t a = (uint16_t)(j * (n + 1) + i), b = (uint16_t)(a + 1), e = (uint16_t)(a + n + 1), f = (uint16_t)(e + 1);
				const uint16_t quad[6] = {a, b, f, a, f, e};
				indices.insert(indices.end(), quad, quad + 6);
			}
		RA3Render::EffectDraw fx;
		if (!fx.begin("Decal", s.additive ? "Add" : "Alpha", view))
			continue;
		fx.setMatrix("World", RA3Render::Mat::identity(), 3);
		fx.setMatrix("WorldViewProjection", view.viewProj, 4);
		fx.texture("BaseSampler", d.texture);
		static const RA3Render::Attribute ATTRIBUTES[] = {
			{"POSITION0", VK8_ATTR_FLOAT3, offsetof(DecalVertex, position)},
			{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(DecalVertex, uv)},
			{"COLOR0", VK8_ATTR_FLOAT4, offsetof(DecalVertex, color)},
		};
		fx.drawClient(ATTRIBUTES, 3, sizeof(DecalVertex), vertices.data(), (unsigned)vertices.size(), indices.data(),
		              (unsigned)indices.size(), 2);
	}
}

bool drawView(WorldHeightMap *map, const RA3Render::View &view, bool reflection, float waterLevel)
{
	RA3Render::EffectDraw fx;
	if (!fx.begin("Terrain", "TerrainTile", view, true))
	{
		if (!g.logged)
			fprintf(stderr, "[ra3terrain] the Terrain effect is not there\n");
		g.logged = true;
		g.failed = true;
		return false;
	}
	fx.set("IsTerrainAtlasEnabled", 1.0f);
	fx.texture("Terrain.BaseTexture", g.baseTexture);
	fx.texture("Terrain.NormalTexture", g.normalTexture);
	static const RA3Render::Attribute ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT4, offsetof(Vertex, position)},
		{"NORMAL0", VK8_ATTR_UBYTE4, offsetof(Vertex, normal)},
		{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(Vertex, uv) + 0},
		{"TEXCOORD1", VK8_ATTR_FLOAT2, offsetof(Vertex, uv) + 8},
		{"TEXCOORD2", VK8_ATTR_FLOAT2, offsetof(Vertex, uv) + 16},
	};
	unsigned drawn = 0, built = 0;
	std::vector<const Chunk *> withCliffs;
	for (int cy = 0; cy < g.chunksY; ++cy)
		for (int cx = 0; cx < g.chunksX; ++cx)
		{
			const Chunk *c = seenChunk(map, cx, cy, view.viewProj, built);
			if (!c || (reflection && c->hi[2] < waterLevel))
				continue;
			pointLightsOf(fx, *c);
			if (fx.draw(ATTRIBUTES, 5, sizeof(Vertex), c->vertexBuffer, c->vertexCount, c->indexBuffer, c->indexCount, 2))
				++drawn;
			if (!c->cliffs.empty())
				withCliffs.push_back(c);
		}

	// cliff cells over their tiles: the same triangles with the stand-alone texture, repeating
	// (technique Cliff blends and does not write depth)
	RA3Render::EffectDraw cliff;
	if (!withCliffs.empty() && cliff.begin("Terrain", "Cliff", view, true))
	{
		cliff.depthBias(1);     // (the same triangles as the terrain, through another shader)
		static const RA3Render::Attribute CLIFF_ATTRIBUTES[] = {
			{"POSITION0", VK8_ATTR_FLOAT3, offsetof(CliffVertex, position)},
			{"NORMAL0", VK8_ATTR_FLOAT3, offsetof(CliffVertex, normal)},
			{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(CliffVertex, uv)},
		};
		for (const Chunk *c : withCliffs)
			for (const CliffPart &part : c->cliffs)
			{
				const CliffTexture &t = g.cliffTextures[part.textureClass];
				pointLightsOf(cliff, *c);
				cliff.texture("Terrain.BaseTexture", t.base);
				cliff.texture("Terrain.NormalTexture", t.normal);
				cliff.draw(CLIFF_ATTRIBUTES, 3, sizeof(CliffVertex), part.vertexBuffer, part.vertexCount, part.indexBuffer,
				           part.indexCount, 2);
			}
	}
	// (V4, step 3) the scorch marks over the ground
	if (!reflection)
	{
		drawScorches(view);
		RA3TrackMarks::draw(view);
		drawDecals(view);
	}
	if (!g.logged && drawn && !reflection)
	{
		g.logged = true;
		fprintf(stderr, "[ra3terrain] %dx%d cells in %dx%d chunks; first frame: %u chunks built, %u drawn, %d cliff cells\n",
		        g.width - 1, g.height - 1, g.chunksX, g.chunksY, built, drawn, g.cliffCells);
		fflush(stderr);
	}
	return true;
}

} // namespace

void drawUnderwater(const RA3Render::View &view, unsigned long long depthLut, unsigned long long caustics)
{
	if (g.failed || g.chunks.empty() || RA3Scripts::terrainHidden())
		return;
	static const float WATER_LEVEL = 200;   // (CommonUnderwater.fxh: a constant)
	static const RA3Render::Attribute ATTRIBUTES[] = {
		{"POSITION0", VK8_ATTR_FLOAT4, offsetof(Vertex, position)},
		{"NORMAL0", VK8_ATTR_UBYTE4, offsetof(Vertex, normal)},
	};
	static bool logged = false;
	unsigned drawn = 0;
	// (CSE_RA3_WATERDBG: 1 no tint, 2 no caustics: for comparing pictures)
	static const int dbg = getenv("CSE_RA3_WATERDBG") ? atoi(getenv("CSE_RA3_WATERDBG")) : 0;
	for (const char *technique : {"Tint", "Caustics"})
	{
		if ((dbg & 1) && technique[0] == 'T')
			continue;
		if ((dbg & 2) && technique[0] == 'C')
			continue;
		RA3Render::EffectDraw fx;
		if (!fx.begin("CustomSageEngineUnderwater", technique, view, true))
		{
			if (!logged)
				fprintf(stderr, "[ra3terrain] underwater: no technique %s\n", technique);
			logged = true;
			return;
		}
		fx.texture("Water.DepthLutTexture", depthLut);
		fx.texture("Water.CausticsTexture", caustics);
		fx.depthBias(1);    // (the same triangles as the terrain, through another shader)
		for (const Chunk &c : g.chunks)
			if (c.built && c.indexCount && c.lo[2] < WATER_LEVEL && visible(view.viewProj, c.lo, c.hi))
				drawn += fx.draw(ATTRIBUTES, 2, sizeof(Vertex), c.vertexBuffer, c.vertexCount, c.indexBuffer, c.indexCount, 2) ? 1 : 0;
	}
	if (!logged)
	{
		logged = true;
		fprintf(stderr, "[ra3terrain] underwater: %u chunk draws; depth colours %s, caustics %s\n", drawn, depthLut ? "yes" : "NO",
		        caustics ? "yes" : "NO");
		fflush(stderr);
	}
}

void drawShadowCasters(const RA3Render::View &view)
{
	if (!g.map || g.failed || g.chunks.empty() || RA3Scripts::terrainHidden())
		return;
	RA3Render::EffectDraw fx;
	if (!fx.begin("Terrain", "_CreateShadowMap", view, true))
		return;
	// (VS_CreateShadowMap takes the position only, a float3)
	static const RA3Render::Attribute ATTRIBUTES[] = {{"POSITION0", VK8_ATTR_FLOAT3, offsetof(Vertex, position)}};
	unsigned built = 0;
	for (int cy = 0; cy < g.chunksY; ++cy)
		for (int cx = 0; cx < g.chunksX; ++cx)
			if (const Chunk *c = seenChunk(g.map, cx, cy, view.viewProj, built))
				fx.draw(ATTRIBUTES, 1, sizeof(Vertex), c->vertexBuffer, c->vertexCount, c->indexBuffer, c->indexCount, 2);
}

void reset()
{
	RA3TrackMarks::reset();
	destroy();
}

int terrainClassAt(float x, float y)
{
	WorldHeightMap *map = g.map;
	if (!map || g.tileClass.empty())
		return 0;
	// the cell under the place (10 units a cell, the map's border around)
	const int border = map->getBorderSizeInline();
	const int cx = (int)floorf(x / 10.0f) + border, cy = (int)floorf(y / 10.0f) + border;
	if (cx < 0 || cy < 0 || cx >= map->getXExtent() - 1 || cy >= map->getYExtent() - 1)
		return 0;
	const int tile = map->getTileIndexAt(cy * map->getXExtent() + cx) >> 2;
	const int cls = tile >= 0 && tile < (int)g.tileClass.size() ? g.tileClass[tile] : -1;
	if (cls < 0)
		return 0;
	if (g.textureClassKind.size() != g.classes.size())
		g.textureClassKind.assign(g.classes.size(), -1);
	signed char &kind = g.textureClassKind[cls];
	if (kind < 0)
	{
		kind = 0;
		std::string name = map->getTextureClassInfo(cls).name.str();
		for (char &ch : name)
			ch = (char)tolower((unsigned char)ch);
		const Sage::Asset *store = SageAssetManager::mapManager()
			? SageAssetManager::mapManager()->find("TerrainAssetCollection", "TerrainAssetStore") : nullptr;
		if (store)
			for (const Sage::TokenObject &ta : Sage::TokenObject::root(*store).list("TerrainAsset"))
			{
				std::string id = ta.getString("id");
				for (char &ch : id)
					ch = (char)tolower((unsigned char)ch);
				if (id.empty() ? ta.getId("id") == Sage::hash(name.c_str()) : id == name)
				{
					kind = (signed char)ta.getInt("Class", 0);
					break;
				}
			}
	}
	return kind;
}

void addScorch(float x, float y, float radius, int type, float turn)
{
	if (type < 1 || type > 16 || radius <= 0 || !g.map)
		return;
	// (as many as Zero Hour's W3DTerrainVisual keeps: MAX_SCORCH_MARKS; the oldest goes)
	static const size_t MAX_SCORCHES = 512;
	while (g.scorches.size() >= MAX_SCORCHES)
		g.scorches.pop_front();
	Scorch s;
	s.x = x;
	s.y = y;
	s.radius = radius;
	s.type = type;
	s.turn = turn;
	g.scorches.push_back(s);
	// CSE_RA3_SCORCH_TEST=1: with the first one, the 16 marks in a row east of it, 60 apart (types 1..16, radius 25)
	static bool test = getenv("CSE_RA3_SCORCH_TEST") != nullptr;
	if (test)
	{
		test = false;
		for (int t = 1; t <= 16; ++t)
		{
			Scorch m;
			m.x = x + 60.0f * t;
			m.y = y;
			m.radius = 25;
			m.type = t;
			g.scorches.push_back(m);
		}
	}
}

//-------------------------------------------------------------------------------------------------
/** 5C1C50 (E1): only of what is within 20 of the ground; not one more like one that is there (its place, its size within a quarter of its radius);
	* 500 of them, the oldest goes */
void addScorch(const float at[3], float radius, int type, float turn)
{
	if (!scorchMarksOn())
	{
		if (!TheTerrainLogic || !TheTerrainLogic->isUnderwater(at[0], at[1]))
			addScorch(at[0], at[1], radius, type, turn);
		return;
	}
	if (!g.map || !TheTerrainLogic || !(fabsf(at[2] - TheTerrainLogic->getGroundHeight(at[0], at[1])) <= 20.0f))
		return;
	const float near_ = radius * 0.25f;
	for (const Scorch &s : g.scorches)
		if (fabsf(at[0] - s.x) < near_ && fabsf(at[1] - s.y) < near_ && fabsf(radius - s.radius) < near_ && s.type == type)
			return;
	if (g.scorches.size() >= 500)
		g.scorches.pop_front();
	Scorch s;
	s.x = at[0];
	s.y = at[1];
	s.radius = radius;
	s.type = type >= 1 && type <= 16 ? type : 1;
	s.turnX = cosf(-turn);
	s.turnY = sinf(-turn);
	g.scorches.push_back(s);
}

void addDecal(float x, float y, const DecalSpec &d)
{
	if (!g.map || !d.texture || d.size <= 0 || d.lifetime <= 0)
		return;
	static const size_t MAX_DECALS = 256;
	while (g.decals.size() >= MAX_DECALS)
		g.decals.pop_front();
	Decal decal;
	decal.x = x;
	decal.y = y;
	decal.spec = d;
	decal.spec.texture = nullptr;     // (its name is only for finding it)
	const Sage::Asset *t = SageAssetManager::findAny("Texture", d.texture);
	decal.texture = t ? RA3Render::assetTexture(t) : 0;
	decal.start = decalSeconds() + d.delay;
	// CSE_RA3_TEXTURE_DUMP=<folder>: the decal's texture written there as .dds (to look at it)
	if (const char *dir = getenv("CSE_RA3_TEXTURE_DUMP"))
	{
		const uint8_t *dds = nullptr;
		uint32_t bytes = 0;
		if (t && Sage::textureDDS(*t, dds, bytes))
			if (FILE *f = fopen((std::string(dir) + "/" + t->instanceName() + ".dds").c_str(), "wb"))
			{
				fwrite(dds, 1, bytes, f);
				fclose(f);
			}
	}
	static int logged = 0;
	if (logged < 10)
	{
		++logged;
		fprintf(stderr, "[ra3terrain] decal %s%s at %.0f %.0f, size %.0f, %s, %.1f s\n", d.texture, decal.texture ? "" : " (texture MISSING)",
		        x, y, d.size, d.additive ? "additive" : "alpha", d.lifetime);
		fflush(stderr);
	}
	if (decal.texture)
		g.decals.push_back(decal);
}

} // namespace RA3TerrainRender
