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

// RA3WanderAIUpdate.cpp -- Red Alert 3 1.12 (0x7E1340, 0x7DCE20) / CC3 1.9 (0x670969, 0x66CA84)
// WanderAIUpdate.

#include "PreRTS.h"

#include "Common/INI.h"
#include "Common/ObjectStatusTypes.h"
#include "Common/RandomValue.h"
#include "Common/Xfer.h"
#include "GameClient/Drawable.h"
#include "GameLogic/Module/RA3WanderAIUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/ObjectIter.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/TerrainLogic.h"
#include "GameLogic/Weapon.h"

//-------------------------------------------------------------------------------------------------
void RA3WanderAIUpdateModuleData::buildFieldParse(MultiIniFieldParse &p)
{
	RA3AIUpdateModuleData::buildFieldParse(p);
	static const FieldParse dataFieldParse[] =
	{
		{ "EntryCondition", ModelConditionFlags::parseFromINI, nullptr, offsetof(RA3WanderAIUpdateModuleData, m_entryCondition) },
		{ "WanderDistance", INI::parseInt, nullptr, offsetof(RA3WanderAIUpdateModuleData, m_wanderDistance) },
		{ "AttackAll", INI::parseBool, nullptr, offsetof(RA3WanderAIUpdateModuleData, m_attackAll) },
		{ "Selectable", INI::parseBool, nullptr, offsetof(RA3WanderAIUpdateModuleData, m_selectable) },
		{ nullptr, nullptr, nullptr, 0 }
	};
	p.add(dataFieldParse);
}

//-------------------------------------------------------------------------------------------------
RA3WanderAIUpdate::RA3WanderAIUpdate(Thing *thing, const ModuleData *moduleData)
	: RA3AIUpdateInterface(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
RA3WanderAIUpdate::~RA3WanderAIUpdate()
{
}

//-------------------------------------------------------------------------------------------------
// CC3 1.9 0x66CA84 / RA3 1.12 0x7DCE20: idle wandering + indiscriminate AttackAll acquisition.
UpdateSleepTime RA3WanderAIUpdate::update()
{
	RA3AIUpdateInterface::update();

	const RA3WanderAIUpdateModuleData *d = getRA3WanderAIUpdateModuleData();
	Object *obj = getObject();
	if (obj == nullptr || obj->isEffectivelyDead())
		return UPDATE_SLEEP_NONE;

	if (d->m_entryCondition.any() &&
		(obj->getDrawable() == nullptr || !obj->getDrawable()->getModelConditionFlags().anyIntersectionWith(d->m_entryCondition)))
		return UPDATE_SLEEP_NONE;

	if (!isIdle())
		return UPDATE_SLEEP_NONE;

	if (!d->m_selectable && !obj->testStatus(OBJECT_STATUS_UNSELECTABLE))
		obj->setStatus(MAKE_OBJECT_STATUS_MASK(OBJECT_STATUS_UNSELECTABLE));

	if (d->m_attackAll && ThePartitionManager != nullptr)
	{
		const Real scanRange = obj->getVisionRange();
		if (scanRange > 0.0f)
		{
			SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(
				obj->getPosition(), scanRange, FROM_CENTER_2D, nullptr, ITER_SORTED_NEAR_TO_FAR);
			MemoryPoolObjectHolder hold(iter);
			for (Object *other = iter ? iter->first() : nullptr; other != nullptr; other = iter->next())
			{
				if (other == obj || other->isEffectivelyDead() || other->isKindOf(KINDOF_PROJECTILE))
					continue;
				if (obj->getAbleToAttackSpecificObject(ATTACK_NEW_TARGET_FORCED, other, CMD_FROM_AI))
				{
					aiAttackObject(other, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
					return UPDATE_SLEEP_NONE;
				}
			}
		}
	}

	if (d->m_wanderDistance > 0)
	{
		Coord3D dest = *obj->getPosition();
		dest.x += (Real)GameLogicRandomValue(-d->m_wanderDistance, d->m_wanderDistance);
		dest.y += (Real)GameLogicRandomValue(-d->m_wanderDistance, d->m_wanderDistance);
		if (TheTerrainLogic != nullptr)
			dest.z = TheTerrainLogic->getGroundHeight(dest.x, dest.y);
		aiMoveToPosition(&dest, CMD_FROM_AI);
	}

	return UPDATE_SLEEP_NONE;
}

//-------------------------------------------------------------------------------------------------
void RA3WanderAIUpdate::crc(Xfer *xfer)
{
	RA3AIUpdateInterface::crc(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3WanderAIUpdate::xfer(Xfer *xfer)
{
	XferVersion currentVersion = 1;
	XferVersion version = currentVersion;
	xfer->xferVersion(&version, currentVersion);
	RA3AIUpdateInterface::xfer(xfer);
}

//-------------------------------------------------------------------------------------------------
void RA3WanderAIUpdate::loadPostProcess()
{
	RA3AIUpdateInterface::loadPostProcess();
}
