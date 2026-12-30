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

// ---------------------------------------------------------------------------
// RA3Particles.cpp -- Thin facade delegating FXParticleSystemTemplate &
// polymorphic particle submodules to standalone RA3FXParticleSystem* classes
// and FXList / 15 FXNugget classes to standalone SageFXListStore.
// ---------------------------------------------------------------------------

#include <windows.h>

#include "W3DDevice/GameClient/RA3/RA3Particles.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystem.h"
#include "W3DDevice/GameClient/RA3/ParticleSystem/RA3FXParticleSystemTemplate.h"
#include "W3DDevice/GameClient/RA3/RA3Render.h"
#include "GameClient/RA3FXList/SageFXList.h"

#include <unordered_set>

namespace RA3Particles
{

namespace
{

void onParticleEventFX(uint32_t fxListId, const RA3Render::Xform &where, int houseRGB)
{
	HouseColorScope hc(houseRGB);
	SageFXListStore::playFXListAtXform(fxListId, where, 1);
}

void drawPostSceneFXVisuals(const RA3Render::View &view, double clockSec)
{
	if (TheSageFXListStore)
		TheSageFXListStore->renderClientVisuals(view, clockSec);
}

void forgetTemplates(const std::unordered_set<const Sage::Asset *> &)
{
	RA3FXParticleSystemManager::instance().forgetTemplates();
}
const bool s_forgets = (RA3Render::whenMapAssetsGo(&forgetTemplates), true);

} // namespace

const Template *findTemplate(uint32_t instanceId)
{
	return static_cast<const Template *>(RA3FXParticleSystemManager::instance().findTemplate(instanceId));
}

const Template *findTemplate(const char *name)
{
	return static_cast<const Template *>(RA3FXParticleSystemManager::instance().findTemplate(name));
}

const char *templateName(const Template *t)
{
	return t ? t->name.c_str() : "-";
}

void setHouseColor(int rgb)
{
	RA3FXParticleSystemManager::instance().setHouseColor(rgb);
}

HouseColorScope::HouseColorScope(int rgb)
	: before(RA3FXParticleSystemManager::instance().getHouseColor())
{
	RA3FXParticleSystemManager::instance().setHouseColor(rgb);
}

HouseColorScope::~HouseColorScope()
{
	RA3FXParticleSystemManager::instance().setHouseColor(before);
}

SystemId create(const Template *t, const RA3Render::Xform &where, float delayFrames, float lifeFrames)
{
	return RA3FXParticleSystemManager::instance().createSystem(t, where, delayFrames, lifeFrames);
}

void move(SystemId id, const RA3Render::Xform &where)
{
	RA3FXParticleSystemManager::instance().moveSystem(id, where);
}

void aim(SystemId id, const float target[3])
{
	RA3FXParticleSystemManager::instance().setSystemTarget(id, target);
}

void stop(SystemId id)
{
	RA3FXParticleSystemManager::instance().stopSystem(id);
}

void pause(SystemId id, bool paused)
{
	RA3FXParticleSystemManager::instance().pauseSystem(id, paused);
}

void scale(SystemId id, const float velocity[3], float count)
{
	RA3FXParticleSystemManager::instance().scaleSystem(id, velocity, count);
}

bool alive(SystemId id)
{
	return RA3FXParticleSystemManager::instance().isAlive(id);
}

void playFXList(uint32_t fxListId, const RA3Render::Xform &where, int depth, const float *target,
                const Object *primary, const Object *secondaryObj)
{
	SageFXListStore::playFXListAtXform(fxListId, where, depth, target, primary, secondaryObj);
}

void render(CameraClass *camera)
{
	const bool hasExtra = TheSageFXListStore != nullptr && TheSageFXListStore->hasClientVisuals();
	RA3FXParticleSystemManager::instance().stepAndRender(camera, &onParticleEventFX, &drawPostSceneFXVisuals, hasExtra);
}

void renderReflection(const RA3Render::View &mirrored, const RA3Render::Mat &viewMat, const RA3Render::Mat &proj)
{
	RA3FXParticleSystemManager::instance().renderReflection(mirrored, viewMat, proj);
}

void drawDisplacement(const RA3Render::Mat &toTarget, float texel)
{
	RA3FXParticleSystemManager::instance().drawDisplacement(toTarget, texel);
}

void reset()
{
	if (TheSageFXListStore)
		TheSageFXListStore->resetClientVisuals();
	RA3FXParticleSystemManager::instance().reset();
}

} // namespace RA3Particles
