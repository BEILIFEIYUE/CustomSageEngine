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


// RA3AttributeModifierNugget.cpp -- see RA3AttributeModifierNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3AttributeModifierNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/SageAttributeModifierPool.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"

#include <cmath>
#include "WWMath/DetMath.h"	// the logic's transcendental functions
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <map>
#include <vector>

using namespace RA3WeaponVictims;

void RA3AttributeModifierNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	if (!spec.targetName.empty())
		m_modifier.set(spec.targetName.c_str());
	if (!spec.secondName.empty())
		m_ownerModifier.set(spec.secondName.c_str());
	if (spec.radius > 0.0f)
		m_radius = SageBinaryBinder::iniQuantizeNum(spec.radius);
	if (spec.hasArc)
		m_arc = SageBinaryBinder::iniQuantizeNum(spec.arcDeg);
	if (spec.hasDamageFXType)
		m_damageFXType = spec.damageFXType;
}

/// 725E20 (E1): in front of the shooter within DamageArc
void RA3AttributeModifierNugget::give(const RA3WeaponHitContext &hit, Object *victim) const
{
	if (m_modifier.isEmpty() || !ra3InFrontOf(attackerOf(hit), victim, m_arc))
		return;
	if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(victim))
		pool->add(m_modifier);
}

/// 7429D0 (E1): the one whose weapon it is, whoever it reaches or not
void RA3AttributeModifierNugget::giveOwner(const RA3WeaponHitContext &hit) const
{
	if (m_ownerModifier.isEmpty())
		return;
	if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(TheGameLogic->findObjectByID(hit.sourceID)))
		pool->add(m_ownerModifier);
}

/// 75AFA0 (E1): the object; then without a Radius the owner, with one the place it is at too
void RA3AttributeModifierNugget::strikeObject(const RA3WeaponHitContext &hit, Object *victim) const
{
	give(hit, victim);
	if (m_radius <= 0.0f)
	{
		giveOwner(hit);
		return;
	}
	const Coord3D there = *victim->getPosition();
	RA3WeaponHitContext at = hit;
	at.impactPos = &there;
	strikePlace(at);
}

/** 75B010 (E1): the owner first; then all within the radius (at least 1) that it takes. DamageFXType is read by nothing there: no damage
	* of 0 to show it, as executeOnImpact does */
void RA3AttributeModifierNugget::strikePlace(const RA3WeaponHitContext &hit) const
{
	giveOwner(hit);
	if (hit.impactPos == nullptr)
		return;
	const Real r = ra3BlastRadius(hit, m_radius);
	for (Object *o : ra3AllWithin(*hit.impactPos, r > 1.0f ? r : 1.0f, m_partitionFilterTestType))
		if (takes(hit, o))
			give(hit, o);
}

void RA3AttributeModifierNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	Bool any = FALSE;
	RA3VictimTestScope ra3Test((m_hasPartitionFilterTestType ? m_partitionFilterTestType : -1));	// CustomSageEngine (rules 4, E204 12-08, 8f-1: NUGGET_TESTTYPE) by its test type
	if (m_modifier.isNotEmpty())
		forEachVictim(hit, m_radius, m_specialObjectFilter, m_arc, FALSE,
		              [&](Object *victim, Real, Object *source, ObjectID, const Coord3D *)
		{
			if (victim->isEffectivelyDead())
				return;
			if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(victim))
				any |= pool->add(m_modifier);
			if (m_damageFXType >= 0 && victim->getBodyModule())
			{
				DamageInfo di;
				di.in.m_sourceID = source ? source->getID() : hit.sourceID;
				di.in.m_damageType = DAMAGE_UNRESISTABLE;
				di.in.m_amount = 0.0f;
				RA3DamageHitScope ra3HitFX(m_damageFXType);
				victim->attemptDamage(&di);
			}
		});
	if (hit.primaryVictimID == INVALID_ID && hit.impactPos != nullptr && m_damageFXType >= 0)
		RA3ActiveBody::playGroundDamageFX(m_damageFXType, 0.0f, TheGameLogic->findObjectByID(hit.sourceID), *hit.impactPos);
	// the shooter's own (the dog holding on, the drone in the tank): when it reached one
	if (m_ownerModifier.isNotEmpty() && (any || m_modifier.isEmpty()))
		if (SageAttributeModifierPool *pool = SageAttributeModifierPool::of(TheGameLogic->findObjectByID(hit.sourceID)))
			pool->add(m_ownerModifier);
}
