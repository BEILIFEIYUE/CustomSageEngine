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


// RA3Shadows.cpp -- see RA3Shadows.h.

#include <windows.h>

#include "Common/GameCommon.h"
#include "Common/SageGame.h"
#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3Shadows.h"
#include "W3DDevice/GameClient/RA3/RA3TerrainRender.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace RA3Shadows
{

namespace
{

using RA3Render::Mat;

const unsigned SIZE = 2048;             // texels per side
const float MAX_DISTANCE = 3000;        // a corner of the view further than this along its ray is cut there
const float MAX_RADIUS = 2000;          // the square the map covers: at most 2 x this a side
const float RADIUS_STEP = 50;           // the square grows and shrinks in steps (fewer changes of texel size)
const float HEADROOM = 600;             // casters this far above the ground around the view still cast

unsigned long long g_map = 0;
bool g_failed = false;
bool g_logged = false;

void transform(const Mat &m, const float in[4], float out[4])
{
	for (int j = 0; j < 4; ++j)
		out[j] = in[0] * m.m[0][j] + in[1] * m.m[1][j] + in[2] * m.m[2][j] + in[3] * m.m[3][j];
}

/// a point of the view (clip x and y, z from 0 at the near plane to 1 at the far plane) in the world
bool unproject(const Mat &inverseViewProj, float x, float y, float z, float out[3])
{
	const float c[4] = {x, y, z, 1};
	float w[4];
	transform(inverseViewProj, c, w);
	if (fabsf(w[3]) < 1e-12f)
		return false;
	for (int i = 0; i < 3; ++i)
		out[i] = w[i] / w[3];
	return true;
}

/// where the ray through a point of the view meets the plane at height h; at most MAX_DISTANCE
/// along the ray (and not past the far plane) when it meets it later or never
bool ground(const Mat &inverseViewProj, float x, float y, float h, float out[3])
{
	float n[3], f[3];
	if (!unproject(inverseViewProj, x, y, 0, n) || !unproject(inverseViewProj, x, y, 1, f))
		return false;
	float d[3] = {f[0] - n[0], f[1] - n[1], f[2] - n[2]};
	const float length = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
	if (length < 1e-6f)
		return false;
	for (int i = 0; i < 3; ++i)
		d[i] /= length;
	float t = length < MAX_DISTANCE ? length : MAX_DISTANCE;
	if (d[2] < -1e-4f)
	{
		const float hit = (h - n[2]) / d[2];
		if (hit < t)
			t = hit > 0 ? hit : 0;
	}
	for (int i = 0; i < 3; ++i)
		out[i] = n[i] + d[i] * t;
	return true;
}

} // namespace

void render(CameraClass *camera, float (*groundHeight)(float x, float y))
{
	RA3DrawStats::frameDone();   // (CSE_RA3_DRAWSTATS=1) report the previous frames every 150 frames
	static const bool enabled = !getenv("CSE_RA3_SHADOWS") || getenv("CSE_RA3_SHADOWS")[0] != '0';
	RA3Render::setShadow(nullptr);      // (the casters do not look the map up; it is being drawn)
	if (!enabled || g_failed || !camera || !RA3Render::ready())
		return;

	// the sun: light 0 of the map's lights (the direction towards it)
	const RA3Render::Environment &env = RA3Render::environment();
	const RA3Render::Lights &lights = env.terrain.count ? env.terrain : env.objects;
	if (!lights.count)
		return;
	float sun[3] = {lights.direction[0][0], lights.direction[0][1], lights.direction[0][2]};
	const float sunLength = sqrtf(sun[0] * sun[0] + sun[1] * sun[1] + sun[2] * sun[2]);
	if (sunLength < 1e-6f)
		return;
	for (int i = 0; i < 3; ++i)
		sun[i] /= sunLength;
	if (sun[2] < 0.05f)
		return;         // at or below the horizon
	RA3DrawStats::Scope statsTotal(RA3DrawStats::SHADOW_TOTAL);

	// the ground the camera sees: the centre of the view on the ground (its height looked up
	// twice: where the ray meets the plane of the first guess), then the corners at that height
	RA3Render::View view;
	RA3TerrainRender::makeView(camera, view);
	Mat inverse;
	if (!RA3Render::invert(view.viewProj, inverse))
		return;
	float centre[3];
	float height = 0;
	for (int pass = 0; pass < 2; ++pass)
	{
		if (!ground(inverse, 0, 0, height, centre))
			return;
		if (groundHeight)
			height = groundHeight(centre[0], centre[1]);
	}
	static const float CORNERS[4][2] = {{-1, -1}, {1, -1}, {-1, 1}, {1, 1}};
	float points[5][3];
	float middle[3] = {0, 0, 0};
	for (int k = 0; k < 4; ++k)
	{
		if (!ground(inverse, CORNERS[k][0], CORNERS[k][1], height, points[k]))
			return;
		for (int i = 0; i < 3; ++i)
			middle[i] += points[k][i] / 4;
	}
	ground(inverse, 0, 0, height, points[4]);
	middle[2] = height;
	float radius = 0;
	for (const float *p : points)
	{
		const float d = sqrtf((p[0] - middle[0]) * (p[0] - middle[0]) + (p[1] - middle[1]) * (p[1] - middle[1]) +
		                      (p[2] - middle[2]) * (p[2] - middle[2]));
		radius = d > radius ? d : radius;
	}
	radius = ceilf((radius + RADIUS_STEP / 2) / RADIUS_STEP) * RADIUS_STEP;
	if (radius > MAX_RADIUS)
		radius = MAX_RADIUS;

	// the sun's camera: looking down the light at the middle of that ground, orthographic
	const float back = radius + HEADROOM;
	const float eye[3] = {middle[0] + sun[0] * back, middle[1] + sun[1] * back, middle[2] + sun[2] * back};
	const float up[3] = {0, fabsf(sun[2]) > 0.99f ? 1.0f : 0.0f, fabsf(sun[2]) > 0.99f ? 0.0f : 1.0f};
	const Mat lightView = RA3Render::lookAtRH(eye, middle, up);
	Mat lightProj = RA3Render::orthoRH(2 * radius, 2 * radius, 1, back + radius + 200);
	Mat lightViewProj = lightView * lightProj;
	// whole texels: the world's origin falls on a texel corner, so every point keeps its place in
	// the map's grid while the camera moves (the light does not turn)
	{
		const float origin[4] = {0, 0, 0, 1};
		float o[4];
		transform(lightViewProj, origin, o);
		for (int i = 0; i < 2; ++i)
		{
			const float texels = o[i] * (SIZE / 2.0f);
			const float snap = (floorf(texels + 0.5f) - texels) * (2.0f / SIZE);
			lightViewProj.m[3][i] += snap;
			lightProj.m[3][i] += snap;
		}
	}

	if (!g_map)
	{
		g_map = RA3Render::createRenderTarget(SIZE, SIZE, true);
		if (!g_map)
		{
			g_failed = true;
			fprintf(stderr, "[ra3shadows] could not make the %u x %u shadow map: no shadows\n", SIZE, SIZE);
			fflush(stderr);
			return;
		}
	}
	if (!RA3Render::beginTarget(g_map, 0xFFFFFFFFu))   // (depth 1: nothing)
		return;
	RA3Render::View light = view;
	light.viewProj = lightViewProj;
	static const bool tibRenderOld = getenv("CSE_CC3_TIBERIUM_RENDER_OLD") != nullptr && getenv("CSE_CC3_TIBERIUM_RENDER_OLD")[0] == '1';
	if (Sage::tiberiumGame() && !tibRenderOld)
	{
		light.viewMat = lightView;
		light.proj = lightProj;
		light.hasCameraMatrices = true;
	}
	for (int i = 0; i < 3; ++i)
		light.eye[i] = eye[i];
	light.x = light.y = 0;
	light.width = light.height = SIZE;
	light.minZ = 0;
	light.maxZ = 1;
	{
		RA3DrawStats::Scope statsTerrain(RA3DrawStats::SHADOW_TERRAIN);
		RA3TerrainRender::drawShadowCasters(light);
	}
	{
		RA3DrawStats::Scope statsModels(RA3DrawStats::SHADOW_MODELS);
		RA3ModelDraw::renderShadowCasters(&light);
	}
	RA3Render::endTarget();

	// clip space -> the map's texture coordinates (v down) and depth; half a texel back, so that the
	// four texels shadow() reads lie around the point
	Mat toTexture = Mat::identity();
	toTexture.m[0][0] = 0.5f;
	toTexture.m[1][1] = -0.5f;
	toTexture.m[3][0] = 0.5f - 0.5f / SIZE;
	toTexture.m[3][1] = 0.5f - 0.5f / SIZE;
	// (R10.5) a low sun (an evening's, 12 degrees): across the texels shadow() compares the ground with, its depth
	// in the map changes more than the effects' own bias (0.0015 of the depth range: ShadowMap.fxh), and the ground
	// shadows itself in dots and stripes. The ground is moved towards the light by the rest of what it changes
	// over one and a half texels.
	{
		const float range = back + radius + 200 - 1;
		const float texel = 2 * radius / SIZE;
		const float horizontal = sqrtf(sun[0] * sun[0] + sun[1] * sun[1]);
		const float needed = 1.5f * texel * horizontal / sun[2];       // world units (cot of the elevation)
		const float extra = needed - 0.0015f * range;
		if (extra > 0)
			toTexture.m[3][2] = -extra / range;
	}
	RA3Render::Shadow shadow;
	shadow.map = g_map;
	shadow.size = SIZE;
	shadow.worldToShadow = lightViewProj * toTexture;
	RA3Render::setShadow(&shadow);
	if (!g_logged)
	{
		g_logged = true;
		fprintf(stderr, "[ra3shadows] %u x %u map, sun %.2f %.2f %.2f, %.0f units around %.0f %.0f %.0f\n", SIZE, SIZE, sun[0],
		        sun[1], sun[2], radius, middle[0], middle[1], middle[2]);
		fflush(stderr);
	}
}

void off()
{
	RA3Render::setShadow(nullptr);
}

void reset()
{
	RA3Render::setShadow(nullptr);
	RA3Render::destroyTexture(g_map);
	g_map = 0;
	g_failed = false;
	g_logged = false;
}

} // namespace RA3Shadows
