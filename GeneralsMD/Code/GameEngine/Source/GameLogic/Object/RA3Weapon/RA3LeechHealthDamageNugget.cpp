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


// RA3LeechHealthDamageNugget.cpp -- see RA3LeechHealthDamageNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"
#include "GameLogic/RA3Weapon/RA3LeechHealthDamageNugget.h"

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

void RA3LeechHealthDamageNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	RA3DamageNugget::bind(spec);
	if (spec.hasHealShooter)
		m_percentDamageToHeal = SageBinaryBinder::percentToReal(spec.healShooterFraction);
}

/** 7BEE50 (E1): of the object the shot was on, when the last damage it had is this shooter's: PercentDamageToHeal of that. Those round it, or a
	* place, give nothing. (72F700: for one with an attached drone that takes its damage the drone's; not here) */
void RA3LeechHealthDamageNugget::afterStrike(const RA3WeaponHitContext &hit, Object *victim) const
{
	Object *shooter = const_cast<Object *>(attackerOf(hit));
	const BodyModuleInterface *body = victim->getBodyModule();
	const DamageInfo *last = body != nullptr ? body->getLastDamageInfo() : nullptr;
	if (leechesAtHit() && shooter != nullptr && last != nullptr && last->in.m_sourceID == shooter->getID())
		shooter->attemptHealing(last->out.m_actualDamageDealt * m_percentDamageToHeal, shooter);
}

void RA3LeechHealthDamageNugget::onDealt(ObjectID creditID, Real dealt, Real) const
{
	if (leechesAtHit() || m_percentDamageToHeal <= 0.0f || dealt <= 0.0f)
		return;
	Object *shooter = TheGameLogic->findObjectByID(creditID);
	if (shooter != nullptr && !shooter->isEffectivelyDead())
		shooter->attemptHealing(dealt * m_percentDamageToHeal, shooter);
}
