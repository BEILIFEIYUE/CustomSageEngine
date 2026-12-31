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


// RA3ActivateStreamNugget.cpp -- see RA3ActivateStreamNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3ActivateStreamNugget.h"

#include "Common/DrawModule.h"
#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameClient/Drawable.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3SlaveWatcher.h"
#include "GameLogic/Module/RA3SpawnBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

void RA3ActivateStreamNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_streamId = spec.beamId;
	m_lifetime = SageBinaryBinder::msToFramesDuration(spec.durationMs);
}

void RA3ActivateStreamNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	if (!source)
		return;
	Object *victim = hit.primaryVictimID ? TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr;
	if (victim && m_specialObjectFilter.isSet() && !m_specialObjectFilter.matches(victim, source))
		return;
	Coord3D target;
	if (victim)
		victim->getGeometryInfo().getCenterPosition(*victim->getPosition(), target);
	else if (hit.impactPos)
		target = *hit.impactPos;
	else
		return;
	ObjectID streamVictimID = victim ? victim->getID() : INVALID_ID;
	const Bool rauStreamSlave = !(CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD") && CSE_LOGIC_ENV("CSE_RAU_COMPAT_OLD")[0] == '1') &&
		!(CSE_LOGIC_ENV("CSE_RAU_STREAM_SLAVE_OLD") && CSE_LOGIC_ENV("CSE_RAU_STREAM_SLAVE_OLD")[0] == '1');
	if (rauStreamSlave)
	{
		// RAU 1.0 E2 StreamStateModule::activate (0x00763B00): when owner's SlaveWatcherBehavior has
		// WatchingSpawnedSlave, the stream endpoint tracks the watched spawned slave (DesolatorSprayDamageTrail).
		if (const RA3SlaveWatcher *watcher = RA3SlaveWatcher::of(source))
		{
			if (watcher->isWatchingSpawnedSlave())
			{
				Object *watched = nullptr;
				for (ObjectID sid : watcher->slaves())
				{
					Object *s = TheGameLogic->findObjectByID(sid);
					if (s && !s->isEffectivelyDead())
					{
						watched = s;
						break;
					}
				}
				if (!watched)
				{
					std::vector<ObjectID> spawned;
					RA3SpawnBehavior::slavesOf(source, spawned);
					for (ObjectID sid : spawned)
					{
						Object *s = TheGameLogic->findObjectByID(sid);
						if (s && !s->isEffectivelyDead())
						{
							watched = s;
							break;
						}
					}
				}
				if (watched)
				{
					streamVictimID = watched->getID();
					watched->getGeometryInfo().getCenterPosition(*watched->getPosition(), target);
				}
			}
		}
	}
	Drawable *draw = source->getDrawable();
	if (!draw)
		return;
	WeaponSlotType wslot = PRIMARY_WEAPON;
	for (Int i = 0; i < WEAPONSLOT_COUNT; ++i)
	{
		const Weapon *w = source->getWeaponInWeaponSlot((WeaponSlotType)i);
		if (w && RA3WeaponTemplate::cast(w->getTemplate()) == hit.weapon)
		{
			wslot = (WeaponSlotType)i;
			break;
		}
	}
	for (DrawModule **dm = draw->getDrawModules(); *dm; ++dm)
		if (LaserBeamDrawInterface *li = (*dm)->getLaserBeamDrawInterface())
			li->activateLaser(m_streamId, wslot, streamVictimID, target, m_lifetime, 0.0f);
}
