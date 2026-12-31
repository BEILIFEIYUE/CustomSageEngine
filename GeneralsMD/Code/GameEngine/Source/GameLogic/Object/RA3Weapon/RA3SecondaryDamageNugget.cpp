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


// RA3SecondaryDamageNugget.cpp -- see RA3SecondaryDamageNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3SecondaryDamageNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3SecondaryDamageTracker.h"
#include "Common/Player.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"
#include "GameLogic/Module/RA3MagneticEffectUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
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

void RA3SecondaryDamageNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_amount = SageBinaryBinder::iniQuantizeNum(spec.amount);
	if (spec.radius > 0.0f)
	{
		m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
		m_taperOff = SageBinaryBinder::iniQuantizeNum(spec.taperOff);
	}
	if (spec.hasArc)
	{
		m_arc = SageBinaryBinder::iniQuantizeNum(spec.arcDeg);
		m_arcInverted = spec.arcInverted ? TRUE : FALSE;
	}
	if (!spec.secondFilter.empty())
		m_invalidStatus.parseString(spec.secondFilter.c_str());
}

/** 7DACC0, 6E6B40, 7245A0 (E1): one IN_SHIELD_SPHERE takes no cold from a shot straight at it, unless the first of those that protect it is a
	* black hole armor that is on (the table of 789F80 / 747D80), not a shield. CSE_RA3_COLD_SHIELD_OLD=1: it does, as before */
static Bool underShield(const Object *victim)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_COLD_SHIELD_OLD");
	if (!RA3WeaponEffectNugget::landsOwn() || (old != nullptr && old[0] == '1') || !RA3WeaponStatuses::isOn(victim, "IN_SHIELD_SPHERE"))
		return FALSE;
	const std::vector<ObjectID> *by = RA3WeaponStatuses::protectors(victim);
	const Object *first = by != nullptr && !by->empty() ? TheGameLogic->findObjectByID(by->front()) : nullptr;
	return !RA3MagneticEffectUpdate::isOnAt(first);
}

/** 6F9CD0, 778D00 (E1): a record with the Amount as its damage, which hurts nothing: 538C50 alone reads it.
	* CSE_RA3_COLD_SAYS_OLD=1 (display only): nothing is said of cold */
void RA3SecondaryDamageNugget::noteAttack(const RA3WeaponHitContext &hit, Object *victim, Real amount)
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_COLD_SAYS_OLD");
	const Object *shooter = attackerOf(hit);
	if (!landsOwn() || (old != nullptr && old[0] == '1') || shooter == nullptr || shooter->getControllingPlayer() == nullptr)
		return;
	DamageInfo record;
	record.in.m_sourceID = shooter->getID();
	record.in.m_sourcePlayerMask = shooter->getControllingPlayer()->getPlayerMask();
	record.out.m_actualDamageDealt = amount;
	RA3ObjectExtension::warnOfAttack(victim, &record);
}

void RA3SecondaryDamageNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	// (rules 4, e11_dmg / e13_dmgc; IDA round 31 C p1 1-3, E2: 7DADD0 / 7DACC0, SecondaryDamageNugget) CSE_RA3_TAPER_OLD=0:
	// the taper of 7DADD0: 6F9FC0 with MinRadius 0 and R' = max(Radius x the source's AREA_OF_EFFECT (743400), 1), the
	// amount added as an integer (toward 0); the target of a direct hit in full (7DACC0). CSE_RA3_RADIUS_TEST_OLD=0: whom
	// it reaches (ra3SecondaryVictims). (Not in the data: PercentDamageToContained, 7D8400)
	const Bool rules4 = ra3DamageRules4();
	const Bool taperNew = rules4 && ra3TaperNew();
	Real rr = m_radius;
	if (rules4)
	{
		rr = ra3BlastRadius(hit, m_radius);
		rr = rr > 1.0f ? rr : 1.0f;
	}
	if (rules4 && ra3RadiusTestNew())
	{
		reachExact(hit, rr, taperNew);
		return;
	}
	// (E265M 12-16) no Arc given (360, every Red Alert 3 weapon): everyone, as before the Uprising merge (the angle here is a
	// whole one: 0.5 x 360 hit the shooter's front half only); an Arc given: as the merge passes it
	forEachVictim(hit, m_radius, m_specialObjectFilter, m_arc >= 0.99f * 360.0f ? 360.0f : 0.5f * m_arc, m_arcInverted, [&](Object *victim, Real dist, Object *, ObjectID, const Coord3D *at)
	{
		Real amount = m_amount;
		if (taperNew)
			amount = (Real)(Int)ra3TaperedDamage(m_amount, m_taperOff, 0.0f, rr, victim, at, victim->getID() == hit.primaryVictimID);
		else if (m_radius > 0.0f && m_taperOff >= 0.0f)
		{
			const Real f = dist <= 0.0f ? 0.0f : dist >= m_radius ? 1.0f : dist / m_radius;
			amount += (m_taperOff - m_amount) * f;
		}
		RA3SecondaryDamageTracker::add(victim, amount);
	});
}

