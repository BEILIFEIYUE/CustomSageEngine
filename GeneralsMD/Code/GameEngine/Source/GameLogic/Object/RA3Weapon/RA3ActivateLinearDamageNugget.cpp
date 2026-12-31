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


// RA3ActivateLinearDamageNugget.cpp -- see RA3ActivateLinearDamageNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3ActivateLinearDamageNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3LinearDamageUpdate.h"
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

void RA3ActivateLinearDamageNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_lifetime = SageBinaryBinder::msToFramesDuration(spec.durationMs);
}

void RA3ActivateLinearDamageNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	if (m_specialObjectFilter.isSet() && hit.primaryVictimID != INVALID_ID && !RA3WeaponSet::ra3ReachOld())
	{
		const Object *victim = TheGameLogic->findObjectByID(hit.primaryVictimID);
		if (victim && !m_specialObjectFilter.matches(victim, TheGameLogic->findObjectByID(hit.sourceID)))
			return;
	}
	Object *src = TheGameLogic->findObjectByID(hit.sourceID);
	// 7CF9A0 (E1): towards the place of the object it is on, not the point aimed at. CSE_RA3_SONAR_AIM_OLD=1: that point
	const Object *aim = hit.primaryVictimID != INVALID_ID && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_SONAR_AIM_OLD")) ?
		TheGameLogic->findObjectByID(hit.primaryVictimID) : nullptr;
	RA3LinearDamageUpdate::activate(src, aim != nullptr ? aim->getPosition() : hit.impactPos, m_lifetime, hit.weapon);
}
