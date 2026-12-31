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


// RA3InformTargetNugget.cpp -- see RA3InformTargetNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameLogic/RA3Weapon/RA3WeaponHitContext.h"
#include "GameLogic/RA3Weapon/RA3Weapon.h"
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3InformTargetNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/SageSettings/SageUnitAISettings.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/RA3Pathfinder.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"
#include "GameLogic/PartitionManager.h"
#include "GameLogic/RA3AIData.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include "GameLogic/RA3Weapon/RA3WeaponTemplate.h"
#include "GameLogic/RA3Weapon/RA3WeaponSet.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

void RA3InformTargetNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	if (spec.radius > 0.0f)
		m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
	m_minFudge = SageBinaryBinder::iniQuantizeNum(spec.minFudge);
	m_maxFudge = SageBinaryBinder::iniQuantizeNum(spec.maxFudge);
}

// CustomSageEngine (rules 4, E132 12-01, NBM-5 / NUG-7: r44_result_C 3-(a), E1: 75BD90 (its nugget's call as its weapon fires) -> 742B60,
// 6DCA80, 75BC70; CSE_RA3_INFORM_TARGET_OLD) Red Alert 3's InformTargetNugget tells its target, and those round where it goes,
// what is coming, as its weapon fires (RA3WeaponTemplate::fireWeaponTemplate -> WeaponEffect::ra3InformAtFire; at its impact
// nothing): the time to impact t = |shooter -> point| / WeaponSpeed (a frame's: our logic's frame is the original's; 0 for a
// speed under 1e-4), arriving from now + (Int)(MinFudge x t) till now + (Int)(t x MaxFudge + 0.99), the damage its weapon would do
// (an estimate for each); only those with TrackIncomingWeaponFireBehavior keep it (RA3AI::informTarget).
// CustomSageEngine (rules 4, Route 1 R1-2 INFORM_TARGET_EXACT: 0x75BD90 vt 0xC2DAA0 -> 0x743400 -> 0x75BC70, E1 + E2):
// requires victim != nullptr, informs victim unconditionally, then queries nugget's own Radius (+16) scaled by source's
// AREA_OF_EFFECT (32) (and RANGE when DamageDealtAtSelfPosition) in 3D sphere excluding victim, dead, and KINDOF_INERT (89).
// CSE_RA3_INFORM_TARGET_EXACT_OLD=1: old primaryDamageRadius & damage > 1e-4 stand-in.
static Bool ra3InformTargetExactOn()
{
	const char *old = CSE_LOGIC_ENV("CSE_RA3_INFORM_TARGET_EXACT_OLD");
	return TheGlobalData->m_ra3Only && RA3Pathfinder::ra3Rules4Game() && !(old != nullptr && old[0] == '1');
}

/// INFORM_PLACE. CSE_RA3_INFORM_PLACE_OLD=1: the target's place when its weapon has no point on it, or will miss
static Bool informsByWeaponsPlace()
{
	return RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_INFORM_PLACE_OLD"));
}

/// 742B60, 75BC70 (E1): those round the point within the radius, by PartitionFilterTestType, alive and not INERT, that the weapon may be fired at
/// (75DE40 -> 747260 with no force: its AntiMask, whom it affects, one of its nuggets), but the target
void RA3InformTargetNugget::tellAround(const RA3WeaponTemplate &w, const Object *source, const Object *target, const Coord3D &point, Real radius,
	UnsignedInt earliest, UnsignedInt latest, const WeaponBonus &bonus) const
{
	for (Object *o : ra3AllWithin(point, radius, m_partitionFilterTestType))
		if (o != target && !o->isEffectivelyDead() && !o->isKindOf(KINDOF_INERT) && (RA3DrawnShot::isOf(&w) || antiMaskTakes(&w, o)) &&
				weaponTakes(w, source, o, FALSE) && allowTarget(w.getNuggets(), o, source, 0, FALSE))
			RA3AI::informTarget(o, source->getID(), &w, w.estimateWeaponTemplateDamage(source, o, nullptr, bonus), earliest, latest);
}

