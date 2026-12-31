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
#include "GameLogic/RA3Object/RA3ObjectExtension.h"
#include "GameLogic/Module/RA3AIUpdateInterface.h"
#include "Common/LogicSwitch.h"
#include "Common/CustomSageRules.h"
#include "GameLogic/RA3Weapon/RA3GrapplingHookNugget.h"
#include "GameLogic/Module/RA3WeaponStatuses.h"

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

/// 79C1F0 (E1): one that is being dragged only by the shooter who drags it; then as its damage. CSE_RA3_NUGGET_LAND_OLD=1: any
Bool RA3GrapplingHookNugget::legalAgainst(const Object *source, const Object *victim, Int depth, Bool isForced) const
{
	const RA3GrapplingHookUpdate *hook = landsOwn() && RA3WeaponStatuses::isOn(victim, "IS_BEING_DRAGGED") ? RA3GrapplingHookUpdate::of(source) : nullptr;
	return (hook == nullptr || hook->getHooked() == victim->getID()) && RA3DamageNugget::legalAgainst(source, victim, depth, isForced);
}

/// 7CF9E0 (E1): its damage; then the object is the target of the shooter's AI and of each of its turrets (717480), and its hook takes it, unless it
/// has it. CSE_RA3_HARPOON_TELLS_OLD=1: only the hook
void RA3GrapplingHookNugget::strikeObject(const RA3WeaponHitContext &hit, Object *victim) const
{
	const ObjectID id = victim->getID();
	RA3DamageNugget::executeOnImpact(hit);
	victim = TheGameLogic->findObjectByID(id);
	Object *shooter = TheGameLogic->findObjectByID(hit.sourceID);
	RA3AIUpdateInterface *ai = victim != nullptr ? RA3AIUpdateInterface::of(shooter) : nullptr;
	if (ai != nullptr && RA3ObjectExtension::isNew(CSE_LOGIC_ENV("CSE_RA3_HARPOON_TELLS_OLD")))
		ai->giveTarget(victim);
	RA3GrapplingHookUpdate *hook = RA3GrapplingHookUpdate::of(shooter);
	if (hook != nullptr && victim != nullptr && hook->getHooked() != id)
		hook->hook(victim);
}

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
