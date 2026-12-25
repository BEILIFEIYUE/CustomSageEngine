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


// RA3ActivateLiftObjectNugget.cpp -- see RA3ActivateLiftObjectNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"
#include "GameLogic/RA3Weapon/RA3ActivateLiftObjectNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3LiftObjectUpdate.h"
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

void RA3ActivateLiftObjectNugget::bind(const Sage::BinaryWeaponEffectSpec &spec)
{
	m_lifetime = SageBinaryBinder::msToFramesDuration(spec.durationMs);
}

/// 7CF980, 7CF8C0 (E1): the shooter's LiftObjectUpdate takes that object
void RA3ActivateLiftObjectNugget::strikeObject(const RA3WeaponHitContext &hit, Object *victim) const
{
	if (RA3LiftObjectUpdate *lift = RA3LiftObjectUpdate::of(TheGameLogic->findObjectByID(hit.sourceID)))
		lift->lift(victim, m_lifetime + 1);
}

void RA3ActivateLiftObjectNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	RA3LiftObjectUpdate *lift = RA3LiftObjectUpdate::of(TheGameLogic->findObjectByID(hit.sourceID));
	if (!lift)
		return;
	forEachVictim(hit, 0.0f, m_specialObjectFilter, 360.0f, FALSE, [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
	{
		lift->lift(victim, m_lifetime + 1);
	});
}
