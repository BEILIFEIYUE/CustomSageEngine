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


// RA3AttachNugget.cpp -- see RA3AttachNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"
#include "GameLogic/RA3Weapon/RA3AttachNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

void RA3AttachNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	if (spec.radius > 0.0f)
		m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
	if (!spec.attachModuleId.empty())
		m_attachModuleId.set(spec.attachModuleId.c_str());
}

/// 75AD30 (E1): the shooter's first AttachUpdate takes that object, whatever AttachModuleId says
void RA3AttachNugget::strikeObject(const RA3WeaponHitContext &hit, Object *victim) const
{
	if (RA3AttachUpdate *attach = RA3AttachUpdate::of(TheGameLogic->findObjectByID(hit.sourceID)))
		attach->attachTo(victim);
}

void RA3AttachNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	RA3AttachUpdate *attach = RA3AttachUpdate::ofId(source, m_attachModuleId);
	// GGC_RA3_ATTACH=1: every Attach effect in the log
	static const bool log = getenv("GGC_RA3_ATTACH") && getenv("GGC_RA3_ATTACH")[0] == '1';
	if (log)
		fprintf(stderr, "[ra3attach] frame %u source %u (%s) victim %u: %s\n", TheGameLogic->getFrame(), (unsigned)hit.sourceID,
			source ? source->getTemplate()->getName().str() : "-", (unsigned)hit.primaryVictimID, attach ? "has AttachUpdate" : "no AttachUpdate");
	if (!attach)
		return;
	// (R5.10) fired at a place (the flak trooper's magnetic bomb: its FireWeaponUpdate's weapon, where it lies):
	// onto the nearest the filter takes within the Radius
	if (hit.primaryVictimID == INVALID_ID && m_radius > 0.0f && hit.impactPos)
	{
		SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(hit.impactPos, m_radius, FROM_BOUNDINGSPHERE_3D, nullptr, ITER_SORTED_NEAR_TO_FAR);
		MemoryPoolObjectHolder hold(iter);
		for (Object *o = iter->first(); o; o = iter->next())
		{
			if (o == source || o->isEffectivelyDead() || !m_specialObjectFilter.matches(o, source))
				continue;
			const Bool ok = attach->attachTo(o);
			if (log)
				fprintf(stderr, "[ra3attach]   onto %s (within %.0f): %s\n", o->getTemplate()->getName().str(), m_radius, ok ? "attached" : "refused");
			if (ok)
				break;
		}
		return;
	}
	forEachVictim(hit, 0.0f, m_specialObjectFilter, 360.0f, FALSE, [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
	{
		const Bool ok = attach->attachTo(victim);
		if (log)
			fprintf(stderr, "[ra3attach]   onto %s: %s\n", victim->getTemplate()->getName().str(), ok ? "attached" : "refused");
	});
}
