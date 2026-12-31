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


// RA3FireOnObjectsNugget.cpp -- see RA3FireOnObjectsNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3FireOnObjectsNugget.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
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

void RA3FireOnObjectsNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	RA3DamageNugget::bind(spec);
	m_weaponName.set(spec.targetName.c_str());
	if (!spec.filter.empty())
		m_filter.parseString(spec.filter.c_str());
	m_aliveOnly = spec.aliveOnly ? TRUE : FALSE;
	if (spec.hasFireOnVictimObject)
		m_fireOnVictimObject = spec.fireOnVictimObject ? TRUE : FALSE;
}

static Bool ra3FireOnVictimObjOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_FIREON_VICTIM_OBJ_OLD");
	return TheGlobalData && TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old && old[0] == '1');
}

/** 7BE8D0's loop, 7ADB90 (E1): the Weapon is fired at each one about the place, before anything else is asked of it: all in range but the
	* shooter (without SELF), UNATTACKABLE and INERT ones, those with InvalidTargetStatus and the parts of bridges; those that Filter takes
	* and, with VictimMustBeAlive, that live when their turn comes. A shot at an object does nothing: with a Damage of 0 it takes none
	* (79C150) */
void RA3FireOnObjectsNugget::strikePlace(const RA3WeaponHitContext &hit) const
{
	if (!m_weapon && TheWeaponStore)
		m_weapon = TheRA3WeaponStore->findRA3WeaponTemplate(m_weaponName);
	if (!m_weapon || hit.warheadDepth >= MAX_WARHEAD_DEPTH || hit.impactPos == nullptr)
		return;
	const Object *shooter = attackerOf(hit);
	const Bool self = hit.weapon != nullptr && (hit.weapon->getAffectsMask() & WEAPON_AFFECTS_SELF) != 0;
	const Real r = ra3BlastRadius(hit, m_radius);
	const ObjectID passedOver = hit.primaryVictimID == INVALID_ID ? hit.namedVictimID() : INVALID_ID;	// (7BE8D0)
	std::vector<ObjectID> ids;
	for (const Object *o : ra3AllWithin(*hit.impactPos, r > 1.0f ? r : 1.0f, m_partitionFilterTestType))
		if ((o != shooter || self) && (passedOver == INVALID_ID || o->getID() != passedOver) && !o->isKindOf(KINDOF_UNATTACKABLE) && !o->isKindOf(KINDOF_INERT) &&
				!RA3WeaponStatuses::isOn(o, "INSIDE_GARRISON") && !RA3WeaponStatuses::isOn(o, "UNATTACKABLE") &&
				!RA3WeaponStatuses::isOn(o, "UNDER_IRON_CURTAIN") &&
				(m_radiusAffectsBridges || !RA3BridgeBuilderBehavior::splashSpares(o, INVALID_ID, INVALID_ID, FALSE)))
			ids.push_back(o->getID());
	if (hit.victimWord != nullptr && !ids.empty() && !givesWordBack())
		*hit.victimWord = ids.back();	// (7BEDC6)
	for (ObjectID id : ids)
	{
		const Object *o = TheGameLogic->findObjectByID(id);
		if (o == nullptr || (m_aliveOnly && o->isEffectivelyDead()) || !m_filter.matches(o, shooter))
			continue;
		RA3WeaponHitContext inner = hit;
		inner.weapon = m_weapon;
		inner.firedWeapon = hit.fired();
		inner.primaryVictimID = m_fireOnVictimObject ? id : INVALID_ID;
		inner.victimWord = nullptr;		// (a request of its own)
		inner.intendedVictimID = INVALID_ID;
		inner.isForcedAttack = FALSE;
		inner.impactPos = o->getPosition();
		inner.warheadDepth = hit.warheadDepth + 1;
		inner.isProjectileDetonation = FALSE;
		m_weapon->applyNuggets(inner);
	}
}

void RA3FireOnObjectsNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	if (!m_weapon && TheWeaponStore)
		m_weapon = TheRA3WeaponStore->findRA3WeaponTemplate(m_weaponName);
	if (!m_weapon || hit.warheadDepth >= MAX_WARHEAD_DEPTH)
		return;
	// (the objects first: what the weapon does may make or kill some)
	std::vector<ObjectID> victims;
	RA3VictimTestScope ra3Test((m_hasPartitionFilterTestType ? m_partitionFilterTestType : -1));	// CustomSageEngine (rules 4, E204 12-08, 8f-1: NUGGET_TESTTYPE) by its test type
	forEachVictim(hit, m_radius, m_filter, 360.0f, FALSE, [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
	{
		if (!m_aliveOnly || !victim->isEffectivelyDead())
			victims.push_back(victim->getID());
	});
	const Bool useVictimFlag = ra3FireOnVictimObjOn();
	for (ObjectID id : victims)
	{
		const Object *victim = TheGameLogic->findObjectByID(id);
		if (!victim)
			continue;
		RA3WeaponHitContext inner = hit;
		inner.weapon = m_weapon;
		inner.firedWeapon = hit.fired();
		inner.primaryVictimID = (!useVictimFlag || m_fireOnVictimObject) ? id : INVALID_ID;
		inner.victimWord = nullptr;
		inner.impactPos = victim->getPosition();
		inner.warheadDepth = hit.warheadDepth + 1;
		inner.isProjectileDetonation = FALSE;
		m_weapon->applyNuggets(inner);
	}
}
