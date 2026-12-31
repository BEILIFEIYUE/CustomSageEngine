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


// RA3LeechPercentMaxHealthDamageNugget.cpp -- see RA3LeechPercentMaxHealthDamageNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3LeechPercentMaxHealthDamageNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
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

void RA3LeechPercentMaxHealthDamageNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	RA3DamageNugget::bind(spec);
	m_percentMaxHealthToTake = SageBinaryBinder::percentToReal(spec.ra3HealMaxHealthFraction);
}

/// nothing with CSE_RA3_LEECHCRUSH_OLD=1 (or not rules 4), as before
void RA3LeechPercentMaxHealthDamageNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	if (leechCrushOn())
		RA3DamageNugget::executeOnImpact(hit);
}

/// 7BEEB0 (E1): of the object the shot was on, PercentMaxHealthToTake of its full health, at the hit, whatever the damage does and when it comes
void RA3LeechPercentMaxHealthDamageNugget::afterStrike(const RA3WeaponHitContext &hit, Object *victim) const
{
	Object *shooter = const_cast<Object *>(attackerOf(hit));
	if (leechesAtHit() && leechCrushOn() && shooter != nullptr && victim->getBodyModule() != nullptr)
		shooter->attemptHealing(victim->getBodyModule()->getMaxHealth() * m_percentMaxHealthToTake, shooter);
}

/** (NUG-3 / M-47; 7BEEB0, E1 r30 C p1 + the XSD) after the damage the shooter gets the victim's full health times PercentMaxHealthToTake.
	* 7BEEB0 heals through 6FBB50: a HEALING damage to the shooter's body, as attemptHealing. Here only with CSE_RA3_LEECH_AT_HIT_OLD=1:
	* 1.12 heals at the hit (afterStrike) */
void RA3LeechPercentMaxHealthDamageNugget::onDealt(ObjectID creditID, Real, Real victimMaxHealth) const
{
	if (leechesAtHit() || m_percentMaxHealthToTake <= 0.0f || victimMaxHealth <= 0.0f)
		return;
	Object *shooter = TheGameLogic->findObjectByID(creditID);
	if (shooter != nullptr && !shooter->isEffectivelyDead())
		shooter->attemptHealing(victimMaxHealth * m_percentMaxHealthToTake, shooter);
}
