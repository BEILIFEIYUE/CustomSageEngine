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

// RA3ModelDraw.cpp -- see RA3ModelDraw.h.

#include <windows.h>
#include <stdlib.h>

#include "Common/GameCommon.h"
#include "Common/Geometry.h"
#include "Common/GlobalData.h"
#include "Common/SageAssetManager.h"
#include "Common/ModelState.h"
#include "Common/SageAssetStream.h"
#include "Common/SageW3D.h"
#include "Common/Thing.h"
#include "Common/ThingTemplate.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Object.h"
#include "GameLogic/Module/AIUpdate.h"
#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "W3DDevice/GameClient/RA3/RA3Terrain.h"
#include "WW3D2/camera.h"
#include "WW3D2/ww3d.h"
#include "WWMath/matrix4.h"

#include <cmath>
#include <cstdio>

namespace
{
RA3ModelDraw *s_first = nullptr;
UnsignedInt s_frame = 1;            // render frame being collected by doDrawModule

// The pose computed in a frame's opaque pass, reused by its blended pass (posing
// advances the animation clock, so it happens once per frame).
struct PoseCache
{
	UnsignedInt frame = 0;
	std::vector<RA3Render::Xform> pivots;
	unsigned rgb = 0;
	bool flashes = false;
};

uint32_t idOf(const AsciiString &s)
{
	if (s.isEmpty())
		return 0;
	if (s.str()[0] == '#')
		return (uint32_t)strtoul(s.str() + 1, nullptr, 16);
	return Sage::instanceHash(s.str());
}
} // namespace

