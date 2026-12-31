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


// RA3ActivateCircularDamageNugget.cpp -- see RA3ActivateCircularDamageNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3ActivateCircularDamageNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3CircularDamageUpdate.h"
#include "GameLogic/Object.h"
#include "GameLogic/Weapon.h"
#include "GameLogic/WeaponSet.h"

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

void RA3ActivateCircularDamageNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_lifetime = SageBinaryBinder::msToFramesDuration(spec.durationMs);
}

/// 714350, 70DC60 (E1): as far as the owner's rings go; without a CircularDamageUpdate as any other
Real RA3ActivateCircularDamageNugget::reachAround(const RA3WeaponTemplate &weapon, const Object *owner) const
{
	const Real rings = widthByOwner() ? RA3CircularDamageUpdate::reachOf(owner) : -1.0f;
	return rings >= 0.0f ? rings : RA3WeaponEffectNugget::reachAround(weapon, owner);
}

void RA3ActivateCircularDamageNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	if (m_specialObjectFilter.isSet() && hit.primaryVictimID != INVALID_ID && !RA3WeaponSet::ra3ReachOld())
	{
		const Object *victim = TheGameLogic->findObjectByID(hit.primaryVictimID);
		if (victim && !m_specialObjectFilter.matches(victim, TheGameLogic->findObjectByID(hit.sourceID)))
			return;
	}
	Object *src = TheGameLogic->findObjectByID(hit.sourceID);
	const Object *aim = hit.primaryVictimID != INVALID_ID ? TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr;
	RA3CircularDamageUpdate::activate(src, aim != nullptr ? aim->getPosition() : hit.impactPos, m_lifetime);		// (776910, 776930)
}
