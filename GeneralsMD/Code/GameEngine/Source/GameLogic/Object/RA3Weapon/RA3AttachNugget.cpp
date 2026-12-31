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
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3AttachNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3AttachUpdate.h"
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Object/RA3GameObjectTemplate.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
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

/** 75AD70 (E1): the shooter's first AttachUpdate takes the first one there is about the place, in the order the queries find them (9970F0
	* unsorted: whose it is, nobody's first, then the square it is in), not the nearest: not UNATTACKABLE, INERT, INSIDE_GARRISON, a
	* bridge's part, nor the shooter without SELF. Neither its SpecialObjectFilter nor anything of slot 1 is asked; one that does not do is
	* not followed by the next. CSE_RA3_ATTACH_PLACE_OLD=1: the nearest its filter takes and that will do, as before */
void RA3AttachNugget::strikePlace(const RA3WeaponHitContext &hit) const
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_ATTACH_PLACE_OLD");
	if (old != nullptr && old[0] == '1')
	{
		executeOnImpact(hit);
		return;
	}
	RA3AttachUpdate *attach = RA3AttachUpdate::of(TheGameLogic->findObjectByID(hit.sourceID));
	if (attach == nullptr || hit.impactPos == nullptr)
		return;
	const Object *shooter = attackerOf(hit);
	const Bool self = hit.weapon != nullptr && (hit.weapon->getAffectsMask() & WEAPON_AFFECTS_SELF) != 0;
	static const Int s_bridge[] = { RA3GameObjectTemplate::kindOfBit("BRIDGE"), RA3GameObjectTemplate::kindOfBit("BRIDGE_ENDCAP"),
		RA3GameObjectTemplate::kindOfBit("BRIDGE_GATEHOUSE"), RA3GameObjectTemplate::kindOfBit("BRIDGE_SEGMENT") };
	// (75AD70) not the shot's target, which 75A5D0 leaves in place when the weapon may not hit it. 55 and 89 are KindOfs, UNATTACKABLE and INERT: their
	// filter, C1CC34 -> 6FE340, looks at the template's +192 (E1); C20728's 61 and 63 are statuses. CSE_RA3_ATTACH_KINDS_OLD=1: 55 and 89 as the
	// statuses NOT_IN_WORLD and BUILD_BEING_CANCELED, as before (and with CSE_RA3_ATTACH_WHO_OLD=1 too the kinds, and the target not passed over)
	const char *whoOld = CSE_LOGIC_ENV("CSE_RA3_ATTACH_WHO_OLD");
	const Bool whoBefore = whoOld != nullptr && whoOld[0] == '1';
	const Bool byKind = !whoBefore && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_ATTACH_KINDS_OLD"));
	const Bool byStatus = !byKind && Sage::isRedAlert3Family() && !whoBefore;
	for (Object *o : ra3AllWithin(*hit.impactPos, m_radius, m_partitionFilterTestType))
	{
		const RA3GameObjectTemplate &its = RA3GameObjectTemplate::of(o->getTemplate());
		const Bool passed = byStatus ? RA3WeaponStatuses::isOn(o, "NOT_IN_WORLD") || RA3WeaponStatuses::isOn(o, "BUILD_BEING_CANCELED") ||
			o->getID() == hit.namedVictimID() :
			o->isKindOf(KINDOF_UNATTACKABLE) || o->isKindOf(KINDOF_INERT) || (byKind && o->getID() == hit.namedVictimID());
		if ((o == shooter && !self) || passed ||
				RA3WeaponStatuses::isOn(o, "INSIDE_GARRISON") || RA3WeaponStatuses::isOn(o, "UNATTACKABLE") ||
				std::any_of(std::begin(s_bridge), std::end(s_bridge), [&its](Int kind) { return its.hasKindOfBit(kind); }))
			continue;
		attach->attachTo(o);
		return;
	}
}

void RA3AttachNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	RA3AttachUpdate *attach = RA3AttachUpdate::ofId(source, m_attachModuleId);
	// CSE_RA3_ATTACH=1: every Attach effect in the log
	static const bool log = getenv("CSE_RA3_ATTACH") && getenv("CSE_RA3_ATTACH")[0] == '1';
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
