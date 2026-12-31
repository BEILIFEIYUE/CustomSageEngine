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


// RA3StripMaxHealthPercentNugget.cpp -- see RA3StripMaxHealthPercentNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3StripMaxHealthPercentNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/RA3ActiveBody.h"
#include "GameLogic/Module/RA3BridgeBuilderBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Weapon/RA3DamageNugget.h"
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

void RA3StripMaxHealthPercentNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_amountToStrip = SageBinaryBinder::percentToReal(spec.maxHealthFraction);
	bindDamageType(spec.damageType, m_damageType);
	bindDeathType(spec.deathType, m_deathType);
	if (spec.hasDamageFXType)
		m_damageFXType = spec.damageFXType;
}

/// 7ADDB0 (E1): AmountToStrip of its full health as damage, by the shooter; nothing makes it more or less but its armour
void RA3StripMaxHealthPercentNugget::strikeObject(const RA3WeaponHitContext &hit, Object *victim) const
{
	if (victim->getBodyModule() == nullptr)
		return;
	const Real amount = victim->getBodyModule()->getMaxHealth() * m_amountToStrip;
	Object *source = TheGameLogic->findObjectByID(hit.sourceID);
	DamageInfo damageInfo;
	RA3DamageNugget::inflict(hit, victim, amount, m_damageType, m_deathType, m_damageFXType, FALSE, source, creditOf(source, hit.sourceID),
		damageInfo);
}

void RA3StripMaxHealthPercentNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	const Bool areaAntiOld = CSE_LOGIC_ENV("CSE_RA3_AREAANTI_OLD") && CSE_LOGIC_ENV("CSE_RA3_AREAANTI_OLD")[0] == '1';
	const Bool byAnti = !areaAntiOld && hit.weapon  && TheGlobalData->m_ra3Only;
	// the target alone (it has no radius), by the original's ways
	RA3DamageWays ways;
	const Bool rules4 = ra3DamageRules4();
	if (rules4)
	{
		ways.radiusNew = ra3RadiusTestNew();
		ways.arcNew = ra3DamageArcNew();
	}
	forEachVictim(hit, 0.0f, m_specialObjectFilter, 360.0f, FALSE,
	              [&](Object *victim, Real dist, Object *source, ObjectID creditID, const Coord3D *)
	{
		if (byAnti && !antiMaskTakes(hit.weapon, victim))
			return;
		// (a bridge's part: only as the shot's target)
		if (RA3BridgeBuilderBehavior::splashSpares(victim, hit.primaryVictimID, hit.intendedVictimID, m_damageType == DAMAGE_HEALING))
			return;
		Real amount = victim->getBodyModule() ? victim->getBodyModule()->getMaxHealth() * m_amountToStrip : 0.0f;
		amount = RA3DamageNugget::multiplied(hit, amount, m_damageType, source, creditID);
		DamageInfo damageInfo;
		RA3DamageNugget::inflict(hit, victim, amount, m_damageType, m_deathType, m_damageFXType, FALSE, source, creditID, damageInfo);
		if (RA3DamageNugget::logDamage())
			fprintf(stderr, "[ra3damage] frame %u %s: %s %.0f at %.1f (%s), %.1f dealt\n", TheGameLogic->getFrame(), hit.weapon->getName().str(),
				victim->getTemplate()->getName().str(), amount, dist, getTypeName(), damageInfo.out.m_actualDamageDealt);
	}, rules4 ? &ways : nullptr);
	if (hit.primaryVictimID == INVALID_ID && hit.impactPos != nullptr && m_damageFXType >= 0)
		RA3ActiveBody::playGroundDamageFX(m_damageFXType, 0.0f, TheGameLogic->findObjectByID(hit.sourceID), *hit.impactPos);
}
