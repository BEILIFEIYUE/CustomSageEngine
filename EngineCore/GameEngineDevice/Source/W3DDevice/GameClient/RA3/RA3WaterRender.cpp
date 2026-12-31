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

// RA3WaterRender.cpp -- see RA3WaterRender.h.

#include <windows.h>

#include "W3DDevice/GameClient/RA3/RA3WaterRender.h"

#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageW3D.h"
#include "GameLogic/PolygonTrigger.h"
#include "GameLogic/TerrainLogic.h"
#include "W3DDevice/GameClient/BaseHeightMap.h"
#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"
#include "W3DDevice/GameClient/RA3/RA3Particles.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3Terrain.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"
#include "WW3D2/ww3d.h"

#include "gfxprogram.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <string>
#include <vector>

namespace RA3WaterRender
{

namespace
{

const float MAX_EDGE = 100;     // world units: the longest edge of a water triangle (Red Alert 3's ocean grid)
const float MASK_CELL = 8;      // world units: a square of an area's water mask
const unsigned DISPLACEMENT_SIZE = 1024;   // texels (OceanDisplacement.scrapeh, Windows)
const unsigned REFLECTION_SIZE = 512;   // pixels (WaterReflection.scrapeh)

/// a water area: its outline as triangles over its box (PositionXY 0..1)
struct Area
{
	std::string shader;                 // the W3DMesh whose effect and material it uses
	float x0 = 0, y0 = 0, x1 = 1, y1 = 1, height = 0;
	unsigned long long vertexBuffer = 0, indexBuffer = 0;
	unsigned vertexCount = 0, indexCount = 0;
	std::vector<float> positions;       // (V3) the same, kept: placed in the waves' region each frame
	std::vector<uint32_t> indices;
	std::vector<float> outlineX, outlineY; // raw polygon outline for CC3 1.9 0x777D8D 20-unit water grid
	unsigned long long cc3VertexBuffer = 0, cc3IndexBuffer = 0;
	unsigned cc3VertexCount = 0, cc3IndexCount = 0;
	bool cc3Built = false;
	// (test3, 2026-10-28) where it is water: MASK_CELL squares over its box, 1 where the square's centre is inside its outline
	std::vector<uint8_t> mask;
	int maskW = 0, maskH = 0;
	// the cells of the grid over the waves' region that are water (drawGrid), for the region they were found for
	std::vector<uint32_t> gridIndices;
	float gridRegion[4] = {0, 0, 0, 0};
	bool inside(float x, float y) const
	{
		const int i = (int)floorf((x - x0) / MASK_CELL), j = (int)floorf((y - y0) / MASK_CELL);
		return i >= 0 && j >= 0 && i < maskW && j < maskH && mask[(size_t)j * maskW + i] != 0;
	}
};

/// a W3DMesh's material, read once
struct Material
{
	bool valid = false;
	std::string effect, technique;
	Sage::W3DMeshData mesh;
};

struct State
{
	bool built = false;
	std::vector<Area> areas;
	std::vector<std::pair<std::string, Material>> materials;
	unsigned long long refraction = 0, reflection = 0, displacement = 0;
	unsigned long long waves[2] = {};    // the wave displacement and the blur's other half (updateWaves)
	bool wavesFailed = false;
	bool reflectionDrawable = false;     // (made at the reflection's size)
	unsigned long long depthColors = 0;  // (R10.6) the colours below the water by depth
	bool depthColorsLooked = false;
	unsigned refractionWidth = 0, refractionHeight = 0;
	bool logged = false;
	float region[4] = {0, 0, 1, 1};      // (V3) where the waves' displacement lies this frame: x0, y0, x1, y1
	bool regionCoversView = true;        // (test3) the view on the water is inside it (not when it is as big as it may be)
	std::vector<float> grid;             // (test3) the water's grid over the waves' region: (cells + 1)^2 PositionXY 0..1
	// (gap table, next step 2) the scene's depth: as the depth buffer holds it, as view-space depth (underwaterDeferred)
	unsigned long long depthRaw = 0, depthLinear = 0;
	unsigned depthWidth = 0, depthHeight = 0;
	unsigned depthFrame = ~0u;           // (soft particles) the frame (WW3D's count) depthLinear was made in
	bool deferredLogged = false;
	// (perf) the reflection culling's setup (reflectionHitsVisibleWater): the main camera's eye and
	// clip matrix, and the plane the objects mirror at, set while the reflection target is drawn
	struct ReflProbe
	{
		bool valid = false;
		float eye[3] = {0, 0, 0};
		float height = 0;
		RA3Render::Mat viewProj = RA3Render::Mat::identity();
	} reflProbe;
};
State g;

void destroy()
{
	for (Area &a : g.areas)
	{
		RA3Render::destroyBuffer(a.vertexBuffer);
		RA3Render::destroyBuffer(a.indexBuffer);
		RA3Render::destroyBuffer(a.cc3VertexBuffer);
		RA3Render::destroyBuffer(a.cc3IndexBuffer);
	}
	RA3Render::destroyTexture(g.refraction);
	RA3Render::destroyTexture(g.reflection);
	RA3Render::destroyTexture(g.displacement);
	RA3Render::destroyTexture(g.waves[0]);
	RA3Render::destroyTexture(g.waves[1]);
	RA3Render::destroyTexture(g.depthRaw);
	RA3Render::destroyTexture(g.depthLinear);
	g = State();
}

const Sage::Asset *findAsset(const char *type, const char *name)
{
	return name && *name ? SageAssetManager::findAny(type, name, SageAssetManager::mapManager() == TheRauAssetManager && TheRauAssetManager != nullptr) : nullptr;
}

bool cc3WaterRenderOn()
{
	static const bool old = getenv("CSE_CC3_WATER_RENDER_OLD") && getenv("CSE_CC3_WATER_RENDER_OLD")[0] == '1';
	return !old;
}

bool isCC3WaterShader(const Material &m)
{
	return cc3WaterRenderOn() && _stricmp(m.effect.c_str(), "WaterShader") == 0;
}

const Material *material(const std::string &shader)
{
	for (const auto &m : g.materials)
		if (m.first == shader)
			return m.second.valid ? &m.second : nullptr;
	g.materials.emplace_back(shader, Material());
	Material &m = g.materials.back().second;
	std::string error;
	if (const Sage::Asset *a = findAsset("W3DMesh", shader.c_str()))
		if (Sage::readMesh(*a, m.mesh, error) && !m.mesh.shaderName.empty())
		{
			m.effect = m.mesh.shaderName;
			const size_t dot = m.effect.rfind('.');
			if (dot != std::string::npos)
				m.effect.resize(dot);   // "Ocean.fx" -> "Ocean"
			m.technique = "Default";    // (the high quality technique, index 0)
			// CC3 1.9 0x67EF89 -> 0x830881 -> 0x82FF1A: CNC3_BayA/CalmA/OceanA specify TechniqueIndex=1 (BumpSpecular -> _BumpSpecular_U)
			if (cc3WaterRenderOn() && _stricmp(m.effect.c_str(), "WaterShader") == 0 && m.mesh.techniqueName.empty() &&
			    m.mesh.techniqueIndex == 1)
				m.technique = "_BumpSpecular_U";
			m.valid = true;
		}
	fprintf(stderr, "[ra3water] water %s: %s%s%s\n", shader.c_str(), m.valid ? "effect " : "not found",
	        m.valid ? m.effect.c_str() : "", error.empty() ? "" : (" (" + error + ")").c_str());
	if (m.valid && getenv("CSE_RA3_WATER"))
		for (const Sage::ShaderConstant &c : m.mesh.constants)
			fprintf(stderr, "[ra3water]   %s = %g %g %g %g%s%s\n", c.name.c_str(), c.values[0], c.values[1], c.values[2], c.values[3],
			        c.kind == Sage::ShaderConstant::TEXTURE ? " texture " : "", c.texture ? c.texture->instanceName() : "");
	fflush(stderr);
	return m.valid ? &m : nullptr;
}

/// twice the signed area of a polygon (counter-clockwise: positive)
float area2(const std::vector<float> &x, const std::vector<float> &y, const std::vector<int> &idx)
{
	float a = 0;
	for (size_t i = 0, n = idx.size(); i < n; ++i)
	{
		const int p = idx[i], q = idx[(i + 1) % n];
		a += x[p] * y[q] - x[q] * y[p];
	}
	return a;
}

/// triangles (counter-clockwise seen from above) of a simple polygon, by ear clipping
void triangulate(const std::vector<float> &x, const std::vector<float> &y, std::vector<uint16_t> &out)
{
	std::vector<int> idx(x.size());
	for (size_t i = 0; i < idx.size(); ++i)
		idx[i] = (int)i;
	if (area2(x, y, idx) < 0)
		std::reverse(idx.begin(), idx.end());
	auto cross = [&](int a, int b, int c) { return (x[b] - x[a]) * (y[c] - y[a]) - (y[b] - y[a]) * (x[c] - x[a]); };
	size_t guard = idx.size() * idx.size() + 8;
	while (idx.size() > 3 && guard-- > 0)
	{
		bool clipped = false;
		for (size_t i = 0, n = idx.size(); i < n && !clipped; ++i)
		{
			const int a = idx[(i + n - 1) % n], b = idx[i], c = idx[(i + 1) % n];
			if (cross(a, b, c) <= 0)
				continue;   // reflex (or flat) corner
			bool inside = false;
			for (int p : idx)
				if (p != a && p != b && p != c && cross(a, b, p) >= 0 && cross(b, c, p) >= 0 && cross(c, a, p) >= 0)
				{
					inside = true;
					break;
				}
			if (inside)
				continue;
			out.push_back((uint16_t)a);
			out.push_back((uint16_t)b);
			out.push_back((uint16_t)c);
			idx.erase(idx.begin() + (std::ptrdiff_t)i);
			clipped = true;
		}
		if (!clipped)
			break;      // (not a simple polygon: what is left is drawn as a fan)
	}
	for (size_t i = 1; i + 1 < idx.size(); ++i)
	{
		out.push_back((uint16_t)idx[0]);
		out.push_back((uint16_t)idx[i]);
		out.push_back((uint16_t)idx[i + 1]);
	}
}

void build()
{
	g.built = true;
	for (PolygonTrigger *t = PolygonTrigger::getFirstPolygonTrigger(); t; t = t->getNext())
	{
		const WaterAreaLook &look = t->getWaterLook();
		if (!t->isWaterArea() || look.shader.isEmpty() || t->getNumPoints() < 3 || t->getNumPoints() > 60000)
			continue;
		Area a;
		a.shader = look.shader.str();
		const int n = t->getNumPoints();
		std::vector<float> x(n), y(n);
		a.x0 = a.y0 = 1e30f;
		a.x1 = a.y1 = -1e30f;
		for (int i = 0; i < n; ++i)
		{
			const ICoord3D *p = t->getPoint(i);
			x[i] = (float)p->x;
			y[i] = (float)p->y;
			a.height = (float)p->z;
			a.x0 = x[i] < a.x0 ? x[i] : a.x0;
			a.y0 = y[i] < a.y0 ? y[i] : a.y0;
			a.x1 = x[i] > a.x1 ? x[i] : a.x1;
			a.y1 = y[i] > a.y1 ? y[i] : a.y1;
		}
		if (a.x1 <= a.x0 || a.y1 <= a.y0)
			continue;
		a.outlineX = x;
		a.outlineY = y;
		std::vector<uint16_t> outline;
		triangulate(x, y, outline);
		// small triangles: the effect works out the position on the screen per vertex (refraction),
		// which goes wrong across triangles that reach behind the camera (Red Alert 3's ocean mesh
		// is a grid of 100 units)
		std::vector<float> positions;
		std::vector<uint32_t> indices;
		std::vector<float> stack;
		for (size_t t = 0; t + 2 < outline.size(); t += 3)
		{
			for (int k = 0; k < 3; ++k)
			{
				stack.push_back(x[outline[t + k]]);
				stack.push_back(y[outline[t + k]]);
			}
			while (!stack.empty())
			{
				float p[3][2];
				for (int k = 2; k >= 0; --k)
				{
					p[k][1] = stack.back();
					stack.pop_back();
					p[k][0] = stack.back();
					stack.pop_back();
				}
				// the longest edge
				int e = 0;
				float longest = 0;
				for (int k = 0; k < 3; ++k)
				{
					const float dx = p[(k + 1) % 3][0] - p[k][0], dy = p[(k + 1) % 3][1] - p[k][1];
					if (dx * dx + dy * dy > longest)
					{
						longest = dx * dx + dy * dy;
						e = k;
					}
				}
				// CSE_RA3_WATER_EDGE=<units>: another longest edge (to compare)
				static const float maxEdge = getenv("CSE_RA3_WATER_EDGE") && atof(getenv("CSE_RA3_WATER_EDGE")) >= 5
				                             ? (float)atof(getenv("CSE_RA3_WATER_EDGE")) : MAX_EDGE;
				if (longest > maxEdge * maxEdge && stack.size() < 1u << 22)
				{
					// split it in the middle: two triangles, the same winding
					const float m[2] = {(p[e][0] + p[(e + 1) % 3][0]) / 2, (p[e][1] + p[(e + 1) % 3][1]) / 2};
					const float *opposite = p[(e + 2) % 3];
					const float first[6] = {p[e][0], p[e][1], m[0], m[1], opposite[0], opposite[1]};
					const float second[6] = {m[0], m[1], p[(e + 1) % 3][0], p[(e + 1) % 3][1], opposite[0], opposite[1]};
					stack.insert(stack.end(), first, first + 6);
					stack.insert(stack.end(), second, second + 6);
					continue;
				}
				for (int k = 0; k < 3; ++k)
				{
					indices.push_back((uint32_t)(positions.size() / 2));
					positions.push_back((p[k][0] - a.x0) / (a.x1 - a.x0));
					positions.push_back((p[k][1] - a.y0) / (a.y1 - a.y0));
				}
			}
		}
		if (indices.empty())
			continue;
		// (test3) the water mask: each row of squares, the outline's crossings of its middle, filled between pairs
		a.maskW = std::max(1, (int)ceilf((a.x1 - a.x0) / MASK_CELL));
		a.maskH = std::max(1, (int)ceilf((a.y1 - a.y0) / MASK_CELL));
		a.mask.assign((size_t)a.maskW * a.maskH, 0);
		std::vector<float> crossings;
		for (int row = 0; row < a.maskH; ++row)
		{
			const float yc = a.y0 + (row + 0.5f) * MASK_CELL;
			crossings.clear();
			for (int i = 0, j = n - 1; i < n; j = i++)
				if ((y[i] <= yc) != (y[j] <= yc))
					crossings.push_back(x[i] + (yc - y[i]) / (y[j] - y[i]) * (x[j] - x[i]));
			std::sort(crossings.begin(), crossings.end());
			for (size_t k = 0; k + 1 < crossings.size(); k += 2)
			{
				const int from = std::max(0, (int)ceilf((crossings[k] - a.x0) / MASK_CELL - 0.5f));
				const int to = std::min(a.maskW - 1, (int)floorf((crossings[k + 1] - a.x0) / MASK_CELL - 0.5f));
				for (int c = from; c <= to; ++c)
					a.mask[(size_t)row * a.maskW + c] = 1;
			}
		}
		a.vertexBuffer = RA3Render::createBuffer(positions.data(), positions.size() * sizeof(float));
		a.indexBuffer = RA3Render::createBuffer(indices.data(), indices.size() * sizeof(uint32_t));
		a.vertexCount = (unsigned)(positions.size() / 2);
		a.indexCount = (unsigned)indices.size();
		a.positions = positions;
		a.indices = indices;
		if (!a.vertexBuffer || !a.indexBuffer)
		{
			RA3Render::destroyBuffer(a.vertexBuffer);
			RA3Render::destroyBuffer(a.indexBuffer);
			continue;
		}
		g.areas.push_back(a);
	}
	// textures the water effect gets from the engine: none drawn into yet (transparent black)
	g.displacement = RA3Render::createRenderTarget(4, 4);
}

// CC3 1.9 0x777D8D -> 0x774CEF -> 0x768081: standing water grid vertex for WaterShader.FX
// (Position xyz, Normal = (100000, 100000, groundHeight), TexCoord0 = (1, 0), TexCoord1 = (100, 0)).
struct CC3WaterVertex
{
	float position[3];
	float normal[3];
	float uv0[2];
	float uv1[2];
};

float waterGroundHeight(float x, float y)
{
	if (TheTerrainRenderObject)
		return TheTerrainRenderObject->getHeightMapHeight(x, y, nullptr);
	if (TheTerrainLogic)
		return TheTerrainLogic->getGroundHeight(x, y);
	return 0.0f;
}

// CC3 1.9 0x67D8C9: ray-crossing polygon containment test at cell center (px, py).
bool pointInOutline(const std::vector<float> &ox, const std::vector<float> &oy, float px, float py)
{
	bool inside = false;
	const size_t n = ox.size();
	for (size_t i = 0; i < n; ++i)
	{
		float x0 = ox[i], y0 = oy[i];
		float x1 = ox[i == 0 ? n - 1 : i - 1], y1 = oy[i == 0 ? n - 1 : i - 1];
		if (y0 == y1)
			continue;
		if (px <= x0 || px <= x1)
		{
			if (y0 > y1)
			{
				std::swap(x0, x1);
				std::swap(y0, y1);
			}
			if (py <= y1 && y0 < py && (py - y0) * (x1 - x0) >= (px - x0) * (y1 - y0))
				inside = !inside;
		}
	}
	return inside;
}

// CC3 1.9 0x777D8D: 20-unit grid (doubled while cellsX * cellsY > 60000) snapped to step multiples.
void buildCC3Mesh(Area &a)
{
	if (a.cc3Built)
		return;
	a.cc3Built = true;
	if (a.outlineX.size() < 3 || a.x1 <= a.x0 || a.y1 <= a.y0)
		return;
	float step = 20.0f;
	int i0 = 0, j0 = 0, cellsX = 0, cellsY = 0;
	for (;;)
	{
		const float inv = 1.0f / step;
		i0 = (int)floorf(a.x0 * inv);
		j0 = (int)floorf(a.y0 * inv);
		cellsX = (int)floorf(a.x1 * inv) - i0 + 1;
		cellsY = (int)floorf(a.y1 * inv) - j0 + 1;
		if ((long long)cellsX * (long long)cellsY <= 60000)
			break;
		step *= 2.0f;
	}
	if (cellsX <= 0 || cellsY <= 0)
		return;
	const float gx0 = (float)i0 * step;
	const float gy0 = (float)j0 * step;
	std::vector<uint8_t> inside((size_t)cellsX * (size_t)cellsY, 0);
	unsigned activeCells = 0;
	for (int j = 0; j < cellsY; ++j)
	{
		const float cy = gy0 + ((float)j + 0.5f) * step;
		for (int i = 0; i < cellsX; ++i)
		{
			const float cx = gx0 + ((float)i + 0.5f) * step;
			if (pointInOutline(a.outlineX, a.outlineY, cx, cy))
			{
				inside[(size_t)j * (size_t)cellsX + (size_t)i] = 1;
				++activeCells;
			}
		}
	}
	if (!activeCells)
		return;
	const int vertsX = cellsX + 1;
	std::vector<uint32_t> vertMap((size_t)(cellsX + 1) * (size_t)(cellsY + 1), ~0u);
	std::vector<CC3WaterVertex> vertices;
	std::vector<uint32_t> indices;
	vertices.reserve((size_t)cellsX + 2u * activeCells + 1u);
	indices.reserve(6u * activeCells);
	auto getVertex = [&](int gi, int gj) -> uint32_t
	{
		uint32_t &slot = vertMap[(size_t)gj * (size_t)vertsX + (size_t)gi];
		if (slot == ~0u)
		{
			slot = (uint32_t)vertices.size();
			CC3WaterVertex v;
			v.position[0] = gx0 + (float)gi * step;
			v.position[1] = gy0 + (float)gj * step;
			v.position[2] = a.height;
			v.normal[0] = 100000.0f;
			v.normal[1] = 100000.0f;
			v.normal[2] = waterGroundHeight(v.position[0], v.position[1]);
			v.uv0[0] = 1.0f;
			v.uv0[1] = 0.0f;
			v.uv1[0] = 100.0f;
			v.uv1[1] = 0.0f;
			vertices.push_back(v);
		}
		return slot;
	};
	for (int j = 0; j < cellsY; ++j)
		for (int i = 0; i < cellsX; ++i)
		{
			if (!inside[(size_t)j * (size_t)cellsX + (size_t)i])
				continue;
			const uint32_t v00 = getVertex(i, j);
			const uint32_t v11 = getVertex(i + 1, j + 1);
			const uint32_t v01 = getVertex(i, j + 1);
			const uint32_t v10 = getVertex(i + 1, j);
			indices.push_back(v00);
			indices.push_back(v11);
			indices.push_back(v01);
			indices.push_back(v00);
			indices.push_back(v10);
			indices.push_back(v11);
		}
	a.cc3VertexBuffer = RA3Render::createBuffer(vertices.data(), vertices.size() * sizeof(CC3WaterVertex));
	a.cc3IndexBuffer = RA3Render::createBuffer(indices.data(), indices.size() * sizeof(uint32_t));
	if (!a.cc3VertexBuffer || !a.cc3IndexBuffer)
	{
		RA3Render::destroyBuffer(a.cc3VertexBuffer);
		RA3Render::destroyBuffer(a.cc3IndexBuffer);
		a.cc3VertexBuffer = a.cc3IndexBuffer = 0;
		return;
	}
	a.cc3VertexCount = (unsigned)vertices.size();
	a.cc3IndexCount = (unsigned)indices.size();
}

unsigned long long textureNamed(const char *name)
{
	return RA3Render::assetTexture(findAsset("Texture", name));
}

/// The view into the water's reflection: the world mirrored at the water height, the camera's
/// projection with its near plane turned onto the water (oblique clipping, after E. Lengyel: what
/// lies below the water is not drawn), and upside down: Ocean.fx looks the reflection up at
/// 0.5 * (clip.xy / w + 1), y up.
bool reflectionView(CameraClass *camera, float height, unsigned size, const RA3Render::View &main, RA3Render::View &out,
                    RA3Render::Mat *viewOut = nullptr, RA3Render::Mat *projOut = nullptr)
{
	RA3Render::Mat view, projection;
	RA3TerrainRender::cameraMatrices(camera, view, projection);
	RA3Render::Mat mirror = RA3Render::Mat::identity();      // z -> 2 h - z
	mirror.m[2][2] = -1;
	mirror.m[3][2] = 2 * height;
	const RA3Render::Mat reflectedView = mirror * view;
	RA3Render::Mat viewInverse, projectionInverse;
	if (!RA3Render::invert(reflectedView, viewInverse) || !RA3Render::invert(projection, projectionInverse))
		return false;
	// the water plane (z - h >= 0 is kept, in the world before mirroring) in view space:
	// row vectors x = v * viewInverse, so plane_view = viewInverse * plane_world
	const float world[4] = {0, 0, 1, -height};
	float plane[4];
	for (int i = 0; i < 4; ++i)
		plane[i] = viewInverse.m[i][0] * world[0] + viewInverse.m[i][1] * world[1] + viewInverse.m[i][2] * world[2] +
		           viewInverse.m[i][3] * world[3];
	// the corner of the far plane opposite the plane, back in view space
	const float corner[4] = {plane[0] >= 0 ? 1.0f : -1.0f, plane[1] >= 0 ? 1.0f : -1.0f, 1, 1};
	float q[4];
	for (int j = 0; j < 4; ++j)
		q[j] = corner[0] * projectionInverse.m[0][j] + corner[1] * projectionInverse.m[1][j] +
		       corner[2] * projectionInverse.m[2][j] + corner[3] * projectionInverse.m[3][j];
	const float dot = plane[0] * q[0] + plane[1] * q[1] + plane[2] * q[2] + plane[3] * q[3];
	RA3Render::Mat oblique = projection;
	if (fabsf(dot) > 1e-8f)
	{
		// clip z = plane . v, scaled so that the far corner keeps z = w
		const float w = q[0] * projection.m[0][3] + q[1] * projection.m[1][3] + q[2] * projection.m[2][3] + q[3] * projection.m[3][3];
		const float scale = w / dot;
		if (scale > 0)
			for (int i = 0; i < 4; ++i)
				oblique.m[i][2] = plane[i] * scale;
	}
	for (int i = 0; i < 4; ++i)
		oblique.m[i][1] = -oblique.m[i][1];     // upside down
	out = main;
	out.viewProj = reflectedView * oblique;
	static const bool tibRenderOld = getenv("CSE_CC3_TIBERIUM_RENDER_OLD") != nullptr && getenv("CSE_CC3_TIBERIUM_RENDER_OLD")[0] == '1';
	if (Sage::tiberiumGame() && !tibRenderOld)
	{
		out.viewMat = reflectedView;
		out.proj = oblique;
		out.hasCameraMatrices = true;
	}
	if (viewOut)
		*viewOut = reflectedView;
	if (projOut)
		*projOut = oblique;
	out.x = out.y = 0;
	out.width = out.height = size;
	return true;
}

/// The waves (OceanDisplacement.scrapeh, OceanDisplacement.fx), every frame: the static displacement (Octave3_NRM, two
/// layers moving across each other) over the water area's box into a texture of floats, then the separable blur that
/// gives the waves their shape (and their sideways push). Ocean.fx moves the water's vertices by it (up to .13 * 300
/// units), takes its normals from it and puts foam on the crests. (Red Alert 3 adds the wakes of ships to it too: not yet.)
/// The texture lies over the area's box as Ocean.fx reads it (its PositionXY, y down).

/// (V3) Where the waves' displacement lies this frame (OceanDisplacement.scrapeh: its own camera, OceanDisplacement).
/// The blur that shapes the waves (and the wakes' rings) is 21 texels wide: over the whole sea of feasel1 (7100 units, 7 a
/// texel) it is 150 units, so the sea's crests were washed out and the wakes too weak to be seen. Here it is a square under
/// the view instead: what the camera sees on the water plane, its side rounded up to 256 (768..CSE_RA3_WAVE_REGION, 4096),
/// placed on whole texels (no shimmer as the camera moves). CSE_RA3_WAVE_REGION=0: the whole area, as before
/// (test3, 2026-10-28) the cells a side of the water's grid over the waves' region has (CSE_RA3_WATER_GRID; 0: the areas'
/// own triangles placed in the region, as before)
unsigned gridCells()
{
	static const int cells = getenv("CSE_RA3_WATER_GRID") ? atoi(getenv("CSE_RA3_WATER_GRID")) : 128;
	return cells > 0 ? (unsigned)std::min(cells, 1024) : 0u;
}

void waveRegion(const RA3Render::View &view, const Area &a, float out[4])
{
	static const float most = getenv("CSE_RA3_WAVE_REGION") ? (float)atof(getenv("CSE_RA3_WAVE_REGION")) : 4096.0f;
	out[0] = a.x0;
	out[1] = a.y0;
	out[2] = a.x1;
	out[3] = a.y1;
	if (most <= 0)
		return;
	const RA3Render::Mat back = view.viewProj.inverse();
	auto unproject = [&back](float x, float y, float z, float p[3])
	{
		const float v[4] = {x, y, z, 1};
		float r[4] = {0, 0, 0, 0};
		for (int j = 0; j < 4; ++j)
			for (int i = 0; i < 4; ++i)
				r[j] += v[i] * back.m[i][j];
		const float w = fabsf(r[3]) > 1e-12f ? r[3] : 1e-12f;
		for (int k = 0; k < 3; ++k)
			p[k] = r[k] / w;
	};
	float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
	for (int c = 0; c < 4; ++c)
	{
		float n[3], f[3];
		unproject(c & 1 ? 1.0f : -1.0f, c & 2 ? 1.0f : -1.0f, 0.0f, n);
		unproject(c & 1 ? 1.0f : -1.0f, c & 2 ? 1.0f : -1.0f, 1.0f, f);
		float hit[2] = {f[0], f[1]};
		const float dz = f[2] - n[2];
		if (fabsf(dz) > 1e-6f)
		{
			const float u = (a.height - n[2]) / dz;
			if (u > 0 && u < 1)
			{
				hit[0] = n[0] + (f[0] - n[0]) * u;
				hit[1] = n[1] + (f[1] - n[1]) * u;
			}
		}
		for (int k = 0; k < 2; ++k)
		{
			lo[k] = std::min(lo[k], hit[k]);
			hi[k] = std::max(hi[k], hit[k]);
		}
	}
	float side = std::max(hi[0] - lo[0], hi[1] - lo[1]) * 1.1f;
	const float wanted = side;
	side = std::min(std::max(768.0f, side), std::max(768.0f, most));
	// CSE_RA3_WAVE_SIDE=<units>: always that big (to compare)
	static const float fixedSide = getenv("CSE_RA3_WAVE_SIDE") ? (float)atof(getenv("CSE_RA3_WAVE_SIDE")) : 0.0f;
	if (fixedSide > 0)
		side = fixedSide;
	side = ceilf(side / 256.0f) * 256.0f;
	g.regionCoversView = wanted <= side;
	// (test3) placed on whole cells of the water's grid (a whole number of texels): its vertices stay where they are in the
	// world as the camera moves (no swimming of the waves at them)
	const float texel = gridCells() ? side / gridCells() : side / DISPLACEMENT_SIZE;
	static unsigned logged = 0;
	// (perf) getenv is slow on Windows: read once; env vars are start-up settings
	static const char *logOn = getenv("CSE_RA3_PARTICLES");
	if (logOn && (logged++ % 120) == 0)
	{
		fprintf(stderr, "[ra3water] view on the water %.0f %.0f .. %.0f %.0f (eye %.0f %.0f %.0f): waves' region %.0f wide\n", lo[0], lo[1],
		        hi[0], hi[1], view.eye[0], view.eye[1], view.eye[2], side);
		fflush(stderr);
	}
	const float x0 = floorf(((lo[0] + hi[0]) / 2 - side / 2) / texel) * texel, y0 = floorf(((lo[1] + hi[1]) / 2 - side / 2) / texel) * texel;
	out[0] = x0;
	out[1] = y0;
	out[2] = x0 + side;
	out[3] = y0 + side;
}

bool updateWaves(const RA3Render::View &sceneView, const float box[4])
{
	// (V3) the whole target (no viewport: the scene's 1280 x 720 put the static waves and the blur into the top 1024 x 720
	// of it, squeezed north-south against what Ocean.fx reads -- the wakes' rings came out hundreds of units off)
	RA3Render::View view = sceneView;
	view.x = view.y = view.width = view.height = 0;
	if (g.wavesFailed)
		return false;
	if (!g.waves[0])
	{
		g.waves[0] = RA3Render::createFloatTarget(DISPLACEMENT_SIZE, DISPLACEMENT_SIZE);
		g.waves[1] = RA3Render::createFloatTarget(DISPLACEMENT_SIZE, DISPLACEMENT_SIZE);
		if (!g.waves[0] || !g.waves[1])
		{
			g.wavesFailed = true;
			fprintf(stderr, "[ra3water] no wave displacement (no float render targets)\n");
			return false;
		}
	}
	// a quad over the whole target: clip position (y up), texture coordinates (v down)
	static const RA3Render::Attribute QUAD[] = {{"POSITION0", VK8_ATTR_FLOAT3, 0}, {"TEXCOORD0", VK8_ATTR_FLOAT2, 3 * sizeof(float)}};
	static const float quad[4][5] = {{-1, 1, 0, 0, 0}, {1, 1, 0, 1, 0}, {-1, -1, 0, 0, 1}, {1, -1, 0, 1, 1}};
	static const uint16_t corners[6] = {0, 1, 2, 2, 1, 3};
	bool ok = false;
	// 1. the static displacement: the effect turns the quad's clip position into a world position through
	// ProjectionI and ViewI (Red Alert 3's displacement camera): here straight onto the area's box
	if (RA3Render::beginTarget(g.waves[0], 0))
	{
		RA3Render::EffectDraw fx;
		if (fx.begin("OceanDisplacement", "StaticDisplacement", view))
		{
			RA3Render::Mat boxI = RA3Render::Mat::identity();
			boxI.m[0][0] = (box[2] - box[0]) / 2;
			boxI.m[1][1] = (box[3] - box[1]) / 2;
			boxI.m[3][0] = (box[0] + box[2]) / 2;
			boxI.m[3][1] = (box[1] + box[3]) / 2;
			fx.setMatrix("ProjectionI", boxI, 4);
			fx.setMatrix("ViewI", RA3Render::Mat::identity(), 4);
			fx.texture("Water.StaticDisplacementTexture", textureNamed("Octave3_NRM"));
			ok = fx.drawClient(QUAD, 2, 5 * sizeof(float), quad, 4, corners, 6, 2);
		}
		// (V3) the sea's particles (OceanDisplacement.scrapeh: renderWaterDisplacement, renderbin OceanDisplacement): the wave
		// particles of the wakes and splashes, the idle ships' rings; world positions to the box's clip space
		if (ok)
		{
			RA3Render::Mat toBox = RA3Render::Mat::identity();
			const float hx = std::max(1.0f, (box[2] - box[0]) / 2), hy = std::max(1.0f, (box[3] - box[1]) / 2);
			toBox.m[0][0] = 1 / hx;
			toBox.m[1][1] = 1 / hy;
			toBox.m[2][2] = 0;
			toBox.m[3][0] = -(box[0] + box[2]) / 2 / hx;
			toBox.m[3][1] = -(box[1] + box[3]) / 2 / hy;
			toBox.m[3][2] = 0.5f;
			RA3Particles::drawDisplacement(toBox, 2 * hx / DISPLACEMENT_SIZE);
		}
		RA3Render::endTarget();
	}
	// 2., 3. the blur across, then down (back into the first texture); CSE_RA3_WATERDBG 512: none (to see where things are)
	static const int dbgBlur = getenv("CSE_RA3_WATERDBG") ? atoi(getenv("CSE_RA3_WATERDBG")) : 0;
	for (int pass = 0; pass < 2 && ok && !(dbgBlur & 512); ++pass)
	{
		ok = false;
		if (!RA3Render::beginTarget(g.waves[1 - pass], 0))
			break;
		RA3Render::EffectDraw fx;
		if (fx.begin("OceanDisplacement", pass ? "BlurV" : "BlurU", view))
		{
			fx.texture("Water.DisplacementTexture", g.waves[pass]);
			fx.set("Water.DisplacementTextureSize", (float)DISPLACEMENT_SIZE);
			ok = fx.drawClient(QUAD, 2, 5 * sizeof(float), quad, 4, corners, 6, 2);
		}
		RA3Render::endTarget();
	}
	return ok;
}

/// (gap table, next step 2) Below the water as Red Alert 3 does it (InGame.scrape: after the solid objects, callproc
/// renderUnderwaterDeferred), over every pixel of the scene: DepthMap.scrapeh keeps the scene's depth as view-space depth
/// (PostFX_LinearDepth from the depth buffer), UnderwaterDeferred.fx rebuilds each pixel's world position from it; below
/// the water (z 200, CommonUnderwater.fxh) Tint multiplies the pixel by its depth colour, Caustics adds the caustics (their
/// normal from the position's derivatives). So the floats under the buildings on the water, the hulls of the ships and
/// whatever else lies below the water darken and turn teal with depth as the sea bed does -- before only the sea bed did
/// (the terrain drawn again, RA3TerrainRender::drawUnderwater): every building on the water stood in a bright yellow patch,
/// its floats. CSE_RA3_WATERDBG: 1 no tint, 2 no caustics. false when it cannot (the depth buffer cannot be read)
/// the scene's depth buffer as view-space depth into g.depthLinear (DepthMap.scrapeh: PostFX_LinearDepth); false when it
/// cannot (the depth buffer cannot be read)
bool makeLinearDepth(CameraClass *camera, const RA3Render::View &view)
{
	unsigned width = 0, height = 0;
	if (!RA3Render::sceneSize(view, width, height) || !width || !height)
		return false;
	if (width != g.depthWidth || height != g.depthHeight)
	{
		RA3Render::destroyTexture(g.depthRaw);
		RA3Render::destroyTexture(g.depthLinear);
		g.depthRaw = RA3Render::createRenderTarget(width, height, true);
		g.depthLinear = RA3Render::createRenderTarget(width, height, true);
		g.depthWidth = width;
		g.depthHeight = height;
	}
	if (!g.depthRaw || !g.depthLinear || !RA3Render::copySceneDepth(view, g.depthRaw))
	{
		if (!g.deferredLogged)
		{
			g.deferredLogged = true;
			fprintf(stderr, "[ra3water] below the water: the scene's depth cannot be read (%ux%u): the sea bed only\n", width, height);
			fflush(stderr);
		}
		return false;
	}
	RA3Render::Mat viewMatrix, projection;
	RA3TerrainRender::cameraMatrices(camera, viewMatrix, projection);
	const RA3Render::Mat projectionI = projection.inverse();
	// a quad over the whole view: clip position (y up), texture coordinates (v down)
	static const RA3Render::Attribute QUAD[] = {{"POSITION0", VK8_ATTR_FLOAT3, 0}, {"TEXCOORD0", VK8_ATTR_FLOAT2, 3 * sizeof(float)}};
	static const float quad[4][5] = {{-1, 1, 0, 0, 0}, {1, 1, 0, 1, 0}, {-1, -1, 0, 0, 1}, {1, -1, 0, 1, 1}};
	static const uint16_t corners[6] = {0, 1, 2, 2, 1, 3};
	// the view-space depth (PostFX_LinearDepth: into a target of floats of the view's size, all of it)
	bool ok = false;
	if (RA3Render::beginTarget(g.depthLinear, 0xFFFFFFFFu))
	{
		RA3Render::View whole = view;
		whole.x = whole.y = whole.width = whole.height = 0;
		RA3Render::EffectDraw fx;
		if (fx.begin("PostFX_LinearDepth", "LinearDepth", whole))
		{
			fx.texture("PostEffect.DepthBufferTexture", g.depthRaw);
			fx.setMatrix("ProjectionI", projectionI, 4);
			ok = fx.drawClient(QUAD, 2, 5 * sizeof(float), quad, 4, corners, 6, 2);
		}
		RA3Render::endTarget();
	}
	if (ok)
		g.depthFrame = WW3D::Get_Frame_Count();
	return ok;
}

bool underwaterDeferred(CameraClass *camera, const RA3Render::View &view, unsigned long long depthLut, unsigned long long caustics)
{
	// 1. the view-space depth
	if (!makeLinearDepth(camera, view))
		return false;
	unsigned width = g.depthWidth, height = g.depthHeight;
	RA3Render::Mat viewMatrix, projection;
	RA3TerrainRender::cameraMatrices(camera, viewMatrix, projection);
	const RA3Render::Mat viewI = viewMatrix.inverse(), projectionI = projection.inverse();
	static const RA3Render::Attribute QUAD[] = {{"POSITION0", VK8_ATTR_FLOAT3, 0}, {"TEXCOORD0", VK8_ATTR_FLOAT2, 3 * sizeof(float)}};
	static const float quad[4][5] = {{-1, 1, 0, 0, 0}, {1, 1, 0, 1, 0}, {-1, -1, 0, 0, 1}, {1, -1, 0, 1, 1}};
	static const uint16_t corners[6] = {0, 1, 2, 2, 1, 3};
	// 2. the tint, then the caustics: those of the highest shader quality (Caustics_U, in three colours: the light split as
	// it refracts); CSE_RA3_CAUSTICS=high: High's (Caustics, one colour)
	static const int dbg = getenv("CSE_RA3_WATERDBG") ? atoi(getenv("CSE_RA3_WATERDBG")) : 0;
	static const bool highCaustics = getenv("CSE_RA3_CAUSTICS") && _stricmp(getenv("CSE_RA3_CAUSTICS"), "high") == 0;
	unsigned drawn = 0;
	for (const char *technique : {"Tint", highCaustics ? "Caustics" : "Caustics_U"})
	{
		if (((dbg & 1) && technique[0] == 'T') || ((dbg & 2) && technique[0] == 'C'))
			continue;
		RA3Render::EffectDraw fx;
		if (!fx.begin("UnderwaterDeferred", technique, view, true))
			continue;
		fx.texture("WW3D.DepthTexture", g.depthLinear);
		fx.texture("Water.DepthLutTexture", depthLut);
		fx.texture("Water.CausticsTexture", caustics);
		fx.setMatrix("ViewI", viewI, 4);
		fx.setMatrix("ProjectionI", projectionI, 4);
		drawn += fx.drawClient(QUAD, 2, 5 * sizeof(float), quad, 4, corners, 6, 2) ? 1 : 0;
	}
	if (!g.deferredLogged)
	{
		g.deferredLogged = true;
		fprintf(stderr, "[ra3water] below the water: from the scene's depth (%ux%u), %u passes; depth colours %s, caustics %s\n", width,
		        height, drawn, depthLut ? "yes" : "NO", caustics ? "yes" : "NO");
		fflush(stderr);
	}
	return true;
}

} // namespace
bool draw(CameraClass *camera)
{
	if (!camera || !RA3Render::ready())
		return false;
	if (!g.built)
		build();
	if (g.areas.empty())
		return false;

	RA3Render::View view;
	RA3TerrainRender::makeView(camera, view);
	// (test3) the sea's own Time (RA3Render::waterTime)
	view.time = RA3Render::waterTime();

	const bool cc3Water = cc3WaterRenderOn();
	bool hasOceanArea = !cc3Water;
	if (cc3Water)
	{
		for (const Area &a : g.areas)
		{
			const Material *m = material(a.shader);
			if (!m || !isCC3WaterShader(*m))
			{
				hasOceanArea = true;
				break;
			}
		}
	}

	// the waves first (their own render targets, before the scene's copies)
	static const int dbgWaves = getenv("CSE_RA3_WATERDBG") ? atoi(getenv("CSE_RA3_WATERDBG")) : 0;
	bool waves = false;
	if (hasOceanArea)
	{
		waveRegion(view, g.areas[0], g.region);
		waves = !(dbgWaves & 64) && updateWaves(view, g.region);
	}

	// 0. the reflection: the terrain mirrored at the water (Red Alert 3 and C&C3 draw objects there too)
	const RA3Terrain::MapWaterSettings &ws = RA3Terrain::mapWaterSettings();
	const bool wantReflection = !(dbgWaves & 4) && (hasOceanArea || !ws.valid || ws.reflection);
	const float reflHeight = (!hasOceanArea && ws.valid && ws.reflectionHeight > 0.0f) ? ws.reflectionHeight : g.areas[0].height;
	bool reflectionReady = false;
	if (wantReflection && !g.reflectionDrawable)
	{
		RA3Render::destroyTexture(g.reflection);
		g.reflection = RA3Render::createLinearTarget(REFLECTION_SIZE, REFLECTION_SIZE);   // (Ocean.fx: linear colours)
		g.reflectionDrawable = g.reflection != 0;
	}
	RA3Render::View mirrored;
	RA3Render::Mat mirroredView, mirroredProj;
	g.reflProbe.valid = false;
	if (wantReflection && g.reflectionDrawable &&
	    reflectionView(camera, reflHeight, REFLECTION_SIZE, view, mirrored, &mirroredView, &mirroredProj) &&
	    RA3Render::beginTarget(g.reflection, 0xFF000000u))
	{
		// (perf) the reflection culling's setup: where the camera is, what it sees, and the plane to mirror at
		g.reflProbe.valid = true;
		for (int k = 0; k < 3; ++k)
			g.reflProbe.eye[k] = view.eye[k];
		g.reflProbe.height = reflHeight;
		g.reflProbe.viewProj = view.viewProj;
		RA3TerrainRender::drawReflection(mirrored, hasOceanArea ? 200.0f : reflHeight);
		// (V4) and the units and buildings (WaterReflection.scrapeh), not only the terrain
		RA3ModelDraw::renderReflection(&mirrored);
		// (2026-10-29) and the particles, seen from the mirrored eye
		RA3Render::View particles = mirrored;
		particles.eye[2] = 2 * reflHeight - particles.eye[2];
		RA3Particles::renderReflection(particles, mirroredView, mirroredProj);
		RA3Render::endTarget();
		reflectionReady = true;
	}

	// 1. below the water (Red Alert 3 only; CC3/KW have no UnderwaterDeferred.fx / FXDepthLut / FXCaustics):
	// darker and bluer with depth, caustics (UnderwaterDeferred.scrapeh: the effect's FXDepthLut,
	// set by the script itself; its alpha is the caustics' strength, none deeper than about 45). (V3 of the comparison
	// with the original, 2026-10-28) R10.6 took the water area's own table (LUTDepthTint.tga, a 24-bit picture: no
	// alpha, so caustics at full strength at every depth, and far bluer at depth) -- the deep sea came out bright blue
	// under white streaks where the original's shows its sea bed in dark teal. CSE_RA3_WATERLUT=<a picture under
	// Art\Terrain\>: another table, for comparing pictures
	if (hasOceanArea)
	{
		if (!g.depthColorsLooked)
		{
			g.depthColorsLooked = true;
			const char *other = getenv("CSE_RA3_WATERLUT");
			if (other && *other)
				g.depthColors = RA3Render::fileTexture((std::string("Art\\Terrain\\") + other).c_str());
			if (!g.depthColors)
				g.depthColors = textureNamed("FXDepthLut");
			// (2026-10-30) CSE_RA3_TEXTURE_DUMP=<folder>: the depth colours and the caustics written there as .dds (to look at them)
			if (const char *dir = getenv("CSE_RA3_TEXTURE_DUMP"))
				for (const char *name : {"FXDepthLut", "FXCaustics"})
				{
					const Sage::Asset *t = findAsset("Texture", name);
					const uint8_t *dds = nullptr;
					uint32_t size = 0;
					if (t && Sage::textureDDS(*t, dds, size))
						if (FILE *f = fopen((std::string(dir) + "/" + name + ".dds").c_str(), "wb"))
						{
							fwrite(dds, 1, size, f);
							fclose(f);
						}
				}
			fprintf(stderr, "[ra3water] depth colours: %s%s\n", other && *other ? other : "FXDepthLut", g.depthColors ? "" : " (not found)");
			fflush(stderr);
		}
		// (gap table, next step 2) every pixel below the water, from the scene's depth (underwaterDeferred); CSE_RA3_UNDERWATER=
		// terrain: the sea bed only, drawn again (as before; also when the depth buffer cannot be read)
		static const bool terrainOnly = getenv("CSE_RA3_UNDERWATER") && _stricmp(getenv("CSE_RA3_UNDERWATER"), "terrain") == 0;
		// (2026-10-30, test5: the sea bed's own colours, to compare) CSE_RA3_UNDERWATER=off: nothing below the water
		static const bool underwaterOff = getenv("CSE_RA3_UNDERWATER") && _stricmp(getenv("CSE_RA3_UNDERWATER"), "off") == 0;
		const unsigned long long caustics = textureNamed("FXCaustics");
		if (underwaterOff || (cc3Water && (!g.depthColors || !caustics)))
			;
		else if (terrainOnly || !underwaterDeferred(camera, view, g.depthColors, caustics))
			RA3TerrainRender::drawUnderwater(view, g.depthColors, caustics);
	}

	// 2. what the water shows through: the scene so far (Ocean.fx refraction)
	bool copied = false;
	if (hasOceanArea)
	{
		unsigned width = 0, height = 0;
		if (RA3Render::sceneSize(view, width, height) && (width != g.refractionWidth || height != g.refractionHeight))
		{
			RA3Render::destroyTexture(g.refraction);
			g.refraction = RA3Render::createLinearTarget(width, height);   // (the scene's gamma-space colours, decoded when sampled)
			g.refractionWidth = width;
			g.refractionHeight = height;
		}
		copied = RA3Render::copyScene(view, g.refraction);
	}

	// 3. the areas (CSE_RA3_WATERDBG: 4 no reflection, 16 no water surface, 32 no foam, 64 no waves, 128 no sun)
	static const int dbg = getenv("CSE_RA3_WATERDBG") ? atoi(getenv("CSE_RA3_WATERDBG")) : 0;
	unsigned drawn = 0;
	if (dbg & 16)
		return true;
	static const RA3Render::Attribute ATTRIBUTES[] = {{"POSITION0", VK8_ATTR_FLOAT2, 0}};
	for (Area &a : g.areas)
	{
		const Material *m = material(a.shader);
		if (!m)
			continue;
		if (isCC3WaterShader(*m))
		{
			buildCC3Mesh(a);
			if (!a.cc3VertexBuffer || !a.cc3IndexBuffer)
				continue;
			static const char *techOverride = getenv("CSE_CC3_WATER_TECH");
			const char *tech = (techOverride && *techOverride) ? techOverride : m->technique.c_str();
			RA3Render::EffectDraw fx;
			if (!fx.begin(m->effect.c_str(), tech, view, true))
				continue;
			fx.constants(m->mesh.constants.data(), m->mesh.constants.size());
			if (dbg & 128)
			{
				static const float zero[24] = {};
				fx.set("DirectionalLight", zero, 24);
			}
			RA3Render::Mat camView, camProj;
			RA3TerrainRender::cameraMatrices(camera, camView, camProj);
			RA3Render::Mat camViewInv = RA3Render::Mat::identity();
			if (!RA3Render::invert(camView, camViewInv))
				for (int k = 0; k < 3; ++k)
					camViewInv.m[3][k] = view.eye[k];
			const RA3Render::Mat world = RA3Render::Mat::identity();
			fx.setMatrix("World", world, 4);
			fx.setMatrix("View", camView, 4);
			fx.setMatrix("Projection", camProj, 4);
			fx.setMatrix("WorldView", camView, 4);
			fx.setMatrix("WorldViewProjection", view.viewProj, 4);
			fx.setMatrix("ViewInverse", camViewInv, 4);
			// CC3 1.9 0x75DADC: WaterDraw.* parameter bindings (0x75D9F6, 0x75DA43, 0x75DA6A, 0x75DAA3)
			const RA3Terrain::MapEnvironment &me = RA3Terrain::mapEnvironment();
			fx.set("WaterDraw.BlendUsingTerrainAlpha", 1.0f);
			fx.set("WaterDraw.TransparentWaterDepth", me.valid ? me.waterMaxAlphaDepth : 0.0f);
			fx.set("WaterDraw.MinWaterOpacity", me.valid ? me.deepWaterAlpha : 1.0f);
			fx.texture("WaterDraw.ReflectionTexture", reflectionReady && !(dbg & 4) ? g.reflection : g.displacement);
			static const RA3Render::Attribute CC3_ATTRIBUTES[] = {
				{"POSITION0", VK8_ATTR_FLOAT3, offsetof(CC3WaterVertex, position)},
				{"NORMAL0", VK8_ATTR_FLOAT3, offsetof(CC3WaterVertex, normal)},
				{"TEXCOORD0", VK8_ATTR_FLOAT2, offsetof(CC3WaterVertex, uv0)},
				{"TEXCOORD1", VK8_ATTR_FLOAT2, offsetof(CC3WaterVertex, uv1)},
			};
			if (fx.draw(CC3_ATTRIBUTES, 4, sizeof(CC3WaterVertex), a.cc3VertexBuffer, a.cc3VertexCount,
			            a.cc3IndexBuffer, a.cc3IndexCount, 4))
				++drawn;
			continue;
		}
		RA3Render::EffectDraw fx;
		if (!fx.begin(m->effect.c_str(), m->technique.c_str(), view, true))
			continue;
		fx.constants(m->mesh.constants.data(), m->mesh.constants.size());
		if (dbg & 32)
			fx.texture("Foam", g.displacement);
		if (dbg & 128)
		{
			static const float zero[24] = {};
			fx.set("DirectionalLight", zero, 24);
		}
		if (const Sage::ShaderConstant *octave = m->mesh.constant("Octave"))
			fx.texture("Water.StaticDisplacementTexture", RA3Render::assetTexture(octave->texture));
		if (const unsigned long long octave3 = textureNamed("Octave3_NRM"))
			fx.texture("Water.StaticDisplacementTexture", octave3);   // (what Red Alert 3 binds there: OceanDisplacement.scrapeh)
		const RA3Render::Lights &lights = RA3Render::environment().terrain;
		const float up[3] = {0, 0, 1};
		// (R10.6) The sky in the water (Ocean.fx: the light-space FXOceanCubeMap x the sun x Fresnel x 2): none. Red Alert 3's
		// own pictures show nothing of it -- with it the water under the evening sun is hazed over in orange-grey, without it
		// the water is the original's colour everywhere, its foam (also the sun's colour) still on the crests. Whatever
		// leaves it empty in Red Alert 3 (its light-space cube for water black, or the term shadowed off), a black cube
		// here; CSE_RA3_WATERENV=1: the effect's formula as written.
		// (2026-10-30, test5, the user's observation: the original's water is red-brown where it reflects the sky, teal
		// where it does not) The formula as written, now that the term is shadowed (the shadow map came after R10.6): the
		// shelf north of the base and the western sea red-brown where the evening sun reaches the water, teal in the
		// shadows, the bay unchanged (build/v5/view/sb4.jpg, env_bay.jpg). CSE_RA3_WATERENV=0: none, as R10.6
		static const bool waterEnv = !(getenv("CSE_RA3_WATERENV") && atoi(getenv("CSE_RA3_WATERENV")) == 0);
		fx.texture("Water.LightSpaceEnvironmentMap",
		           waterEnv ? RA3Render::environmentCube(findAsset("Texture", "FXOceanCubeMap"), lights.count ? lights.direction[0] : up)
		                    : RA3Render::blackCube());
		fx.texture("Water.ReflectionTexture", g.reflection && !(dbg & 4) ? g.reflection : g.displacement);   // (black when there is none)
		fx.texture("Water.RefractionTexture", g.refraction);
		fx.texture("Water.DisplacementTexture", waves ? g.waves[0] : g.displacement);
		fx.set("Water.DisplacementTextureSize", waves ? (float)DISPLACEMENT_SIZE : 4.0f);
		// (V3) Ocean.fx reads the displacement at PositionXY, its world position PositionXY x World: both in the waves'
		// region (the area's own box when the region is it)
		const float *r = g.region;
		const bool ownBox = r[0] == a.x0 && r[1] == a.y0 && r[2] == a.x1 && r[3] == a.y1;
		RA3Render::Mat world = RA3Render::Mat::identity();
		world.m[0][0] = r[2] - r[0];
		world.m[1][1] = r[3] - r[1];
		world.m[3][0] = r[0];
		world.m[3][1] = r[1];
		world.m[3][2] = a.height;
		fx.setMatrix("World", world, 3);
		if (ownBox)
		{
			if (fx.draw(ATTRIBUTES, 1, 2 * sizeof(float), a.vertexBuffer, a.vertexCount, a.indexBuffer, a.indexCount, 4))
				++drawn;
			continue;
		}
		// (test3, 2026-10-28, the user: "the waves still look like jelly") a fine grid over the waves' region, as Ocean.fx's
		// PositionXY (0..1 over the displacement's region, the displacement read at it) wants: CSE_RA3_WATER_GRID cells a side
		// (128: 8-12 units each), those with water at a corner (the area's mask). The area's triangles (up to 100 units)
		// moved each vertex by the waves far apart from its neighbours: the triangles swung to and fro as the waves went
		// by, the whole sea wobbling (the original's test3 video: no such motion; optical flow over its sea 0.06 px a frame
		// at large scale, ours 0.25 then, 0.07 on a 25-unit mesh). When the view is wider than the region may be: as before
		const unsigned cells = gridCells();
		if (cells && g.regionCoversView)
		{
			if (g.grid.size() != (size_t)(cells + 1) * (cells + 1) * 2)
			{
				g.grid.clear();
				for (unsigned j = 0; j <= cells; ++j)
					for (unsigned i = 0; i <= cells; ++i)
					{
						g.grid.push_back((float)i / cells);
						g.grid.push_back((float)j / cells);
					}
			}
			if (memcmp(a.gridRegion, r, sizeof(a.gridRegion)) != 0)
			{
				memcpy(a.gridRegion, r, sizeof(a.gridRegion));
				a.gridIndices.clear();
				const float cx = (r[2] - r[0]) / cells, cy = (r[3] - r[1]) / cells;
				for (unsigned j = 0; j < cells; ++j)
					for (unsigned i = 0; i < cells; ++i)
					{
						const float wx = r[0] + i * cx, wy = r[1] + j * cy;
						if (!a.inside(wx, wy) && !a.inside(wx + cx, wy) && !a.inside(wx, wy + cy) && !a.inside(wx + cx, wy + cy))
							continue;
						const uint32_t v = j * (cells + 1) + i;
						const uint32_t q[6] = {v, v + 1, v + cells + 2, v, v + cells + 2, v + cells + 1};
						a.gridIndices.insert(a.gridIndices.end(), q, q + 6);
					}
			}
			if (!a.gridIndices.empty() &&
			    fx.drawClient(ATTRIBUTES, 1, 2 * sizeof(float), g.grid.data(), (unsigned)(g.grid.size() / 2), a.gridIndices.data(),
			                  (unsigned)a.gridIndices.size(), 4))
				++drawn;
			continue;
		}
		static std::vector<float> placed;
		placed.resize(a.positions.size());
		const float sx = (a.x1 - a.x0) / (r[2] - r[0]), sy = (a.y1 - a.y0) / (r[3] - r[1]);
		const float ox = (a.x0 - r[0]) / (r[2] - r[0]), oy = (a.y0 - r[1]) / (r[3] - r[1]);
		for (size_t k = 0; k + 1 < a.positions.size(); k += 2)
		{
			placed[k] = a.positions[k] * sx + ox;
			placed[k + 1] = a.positions[k + 1] * sy + oy;
		}
		if (fx.drawClient(ATTRIBUTES, 1, 2 * sizeof(float), placed.data(), a.vertexCount, a.indices.data(), a.indexCount, 4))
			++drawn;
	}
	if (!g.logged)
	{
		g.logged = true;
		unsigned triangles = 0;
		for (const Area &a : g.areas)
			triangles += (a.cc3IndexCount ? a.cc3IndexCount : a.indexCount) / 3;
		fprintf(stderr, "[ra3water] %u water areas (%u triangles), %u drawn; refraction %ux%u %s; waves %s; grid %u cells a side over "
		        "%.0f units%s\n", (unsigned)g.areas.size(), triangles, drawn, g.refractionWidth, g.refractionHeight,
		        copied ? "copied" : "NOT copied", waves ? "yes" : "no", gridCells(), g.region[2] - g.region[0],
		        g.regionCoversView ? "" : " (not this frame: the view is wider)");
		fflush(stderr);
	}
	return true;
}

bool reflectionHitsVisibleWater(const float center[3], float radius)
{
	static const bool off = getenv("CSE_RA3_REFLECTION_CULL") && getenv("CSE_RA3_REFLECTION_CULL")[0] == '0';
	if (off || !g.reflProbe.valid)
		return true;
	const float (&v)[4][4] = g.reflProbe.viewProj.m;
	const float h = g.reflProbe.height, eyeZ = g.reflProbe.eye[2];
	if (eyeZ <= h + 1.0f)
		return true;    // the camera at or under the water: everything may show
	// the mirror of the bounds at the plane: its centre and the extremes the reflection's cone may pass
	// through (the mirrored sphere's lowest point, and the four horizontal ones)
	const float mirrorZ = 2 * h - center[2];
	const float points[5][3] = {
		{center[0], center[1], mirrorZ},
		{center[0] + radius, center[1], mirrorZ},
		{center[0] - radius, center[1], mirrorZ},
		{center[0], center[1] + radius, mirrorZ},
		{center[0], center[1] - radius, 2 * h - center[2] - radius},
	};
	for (const float *p : points)
	{
		// the ray from the camera's eye through the mirrored point: where it meets the water plane
		const float dz = p[2] - eyeZ;
		if (dz >= 0)
			continue;    // the mirrored point is not under the eye's side of the plane
		const float t = (h - eyeZ) / dz;
		if (t <= 0 || t >= 1)
			continue;
		const float x = g.reflProbe.eye[0] + t * (p[0] - g.reflProbe.eye[0]);
		const float y = g.reflProbe.eye[1] + t * (p[1] - g.reflProbe.eye[1]);
		bool water = false;
		for (const Area &a : g.areas)
			if (a.inside(x, y))
			{
				water = true;
				break;
			}
		if (!water)
			continue;
		// and the water point must be on the screen (the same clip matrix the scene draws with;
		// a little margin: the point test is narrower than the bounds it stands for)
		float clip[4];
		for (int r = 0; r < 4; ++r)
			clip[r] = v[r][0] * x + v[r][1] * y + v[r][2] * h + v[r][3];
		if (clip[3] > 0 && fabsf(clip[0]) <= clip[3] * 1.1f && fabsf(clip[1]) <= clip[3] * 1.1f &&
		    clip[2] >= -clip[3] * 0.1f && clip[2] <= clip[3] * 1.1f)
			return true;
	}
	return false;
}


void reset()
{
	destroy();
}

unsigned long long sceneDepth(CameraClass *camera)
{
	if (g.depthLinear && g.depthFrame == WW3D::Get_Frame_Count())
		return g.depthLinear;
	if (!camera || !RA3Render::ready())
		return 0;
	// (no water drawn this frame: made now, from the depth buffer as it is; Red Alert 3 draws the depth map before the
	// water too, DepthMap.scrapeh, but with no water there is nothing between)
	RA3Render::View view;
	RA3TerrainRender::makeView(camera, view);
	return makeLinearDepth(camera, view) ? g.depthLinear : 0;
}

} // namespace RA3WaterRender
