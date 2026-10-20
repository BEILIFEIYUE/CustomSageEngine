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
#include "Common/SageW3D.h"
#include "GameLogic/PolygonTrigger.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"

#include "gfxprogram.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cmath>
#include <string>
#include <vector>

namespace RA3WaterRender
{

namespace
{

const float MAX_EDGE = 200;     // world units: the longest edge of a water triangle
const unsigned REFLECTION_SIZE = 512;   // pixels (WaterReflection.scrapeh)

/// a water area: its outline as triangles over its box (PositionXY 0..1)
struct Area
{
	std::string shader;                 // the W3DMesh whose effect and material it uses
	float x0 = 0, y0 = 0, x1 = 1, y1 = 1, height = 0;
	unsigned long long vertexBuffer = 0, indexBuffer = 0;
	unsigned vertexCount = 0, indexCount = 0;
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
	bool reflectionDrawable = false;     // (made at the reflection's size)
	unsigned refractionWidth = 0, refractionHeight = 0;
	bool logged = false;
};
State g;

void destroy()
{
	for (Area &a : g.areas)
	{
		RA3Render::destroyBuffer(a.vertexBuffer);
		RA3Render::destroyBuffer(a.indexBuffer);
	}
	RA3Render::destroyTexture(g.refraction);
	RA3Render::destroyTexture(g.reflection);
	RA3Render::destroyTexture(g.displacement);
	g = State();
}

const Sage::Asset *findAsset(const char *type, const char *name)
{
	return TheSageAssetManager && name && *name ? TheSageAssetManager->find(type, name) : nullptr;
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
			m.valid = true;
		}
	fprintf(stderr, "[ra3water] water %s: %s%s%s\n", shader.c_str(), m.valid ? "effect " : "not found",
	        m.valid ? m.effect.c_str() : "", error.empty() ? "" : (" (" + error + ")").c_str());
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
		const RA3WaterLook &look = t->getRA3WaterLook();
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
				if (longest > MAX_EDGE * MAX_EDGE && stack.size() < 1u << 20)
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
		a.vertexBuffer = RA3Render::createBuffer(positions.data(), positions.size() * sizeof(float));
		a.indexBuffer = RA3Render::createBuffer(indices.data(), indices.size() * sizeof(uint32_t));
		a.vertexCount = (unsigned)(positions.size() / 2);
		a.indexCount = (unsigned)indices.size();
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

unsigned long long textureNamed(const char *name)
{
	return RA3Render::assetTexture(findAsset("Texture", name));
}

/// the inverse of a 4 x 4 matrix (Gauss-Jordan); false when it has none
bool inverse(const RA3Render::Mat &in, RA3Render::Mat &out)
{
	double a[4][8];
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 8; ++j)
			a[i][j] = j < 4 ? in.m[i][j] : (j - 4 == i ? 1.0 : 0.0);
	for (int c = 0; c < 4; ++c)
	{
		int pivot = c;
		for (int r = c + 1; r < 4; ++r)
			if (fabs(a[r][c]) > fabs(a[pivot][c]))
				pivot = r;
		if (fabs(a[pivot][c]) < 1e-12)
			return false;
		for (int j = 0; j < 8; ++j)
			std::swap(a[c][j], a[pivot][j]);
		const double d = a[c][c];
		for (int j = 0; j < 8; ++j)
			a[c][j] /= d;
		for (int r = 0; r < 4; ++r)
			if (r != c)
			{
				const double f = a[r][c];
				for (int j = 0; j < 8; ++j)
					a[r][j] -= f * a[c][j];
			}
	}
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 4; ++j)
			out.m[i][j] = (float)a[i][j + 4];
	return true;
}

