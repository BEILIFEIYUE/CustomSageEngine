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


// RA3SlavesAttackNugget.cpp -- see RA3SlavesAttackNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3SlavesAttackNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/AIUpdate.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Module/RA3SlaveWatcher.h"
#include "GameLogic/Module/RA3SpawnBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Orders.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

void RA3SlavesAttackNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	if (!source || source->isEffectivelyDead())
		return;
	Object *victim = hit.primaryVictimID ? TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr;
	if (victim && m_specialObjectFilter.isSet() && !m_specialObjectFilter.matches(victim, source))
		return;
	if (!victim && !hit.impactPos)
		return;
	std::vector<ObjectID> slaveIds;
	RA3SpawnBehavior::slavesOf(source, slaveIds);
	if (const RA3SlaveWatcher *watcher = RA3SlaveWatcher::of(source))
		for (ObjectID sid : watcher->slaves())
			if (std::find(slaveIds.begin(), slaveIds.end(), sid) == slaveIds.end())
				slaveIds.push_back(sid);
	for (ObjectID sid : slaveIds)
	{
		Object *slave = TheGameLogic->findObjectByID(sid);
		if (!slave || slave->isEffectivelyDead())
			continue;
		if (RA3AttachUpdate *att = RA3AttachUpdate::of(slave))
			if (att->getParentID() != INVALID_ID && (!victim || att->getParentID() != victim->getID()))
				att->forceDetach();
		AIUpdateInterface *slaveAI = slave->getAI();
		if (!slaveAI)
			continue;
		if (victim && !victim->isEffectivelyDead())
		{
			if (slaveAI->getGoalObject() != victim || slaveAI->isIdle())
				RA3Orders::aiAttackObject(slaveAI, RA3Orders::ORIGIN_SLAVE, victim, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
		else if (hit.impactPos)
		{
			RA3Orders::aiAttackMoveToPosition(slaveAI, RA3Orders::ORIGIN_SLAVE, hit.impactPos, NO_MAX_SHOTS_LIMIT, CMD_FROM_AI);
		}
	}
}
