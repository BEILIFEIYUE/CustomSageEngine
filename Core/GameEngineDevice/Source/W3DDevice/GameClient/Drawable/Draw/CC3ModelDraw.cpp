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

// CC3ModelDraw.cpp -- Command & Conquer 3 1.9 W3DModelDraw adaptation (0x005CAE2E, 0x0078F535)

#include <windows.h>
#include <cstdlib>

#include "W3DDevice/GameClient/Module/CC3ModelDraw.h"

#include "Common/SageAssetManager.h"
#include "Common/SageGame.h"
#include "Common/SageTokenized.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/PhysicsUpdate.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Mover.h"

CC3ModelDraw::CC3ModelDraw(Thing *thing, const ModuleData *moduleData)
	: RA3ModelDraw(thing, moduleData)
{
}

CC3ModelDraw::~CC3ModelDraw()
{
}

// CC3 1.9 IDA 0x005CAE2E -> 0x005CAE60 (E1 + E2): Object::getCurrentSpeed() reads m_ai->m_curLocomotor's speed
// (RA3Mover::getLoco().speed, in world units per logic frame).
Real CC3ModelDraw::cc3ObjectSpeedPerFrame(const Object *obj, const Drawable *draw)
{
	const PhysicsBehavior *phys = obj ? obj->getPhysics() : nullptr;
	const Real physSpd = phys ? phys->getVelocityMagnitude() : 0.0f;
	if (!obj)
		return physSpd;
	const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(obj);
	const RA3Mover *mv = ra3Ai ? ra3Ai->getRA3Mover() : nullptr;
	if (!mv)
		return physSpd;
	if (draw && !draw->getModelConditionFlags().test(MODELCONDITION_MOVING))
	{
		const UnsignedInt now = TheGameLogic ? TheGameLogic->getFrame() : 0u;
		if (!mv->takePose(now, nullptr, nullptr, nullptr) && !mv->steppedBefore(now))
			return physSpd;
	}
	return mv->getLoco().speed > physSpd ? mv->getLoco().speed : physSpd;
}

Bool CC3ModelDraw::cc3ObjectMovingBackwards(const Object *obj)
{
	const AIUpdateInterface *ai = obj ? obj->getAI() : nullptr;
	if (ai && ai->isCurLocomotorMovingBackwards())
		return TRUE;
	if (obj)
		if (const RA3AIUpdateInterface *ra3Ai = RA3AIUpdateInterface::of(obj))
			if (const RA3Mover *mv = ra3Ai->getRA3Mover())
				if ((mv->getLoco().flags & RA3_LOCO_BACKWARDS) != 0 || mv->getLoco().reverse)
					return TRUE;
	return FALSE;
}

// CC3 1.9 IDA 0x0078F535 (E1 + E2): Object::getCurrentSpeed() / maxSpeed > 0.75 while high-speed turning
Bool CC3ModelDraw::cc3LeavesCorneringTrackMarks(const Drawable *draw, const Object *obj, Real maxSpeed)
{
	if (!draw || !obj || maxSpeed <= 0.0f)
		return FALSE;
	const ModelConditionFlags &now = draw->getModelConditionFlags();
	return (now.test(MODELCONDITION_TURN_LEFT_HIGH_SPEED) || now.test(MODELCONDITION_TURN_RIGHT_HIGH_SPEED)) &&
	       cc3ObjectSpeedPerFrame(obj, draw) / maxSpeed > 0.75f;
}

Sage::TokenObject CC3ModelDraw::findDrawModuleToken(const RA3ModelDrawModuleData *md)
{
	if (!md || md->m_gameObject.isEmpty() || md->m_drawModule < 0)
		return Sage::TokenObject();
	const char *s = md->m_gameObject.str();
	const char *colon = strchr(s, ':');
	const char *tag = colon ? colon + 1 : s;
	const uint32_t goId = tag[0] == '#' ? (uint32_t)strtoul(tag + 1, nullptr, 16) : Sage::instanceHash(tag);
	if (!goId)
		return Sage::TokenObject();
	SageAssetManager *mgr = SageAssetManager::active();
	const Sage::Asset *go = mgr ? mgr->find(Sage::hash("GameObject"), goId) : nullptr;
	if (!go && TheSageAssetManager && TheSageAssetManager != mgr)
		go = TheSageAssetManager->find(Sage::hash("GameObject"), goId);
	if (!go)
		go = SageAssetManager::findAny(Sage::hash("GameObject"), goId);
	if (!go || !go->data)
		return Sage::TokenObject();
	const std::vector<Sage::TokenObject> draws = Sage::TokenObject::root(*go).list("Draws");
	if (md->m_drawModule >= 0 && md->m_drawModule < (Int)draws.size())
		return draws[md->m_drawModule];
	return Sage::TokenObject();
}

const Sage::Asset *CC3ModelDraw::findReferencedAsset(const Sage::TokenObject &tok, const char *field, const char *typeName)
{
	if (!tok.valid())
		return nullptr;
	if (const Sage::Asset *a = tok.getRef(field))
		return a;
	const uint32_t h = tok.getId(field);
	if (!h)
		return nullptr;
	if (TheSageAssetManager)
		if (const Sage::Asset *a = TheSageAssetManager->find(Sage::hash(typeName), h))
			return a;
	return SageAssetManager::findAny(Sage::hash(typeName), h);
}

Real CC3ModelDraw::queryObjectSpeedPerFrame(const Object *obj, const Drawable *draw) const
{
	return cc3ObjectSpeedPerFrame(obj, draw);
}

Bool CC3ModelDraw::queryObjectMovingBackwards(const Object *obj) const
{
	return cc3ObjectMovingBackwards(obj);
}

Bool CC3ModelDraw::leavesCorneringTrackMarks(const Drawable *draw, const Object *obj, Real maxSpeed) const
{
	return cc3LeavesCorneringTrackMarks(draw, obj, maxSpeed);
}