/// The view into the water's reflection: the world mirrored at the water height, the camera's
/// projection with its near plane turned onto the water (oblique clipping, after E. Lengyel: what
/// lies below the water is not drawn), and upside down: Ocean.fx looks the reflection up at
/// 0.5 * (clip.xy / w + 1), y up.
bool reflectionView(CameraClass *camera, float height, unsigned size, const RA3Render::View &main, RA3Render::View &out)
{
	RA3Render::Mat view, projection;
	RA3TerrainRender::cameraMatrices(camera, view, projection);
	RA3Render::Mat mirror = RA3Render::Mat::identity();      // z -> 2 h - z
	mirror.m[2][2] = -1;
	mirror.m[3][2] = 2 * height;
	const RA3Render::Mat reflectedView = mirror * view;
	RA3Render::Mat viewInverse, projectionInverse;
	if (!inverse(reflectedView, viewInverse) || !inverse(projection, projectionInverse))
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
	out.x = out.y = 0;
	out.width = out.height = size;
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

	// 0. the reflection: the terrain mirrored at the water (Red Alert 3 draws objects there too)
	if (!g.reflectionDrawable)
	{
		RA3Render::destroyTexture(g.reflection);
		g.reflection = RA3Render::createRenderTarget(REFLECTION_SIZE, REFLECTION_SIZE);
		g.reflectionDrawable = g.reflection != 0;
	}
	RA3Render::View mirrored;
	if (g.reflectionDrawable && reflectionView(camera, g.areas[0].height, REFLECTION_SIZE, view, mirrored) &&
	    RA3Render::beginTarget(g.reflection, 0xFF000000u))
	{
		RA3TerrainRender::drawReflection(mirrored);
		RA3Render::endTarget();
	}

	// 1. below the water: darker with depth, caustics
	RA3TerrainRender::drawUnderwater(view, textureNamed("FXDepthLut"), textureNamed("FXCaustics"));

	// 2. what the water shows through: the scene so far
	unsigned width = 0, height = 0;
	if (RA3Render::sceneSize(view, width, height) && (width != g.refractionWidth || height != g.refractionHeight))
	{
		RA3Render::destroyTexture(g.refraction);
		g.refraction = RA3Render::createRenderTarget(width, height);
		g.refractionWidth = width;
		g.refractionHeight = height;
	}
	const bool copied = RA3Render::copyScene(view, g.refraction);

	// 3. the areas
	unsigned drawn = 0;
	static const RA3Render::Attribute ATTRIBUTES[] = {{"POSITION0", VK8_ATTR_FLOAT2, 0}};
	for (const Area &a : g.areas)
	{
		const Material *m = material(a.shader);
		if (!m)
			continue;
		RA3Render::EffectDraw fx;
		if (!fx.begin(m->effect.c_str(), m->technique.c_str(), view, true))
			continue;
		fx.constants(m->mesh.constants.data(), m->mesh.constants.size());
		if (const Sage::ShaderConstant *octave = m->mesh.constant("Octave"))
			fx.texture("Water.StaticDisplacementTexture", RA3Render::assetTexture(octave->texture));
		const RA3Render::Lights &lights = RA3Render::environment().terrain;
		const float up[3] = {0, 0, 1};
		fx.texture("Water.LightSpaceEnvironmentMap",
		           RA3Render::environmentCube(findAsset("Texture", "FXOceanCubeMap"), lights.count ? lights.direction[0] : up));
		fx.texture("Water.ReflectionTexture", g.reflection ? g.reflection : g.displacement);   // (black when there is none)
		fx.texture("Water.RefractionTexture", g.refraction);
		fx.texture("Water.DisplacementTexture", g.displacement);
		fx.set("Water.DisplacementTextureSize", 4.0f);
		fx.set("HasShadow", 0.0f);
		RA3Render::Mat world = RA3Render::Mat::identity();
		world.m[0][0] = a.x1 - a.x0;
		world.m[1][1] = a.y1 - a.y0;
		world.m[3][0] = a.x0;
		world.m[3][1] = a.y0;
		world.m[3][2] = a.height;
		fx.setMatrix("World", world, 3);
		if (fx.draw(ATTRIBUTES, 1, 2 * sizeof(float), a.vertexBuffer, a.vertexCount, a.indexBuffer, a.indexCount, 4))
			++drawn;
	}
	if (!g.logged)
	{
		g.logged = true;
		unsigned triangles = 0;
		for (const Area &a : g.areas)
			triangles += a.indexCount / 3;
		fprintf(stderr, "[ra3water] %u water areas (%u triangles), %u drawn; refraction %ux%u %s\n", (unsigned)g.areas.size(),
		        triangles, drawn, g.refractionWidth, g.refractionHeight, copied ? "copied" : "NOT copied");
		fflush(stderr);
	}
	return true;
}

void reset()
{
	destroy();
}

} // namespace RA3WaterRender
