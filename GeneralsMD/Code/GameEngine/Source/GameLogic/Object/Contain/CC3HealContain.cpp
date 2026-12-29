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

// ---------------------------------------------------------------------------
// CC3HealContain.cpp -- Command & Conquer 3 1.9 HealContain (0x66E993,
// 0x5FBE70 squad injury/missing/banner check, 0x5FBD45 squad healing,
// 0x62E720 squad member & banner carrier replenishment at 50% initial health).
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/GameLogic.h"
#include "GameLogic/Module/BodyModule.h"
#include "GameLogic/Module/CC3HealContain.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Object.h"

//-------------------------------------------------------------------------------------------------
CC3HealContain::CC3HealContain(Thing *thing, const ModuleData *moduleData)
	: RA3HealContain(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
CC3HealContain::~CC3HealContain()
{
}

//-------------------------------------------------------------------------------------------------
/// 0x5FBE70 (CC3 E2): for a squad, accept when missing members, injured members, or missing granted banner carrier.
Bool CC3HealContain::needsHealing(const Object *obj) const
{
	if (const RA3HordeContain *horde = RA3HordeContain::of(obj))
		return horde->needsHealContain();
	return RA3HealContain::needsHealing(obj);
}

//-------------------------------------------------------------------------------------------------
/// 0x5FBD45 (CC3 E2): once all surviving members are inside and TimeForFullHeal has elapsed,
/// heal all surviving members to 100% max health.
Bool CC3HealContain::tryHealRider(Object *rider, UnsignedInt requiredFrames, UnsignedInt now)
{
	if (RA3HordeContain *horde = RA3HordeContain::of(rider))
	{
		if (RA3HordeContain::enterOn() && horde->hasAnyMemberAway())
			return FALSE;
		if (now < m_healStartFrame || now - m_healStartFrame < requiredFrames)
			return FALSE;
		const Int count = horde->getMemberCount();
		for (Int i = 0; i < count; ++i)
		{
			Object *member = TheGameLogic->findObjectByID(horde->getMember(i));
			if (member != nullptr && !member->isEffectivelyDead())
			{
				if (BodyModuleInterface *mBody = member->getBodyModule())
					member->attemptHealing(mBody->getMaxHealth(), getObject());
			}
		}
		return TRUE;
	}
	return RA3HealContain::tryHealRider(rider, requiredFrames, now);
}

//-------------------------------------------------------------------------------------------------
/// 0x62E720 (CC3 E2): replenish missing squad members and missing granted banner carrier at 50%
/// initial health before walking the squad and all members out of the building.
void CC3HealContain::exitObjectViaDoor(Object *exitObj, ExitDoorType exitDoor)
{
	if (healContainOn())
	{
		if (RA3HordeContain *horde = RA3HordeContain::of(exitObj))
			horde->replenishFromHealContain(getObject());
	}
	RA3HealContain::exitObjectViaDoor(exitObj, exitDoor);
}