void RA3InformTargetNugget::onWeaponFired(const RA3WeaponTemplate *w, const Object *source, Object *victim, const Coord3D *pos, const WeaponBonus &bonus) const
{
	if (!RA3AI::informTargetNew())
		return;
	// 75BD90 at an object, 75BE70 at a place (E1). CSE_RA3_INFORM_AROUND_OLD=1: at an object alone, and round it everybody
	if (ra3InformTargetExactOn() && source != nullptr && landsOwn() && !Sage::isUprisingData() &&
			RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_INFORM_AROUND_OLD")))
	{
		RA3WeaponHitContext hit;
		hit.weapon = w;
		hit.sourceID = source->getID();
		hit.primaryVictimID = victim != nullptr ? victim->getID() : INVALID_ID;
		hit.impactPos = pos;
		hit.bonus = &bonus;
		if (victim != nullptr ? !takes(hit, victim) : pos == nullptr || !takesPlace(hit))
			return;
		// (6FEDD0) its point on the target the weapon keeps, or where it will miss. Without one 75BDB1 takes the weapon's +64, the last place that weapon was told to
		// shoot at, -1 -1 -1 when never at any (6FE7D0, 6E0280; E1): the original's oddity, kept. So what goes to one without contact points is counted
		// for later than it comes, and nobody round it is told
		Coord3D at = victim != nullptr ? *victim->getPosition() : *pos, local;
		Bool fixed = FALSE;
		const RA3Weapon *firing = RA3Weapon::ra3FiringNow();
		if (victim != nullptr && firing != nullptr && firing->getTemplate() == w)
		{
			Bool missed = FALSE;
			Coord3D lands;
			if (firing->ra3TakeAim(victim, local, fixed))
				ra3ContactLocalToWorld(victim, local, at);
			else if (informsByWeaponsPlace())
				at = firing->ra3KeptMiss(victim, missed, lands) && missed ? lands : firing->ra3LastPlace();
		}
		Coord3D way = at;
		way.sub(*source->getPosition());
		const Real speed = w->getRA3SpeedAsWritten(), t = speed >= 1.0e-4f ? way.length() / speed : 0.0f;
		const UnsignedInt now = TheGameLogic->getFrame();
		const UnsignedInt earliest = now + (UnsignedInt)(Int)(m_minFudge * t), latest = now + (UnsignedInt)(Int)(t * m_maxFudge + 0.99f);
		const Real radius = ra3BlastRadius(hit, m_radius);
		if (victim != nullptr)
			RA3AI::informTarget(victim, source->getID(), w, w->estimateWeaponTemplateDamage(source, victim, nullptr, bonus), earliest, latest);
		if (victim == nullptr || radius > 1.0e-4f)
			tellAround(*w, source, victim, at, victim == nullptr && radius < 1.0f ? 1.0f : radius, earliest, latest, bonus);
		return;
	}
	const Bool exact = ra3InformTargetExactOn();
	if (exact)
	{
		if (source == nullptr || victim == nullptr)
			return;
	}
	else if (victim == nullptr && pos == nullptr)
		return;
	const Coord3D point = victim != nullptr ? *victim->getPosition() : *pos;
	// (742B60, E1) WeaponSpeed as written, whatever its projectile does. CSE_RA3_INFORM_SPEED_OLD=1: the projectile's
	const char *speedOld = CSE_LOGIC_ENV("CSE_RA3_INFORM_SPEED_OLD");
	const Bool written = Sage::isRedAlert3Family() && !(speedOld != nullptr && speedOld[0] == '1');
	const Real speed = written ? w->getRA3SpeedAsWritten() : w->getWeaponSpeed();
	Real t = 0.0f;
	if (speed >= 1.0e-4f)
	{
		const Real dx = point.x - source->getPosition()->x, dy = point.y - source->getPosition()->y,
				   dz = point.z - source->getPosition()->z;
		t = sqrtf(dx * dx + dy * dy + dz * dz) / speed;
	}
	const UnsignedInt now = TheGameLogic->getFrame();
	const UnsignedInt earliest = now + static_cast<UnsignedInt>(static_cast<Int>(m_minFudge * t));
	const UnsignedInt latest = now + static_cast<UnsignedInt>(static_cast<Int>(t * m_maxFudge + 0.99f));
	Real damage = 0.0f;
	if (victim != nullptr)
	{
		damage = w->estimateWeaponTemplateDamage(source, victim, nullptr, bonus);
		RA3AI::informTarget(victim, source->getID(), w, damage, earliest, latest);
	}
	Real radius = 0.0f;
	if (exact)
	{
		radius = m_radius;
		if (const SageAttributeModifierPool *pool = SageAttributeModifierPool::of(source))
		{
			radius *= pool->multiplier(SageAttributeModifierPool::AREA_OF_EFFECT);
			if (w->getDamageDealtAtSelfPosition())
				radius *= pool->multiplier(SageAttributeModifierPool::RANGE) * SageUnitAISettings::get().garrisonedRange(source);
		}
		if (radius <= 1.0e-4f)
			return;
	}
	else
	{
		radius = w->getPrimaryDamageRadius(bonus);
		if ((victim != nullptr && damage <= 1.0e-4f) || radius <= 0.0f)
			return;
	}
	SimpleObjectIterator *iter = ThePartitionManager->iterateObjectsInRange(&point, radius, FROM_BOUNDINGSPHERE_3D);
	MemoryPoolObjectHolder hold(iter);
	for (Object *o = iter->first(); o != nullptr; o = iter->next())
		if (o != victim && !o->isEffectivelyDead() && (!exact || !o->isKindOf(KINDOF_INERT)))
			RA3AI::informTarget(o, source->getID(), w, w->estimateWeaponTemplateDamage(source, o, nullptr, bonus), earliest, latest);
}
