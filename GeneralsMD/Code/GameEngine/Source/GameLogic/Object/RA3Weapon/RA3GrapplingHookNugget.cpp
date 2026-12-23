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


// RA3GrapplingHookNugget.cpp -- see RA3GrapplingHookNugget.h.

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine
#include "Common/LogicSwitch.h"
#include "Common/OpenCNCRules.h"
#include "GameLogic/RA3Weapon/RA3GrapplingHookNugget.h"

#include "Common/GlobalData.h"
#include "Common/SageBinaryBinder.h"
#include "Common/SageGame.h"
#include "Common/SageObjectImport.h"
#include "Common/ThingTemplate.h"
#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/RA3GrapplingHookUpdate.h"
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

void RA3GrapplingHookNugget::executeOnImpact(const RA3WeaponHitContext &hit) const
{
	RA3DamageNugget::executeOnImpact(hit);
	RA3GrapplingHookUpdate *hook = RA3GrapplingHookUpdate::of(TheGameLogic->findObjectByID(hit.sourceID));
	if (!hook)
		return;
	forEachVictim(hit, 0.0f, m_specialObjectFilter, 360.0f, FALSE, [&](Object *victim, Real, Object *, ObjectID, const Coord3D *)
	{
		hook->hook(victim);
	});
}
