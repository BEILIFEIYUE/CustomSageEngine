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

// RA3ModelPreview.cpp -- see RA3ModelPreview.h. The drawing itself is RA3Render.

#include <windows.h>

#include "W3DDevice/GameClient/RA3/RA3ModelPreview.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"

#include "Common/Debug.h"
#include "Common/GlobalData.h"
#include "Common/SageW3D.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

using namespace RA3Render;

namespace
{
bool g_failed = false;
bool g_loaded = false;
const Model *g_model = nullptr;
std::vector<const Sage::W3DAnimationData *> g_anims;

void say(const char *fmt, const char *arg)
{
	DEBUG_LOG((fmt, arg));
	fprintf(stderr, "[ra3view] ");
	fprintf(stderr, fmt, arg);
	fprintf(stderr, "\n");
	fflush(stderr);
}
} // namespace

void RA3ModelPreview::render(unsigned screenWidth, unsigned screenHeight)
{
	if (g_failed || !TheGlobalData || TheGlobalData->m_ra3View.isEmpty())
		return;
	if (!RA3Render::ready())
		return;
	if (!g_loaded)
	{
		g_loaded = true;
		g_model = RA3Render::model(TheGlobalData->m_ra3View.str());
		if (!g_model)
		{
			say("W3DContainer:%s cannot be drawn (is RA3 data loaded with -ra3game?)", TheGlobalData->m_ra3View.str());
			g_failed = true;
			return;
		}
		// animations for this skeleton (-ra3anim picks one; otherwise all of them, in turn)
		const AsciiString &only = TheGlobalData->m_ra3Anim;
		if (only.isNotEmpty())
		{
			if (const Sage::W3DAnimationData *a = RA3Render::animation(Sage::instanceHash(only.str())))
				g_anims.push_back(a);
		}
		else
			g_anims = RA3Render::animationsFor(*g_model);
		for (const Sage::W3DAnimationData *a : g_anims)
			say("animation %s", a->asset->name);
	}

	// preview window: the lower right part of the screen
	View view;
	view.width = screenWidth * 3 / 5;
	view.height = screenHeight * 3 / 5;
	view.x = screenWidth - view.width - 8;
	view.y = screenHeight - view.height - 8;
	RA3Render::clear(view.x, view.y, view.width, view.height, 0xFF283038);

	static DWORD start = RA3Render::clientMilliseconds();
	const float time = (RA3Render::clientMilliseconds() - start) / 1000.0f;
	view.time = time;
	// the model turns slowly about its centre
	Xform world;
	qaxis(0, 0, 1, time * 0.3f, world.q);
	const float centre[3] = {g_model->center[0], g_model->center[1], 0};
	float turned[3];
	qrot(world.q, centre, turned);
	for (int k = 0; k < 3; ++k)
		world.t[k] = centre[k] - turned[k];

	// animation: each one plays for at least 6 seconds (whole loops), then the next
	const Sage::W3DAnimationData *anim = nullptr;
	float frame = 0;
	if (!g_anims.empty())
	{
		static size_t current = 0;
		static float begin = 0;
		const Sage::W3DAnimationData *a = g_anims[current];
		const float length = a->frameCount / (float)(a->frameRate ? a->frameRate : 30);
		const float loops = ceilf(6.0f / (length > 0.01f ? length : 0.01f));
		if (time - begin > length * loops && g_anims.size() > 1)
		{
			current = (current + 1) % g_anims.size();
			begin = time;
			a = g_anims[current];
			say("playing %s", a->asset->name);
		}
		anim = a;
		frame = fmodf((time - begin) * (a->frameRate ? a->frameRate : 30), (float)a->frameCount);
	}
	std::vector<Xform> pivots;
	pose(*g_model, world, anim, frame, nullptr, 0, pivots);

	const float r = g_model->radius, dist = r * 2.0f;
	const float *c = g_model->center;
	const float eye[3] = {c[0] + dist * 0.75f, c[1] - dist * 0.55f, c[2] + dist * 0.45f};
	const float up[3] = {0, 0, 1};
	view.viewProj = lookAtRH(eye, c, up) * perspectiveRH(0.8f, (float)view.width / (float)view.height, r * 0.05f, dist * 4);
	for (int k = 0; k < 3; ++k)
		view.eye[k] = eye[k];

	unsigned rgb = 0x2060FF;
	if (TheGlobalData->m_ra3Color.isNotEmpty())
		rgb = (unsigned)strtoul(TheGlobalData->m_ra3Color.str(), nullptr, 16);
	draw(*g_model, pivots, view, rgb, false);
}

void RA3ModelPreview::shutdown()
{
	RA3Render::shutdown();
	g_model = nullptr;
	g_anims.clear();
	g_loaded = false;
}