//-------------------------------------------------------------------------------------------------
void RA3ModelDrawModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	ModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "Model",           INI::parseAsciiString, nullptr, offsetof( RA3ModelDrawModuleData, m_model ) },
		{ "TurretBone",      INI::parseAsciiString, nullptr, offsetof( RA3ModelDrawModuleData, m_turretBone ) },
		{ "TurretPitchBone", INI::parseAsciiString, nullptr, offsetof( RA3ModelDrawModuleData, m_turretPitchBone ) },
		{ "MoveAnimation",   INI::parseAsciiString, nullptr, offsetof( RA3ModelDrawModuleData, m_moveAnimation ) },
		{ "IdleAnimation",   INI::parseAsciiString, nullptr, offsetof( RA3ModelDrawModuleData, m_idleAnimation ) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3ModelDraw::RA3ModelDraw( Thing *thing, const ModuleData *moduleData ) : DrawModule( thing, moduleData )
{
	m_transform.Make_Identity();
	m_visibleFrame = 0;
	m_obscured = FALSE;
	m_resolved = FALSE;
	m_model = nullptr;
	m_moveAnim = nullptr;
	m_idleAnim = nullptr;
	m_turretPivot = -1;
	m_pitchPivot = -1;
	m_animTime = 0;
	m_currentAnim = nullptr;
	m_lastRenderTime = 0;
	m_pose = nullptr;
	m_prevDraw = nullptr;
	m_nextDraw = s_first;
	if (s_first)
		s_first->m_prevDraw = this;
	s_first = this;
}

//-------------------------------------------------------------------------------------------------
RA3ModelDraw::~RA3ModelDraw()
{
	delete static_cast<PoseCache *>(m_pose);
	m_pose = nullptr;
	if (m_prevDraw)
		m_prevDraw->m_nextDraw = m_nextDraw;
	else if (s_first == this)
		s_first = m_nextDraw;
	if (m_nextDraw)
		m_nextDraw->m_prevDraw = m_prevDraw;
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::doDrawModule(const Matrix3D *transformMtx)
{
	m_transform = *transformMtx;
	m_visibleFrame = s_frame;
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::render(const void *viewPtr, RenderPass pass)
{
	using namespace RA3Render;
	const RA3Render::View &view = *static_cast<const RA3Render::View *>(viewPtr);
	if (!m_pose)
		m_pose = new PoseCache;
	PoseCache &cache = *static_cast<PoseCache *>(m_pose);
	const RA3ModelDrawModuleData *d = getRA3ModelDrawModuleData();
	if (!m_resolved)
	{
		m_resolved = TRUE;
		const Model *m = RA3Render::model(idOf(d->m_model));
		m_model = m;
		if (m)
		{
			m_turretPivot = m->pivotIndex(d->m_turretBone.str());
			m_pitchPivot = m->pivotIndex(d->m_turretPitchBone.str());
			if (d->m_turretBone.isNotEmpty() && m_turretPivot < 0)
				fprintf(stderr, "[ra3draw] %s: no pivot %s\n", m->container->name, d->m_turretBone.str());
			if (d->m_turretPitchBone.isNotEmpty() && m_pitchPivot < 0)
				fprintf(stderr, "[ra3draw] %s: no pivot %s\n", m->container->name, d->m_turretPitchBone.str());
		}
		if (d->m_moveAnimation.isNotEmpty())
			m_moveAnim = RA3Render::animation(idOf(d->m_moveAnimation));
		if (d->m_idleAnimation.isNotEmpty())
			m_idleAnim = RA3Render::animation(idOf(d->m_idleAnimation));
	}
	const Model *model = static_cast<const Model *>(m_model);
	if (!model)
		return;
	const RA3Render::Pass parts = pass == RENDER_OPAQUE ? RA3Render::OPAQUE_PARTS : RA3Render::BLENDED_PARTS;
	if (cache.frame == s_frame)
	{
		RA3Render::draw(*model, cache.pivots, view, cache.rgb, cache.flashes, parts);
		return;
	}

	// object transform -> rotation + translation (scale is ignored)
	const Matrix3D &t = m_transform;
	float rows[3][3];
	for (int i = 0; i < 3; ++i)
	{
		float len = 0;
		for (int k = 0; k < 3; ++k)
		{
			rows[i][k] = t[k][i];
			len += rows[i][k] * rows[i][k];
		}
		len = len > 0 ? 1.0f / sqrtf(len) : 1.0f;
		for (int k = 0; k < 3; ++k)
			rows[i][k] *= len;
	}
	Xform world;
	quatFromRows(rows, world.q);
	world.t[0] = t[0][3];
	world.t[1] = t[1][3];
	world.t[2] = t[2][3];

	const Drawable *draw = getDrawable();
	const Object *obj = draw ? draw->getObject() : nullptr;
	const ModelConditionFlags &cond = draw->getModelConditionFlags();

	// animation
	const UnsignedInt now = GetTickCount();
	const Real dt = m_lastRenderTime ? (now - m_lastRenderTime) / 1000.0f : 0.0f;
	m_lastRenderTime = now;
	const Sage::W3DAnimationData *anim = static_cast<const Sage::W3DAnimationData *>(
		cond.test(MODELCONDITION_MOVING) && m_moveAnim ? m_moveAnim : m_idleAnim);
	if (anim != m_currentAnim)
	{
		m_currentAnim = anim;
		m_animTime = 0;
	}
	m_animTime += dt < 0.25f ? dt : 0.25f;
	float frame = 0;
	if (anim && anim->frameCount)
		frame = fmodf(m_animTime * (anim->frameRate ? anim->frameRate : 30), (float)anim->frameCount);

	// turret
	BoneControl controls[2];
	unsigned controlCount = 0;
	if (obj && obj->getAI() && (m_turretPivot >= 0 || m_pitchPivot >= 0))
	{
		Real angle = 0, pitch = 0;
		if (obj->getAI()->getTurretRotAndPitch(TURRET_MAIN, &angle, &pitch))
		{
			if (m_turretPivot >= 0)
			{
				controls[controlCount].pivot = m_turretPivot;
				qaxis(0, 0, 1, angle, controls[controlCount].q);
				++controlCount;
			}
			if (m_pitchPivot >= 0)
			{
				controls[controlCount].pivot = m_pitchPivot;
				qaxis(0, 1, 0, -pitch, controls[controlCount].q);
				++controlCount;
			}
		}
	}

	pose(*model, world, anim, frame, controls, controlCount, cache.pivots);
	cache.frame = s_frame;
	cache.rgb = obj ? ((unsigned)obj->getIndicatorColor() & 0xFFFFFF) : 0x2060FF;
	const Bool firing = cond.test(MODELCONDITION_FIRING_A) || cond.test(MODELCONDITION_FIRING_B) ||
	                    cond.test(MODELCONDITION_FIRING_C);
	// GGC_RA3_FLASHES=0 hides the muzzle flash meshes (to check what is drawn while firing)
	static const bool flashes = !getenv("GGC_RA3_FLASHES") || getenv("GGC_RA3_FLASHES")[0] != '0';
	cache.flashes = flashes && firing != FALSE;
	RA3Render::draw(*model, cache.pivots, view, cache.rgb, cache.flashes, parts);
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::endFrame()
{
	++s_frame;
}

//-------------------------------------------------------------------------------------------------
/** The map's lights and environment textures for the models' shaders (RA3Render::Environment).
	* Red Alert 3 mode only: the lights are the map's object lights (GlobalLighting, linear colours as
	* Red Alert 3's shaders take them); with Zero Hour's lights the effects keep their own defaults. */
static void updateEnvironment()
{
	RA3Render::Environment env = RA3Render::environment();
	const RA3Terrain::MapEnvironment &me = RA3Terrain::mapEnvironment();
	static std::string s_textures = "?";
	const std::string textures = me.valid ? me.macroTexture + "|" + me.cloudTexture + "|" + me.environmentMap : std::string();
	if (textures != s_textures)
	{
		s_textures = textures;
		auto find = [](const std::string &name) -> const Sage::Asset *
		{
			return name.empty() || !TheSageAssetManager ? nullptr : TheSageAssetManager->find("Texture", name.c_str());
		};
		env.macroTexture = find(me.macroTexture);
		env.cloudTexture = find(me.cloudTexture);
		env.environmentMap = find(me.environmentMap);
		fprintf(stderr, "[ra3draw] environment: macro %s %s, cloud %s %s, cube %s %s\n", me.macroTexture.c_str(),
		        env.macroTexture ? "found" : "-", me.cloudTexture.c_str(), env.cloudTexture ? "found" : "-",
		        me.environmentMap.c_str(), env.environmentMap ? "found" : "-");
		fflush(stderr);
	}
	env.objects.count = env.terrain.count = 0;
	if (TheGlobalData && TheGlobalData->m_ra3Only && TheGlobalData->m_timeOfDay >= TIME_OF_DAY_FIRST &&
	    TheGlobalData->m_timeOfDay < TIME_OF_DAY_COUNT)
	{
		// the map's lights (GlobalLighting): gamma colours, made linear the way the engine does
		// (Common.fxh's default lights are pow(colour, 2.2) too); the map gives the direction the
		// light travels, the shaders want the direction towards it
		auto lights = [](const GlobalData::TerrainLighting *l, RA3Render::Lights &out)
		{
			auto linear = [](Real c) { return c > 0 ? powf(c, 2.2f) : 0.0f; };
			out.ambient[0] = linear(l[0].ambient.red);
			out.ambient[1] = linear(l[0].ambient.green);
			out.ambient[2] = linear(l[0].ambient.blue);
			for (int i = 0; i < 3 && i < MAX_GLOBAL_LIGHTS; ++i)
			{
				out.color[i][0] = linear(l[i].diffuse.red);
				out.color[i][1] = linear(l[i].diffuse.green);
				out.color[i][2] = linear(l[i].diffuse.blue);
				const Real x = -l[i].lightPos.x, y = -l[i].lightPos.y, z = -l[i].lightPos.z;
				const Real len = sqrtf(x * x + y * y + z * z);
				out.direction[i][0] = len > 0 ? x / len : 0;
				out.direction[i][1] = len > 0 ? y / len : 0;
				out.direction[i][2] = len > 0 ? z / len : 1;
			}
			out.count = 3;
		};
		lights(TheGlobalData->m_terrainObjectsLighting[TheGlobalData->m_timeOfDay], env.objects);
		lights(TheGlobalData->m_terrainLighting[TheGlobalData->m_timeOfDay], env.terrain);
	}
	RA3Render::setEnvironment(env);
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::renderPass(CameraClass *camera, RenderPass pass)
{
	const UnsignedInt frame = s_frame;
	if (!camera || !s_first || !RA3Render::ready())
		return;
	updateEnvironment();
	RA3Render::View view;
	Matrix3D v;
	camera->Get_View_Matrix(&v);
	Matrix4x4 p;
	camera->Get_Gfx_Projection_Matrix(&p);
	const Matrix4x4 vp = p * Matrix4x4(v);     // column vectors: clip = P * V * world
	for (int i = 0; i < 4; ++i)
		for (int j = 0; j < 4; ++j)
			view.viewProj.m[i][j] = vp[j][i];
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
	view.time = GetTickCount() / 1000.0f;
	static int logged = 0;
	for (RA3ModelDraw *d = s_first; d; d = d->m_nextDraw)
		if (d->m_visibleFrame == frame && !d->m_obscured)
		{
			if (logged < 3)
			{
				++logged;
				fprintf(stderr, "[ra3draw] drawing %s (viewport %u %u %u %u)\n", d->getDrawable()->getTemplate()->getName().str(),
				        view.x, view.y, view.width, view.height);
				fflush(stderr);
			}
			d->render(&view, pass);
		}
}

//-------------------------------------------------------------------------------------------------
Drawable *RA3ModelDraw::pick(const Vector3 &start, const Vector3 &end, Real *fraction)
{
	Drawable *best = nullptr;
	Real bestT = 2;
	const Vector3 dir = end - start;
	const Real dd = dir * dir;
	if (dd <= 0)
		return nullptr;
	for (RA3ModelDraw *d = s_first; d; d = d->m_nextDraw)
	{
		if (d->m_visibleFrame + 2 < s_frame || d->m_obscured)
			continue;
		Drawable *draw = d->getDrawable();
		const Object *obj = draw ? draw->getObject() : nullptr;
		if (!draw || !obj || draw->isDrawableEffectivelyHidden())
			continue;
		const GeometryInfo &g = obj->getGeometryInfo();
		const Coord3D *pos = obj->getPosition();
		const Real height = g.getMaxHeightAbovePosition();
		const Vector3 c(pos->x, pos->y, pos->z + height / 2);
		Real r = g.getBoundingSphereRadius();
		if (r < 1)
			r = 1;
		// |start + t dir - c| = r
		const Vector3 oc = start - c;
		const Real b = oc * dir, cc = oc * oc - r * r;
		const Real disc = b * b - dd * cc;
		if (disc < 0)
			continue;
		const Real t = (-b - sqrtf(disc)) / dd;
		if (t < 0 || t > 1 || t >= bestT)
			continue;
		bestT = t;
		best = draw;
	}
	if (best && fraction)
		*fraction = bestT;
	return best;
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::crc( Xfer *xfer )
{
	DrawModule::crc( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::xfer( Xfer *xfer )
{
	const XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion( &version, currentVersion );
	DrawModule::xfer( xfer );
}

//-------------------------------------------------------------------------------------------------
void RA3ModelDraw::loadPostProcess()
{
	DrawModule::loadPostProcess();
}