/** (rules 4, e13_dmgc; IDA round 31 C p1 2 / 3, E2; CSE_RA3_RADIUS_TEST_OLD=0) whom SecondaryDamageNugget reaches. A target
	* (7DACC0, the request's req[7]): the target alone, Amount in full whatever the Radius (by 78CDE0: the filter). No
	* target (7DADD0: a warhead's request has none): a blast at the point, R' (ra3BlastRadius, at least 1), the objects
	* the nugget's PartitionFilterTestType takes (9970F0), less KindOf UNATTACKABLE and INERT and the statuses
	* INSIDE_GARRISON, UNATTACKABLE, IN_SHIELD_SPHERE (a fixed mask, not data: the importer writes it); then 78CDE0
	* (RadiusDamageAffects: the shooter only with SELF; the filter). No arc, MinRadius, heights; bridge parts not left
	* out (they have no tracker). Each: Amount, tapered by 6F9FC0 (taperNew: R', MinRadius 0, to an integer) or as before
	* (the old distance), none when Amount is 0. Unsorted */
void RA3SecondaryDamageNugget::reachExact(const RA3WeaponHitContext &hit, Real rr, Bool taperNew) const
{
	if (m_amount == 0.0f)
		return;
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	if (hit.primaryVictimID != INVALID_ID)
	{
		Object *target = TheGameLogic->findObjectByID(hit.primaryVictimID);
		if (target && m_specialObjectFilter.matches(target, source) && !underShield(target))
		{
			RA3SecondaryDamageTracker::add(target, m_amount);
			noteAttack(hit, target, m_amount);
		}
		return;
	}
	const Coord3D *pos = hit.impactPos;
	if (pos == nullptr)
		return;
	const Object *intended = hit.intendedVictimID ? TheGameLogic->findObjectByID(hit.intendedVictimID) : nullptr;
	const Real SEARCH_MARGIN = 100.0f;
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(pos, rr + SEARCH_MARGIN, FROM_BOUNDINGSPHERE_2D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *victim = iter->first(); victim; victim = iter->next())
	{
		if (victim->isKindOf(KINDOF_UNATTACKABLE) || victim->isKindOf(KINDOF_INERT))
			continue;
		if (m_invalidStatus.isSet() && !m_invalidStatus.matches(victim, source))
			continue;
		if (!ra3BlastReaches(m_partitionFilterTestType, victim, *pos, rr))
			continue;
		if (m_arc < 0.99f * 360.0f && !ra3DamageInArc(source, pos, victim, 0.5f * m_arc, m_arcInverted))
			continue;
		if (landsOwn() ? !takes(hit, victim) : !weaponAffects(hit, source, victim, intended) || !m_specialObjectFilter.matches(victim, source))
			continue;
		Real amount = m_amount;
		if (taperNew)
			amount = (Real)(Int)ra3TaperedDamage(m_amount, m_taperOff, 0.0f, rr, victim, pos, FALSE);
		else if (m_radius > 0.0f && m_taperOff >= 0.0f)
		{
			// the distance of before (forEachVictim's)
			Real d2 = ThePartitionManager->getDistanceSquared(victim, pos, FROM_BOUNDINGSPHERE_3D);
			if (ra3V4AimOn())
				d2 = ra3ShapeDistSqr(victim, pos, d2);
			const Real dist = (Real)sqrt(d2);
			const Real f = dist <= 0.0f ? 0.0f : dist >= m_radius ? 1.0f : dist / m_radius;
			amount += (m_taperOff - m_amount) * f;
		}
		RA3SecondaryDamageTracker::add(victim, amount);
		noteAttack(hit, victim, m_amount);
	}
}
