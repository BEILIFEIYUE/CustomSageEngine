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

// FILE: CC3ActionManager.cpp //////////////////////////////////////////////////////////////////////
// Desc: Command & Conquer 3 / Kane's Wrath attack command validation derived from RA3ActionManager.
//
// CC3 1.9 IDA E1/E2 Evidence:
//   - 0x00497490..0x004975DE (ActionManager::getCanAttackObject):
//       1) 0x00497496..0x004974D3: rejects null, effectively dead, or target == source.
//       2) 0x004974D4..0x00497542: rejects HORDE vs own member (0x004974D4), member vs own HORDE
//          (0x004974FF), and member vs sibling member of the same HORDE (0x0049751A) even on
//          forced attack.
//       3) 0x00497545: checks obj->isAbleToAttack() (0x00604ED5).
//       4) 0x00497552..0x00497569: DISABLED_PARALYZED (+0x1F8 bit 4) blocks unforced new attacks
//          (attackType == 0 or 0x10) while permitting forced or continued attacks.
//       5) 0x0049756B..0x0049758B -> 0x0049742A -> 0x004949F9: for STRUCTURE (KindOf[9]) with
//          OBJECT_STATUS_CAN_ATTACK, checks contained passengers and returns ATTACKRESULT_POSSIBLE
//          when any contained attacker can reach now (without requiring the unarmed building itself
//          to own a weapon slot).
//       6) 0x0049758D..0x004975C5: SPAWNS_ARE_THE_WEAPONS (KindOf[86]) checks closest slave.
//       7) 0x004975C7..0x004975D3: delegates to obj->getAbleToAttackSpecificObject (0x00645BDF).
////////////////////////////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/CC3ActionManager.h"

#include "GameLogic/Module/ContainModule.h"
#include "GameLogic/Module/RA3HordeContain.h"
#include "GameLogic/Module/SpawnBehavior.h"
#include "GameLogic/Object.h"
#include "GameLogic/RA3Weapon/CC3WeaponSet.h"

//-------------------------------------------------------------------------------------------------
/*static*/ Bool CC3ActionManager::isActive()
{
	return CC3WeaponSet::isActive();
}

//-------------------------------------------------------------------------------------------------
CanAttackResult CC3ActionManager::getCanAttackObject(
	const Object *obj,
	const Object *objectToAttack,
	CommandSourceType commandSource,
	AbleToAttackType attackType )
{
	if (!CC3WeaponSet::weaponTargetOn())
		return RA3ActionManager::getCanAttackObject(obj, objectToAttack, commandSource, attackType);

	// 0x00497496..0x004974D3
	if (obj == nullptr || objectToAttack == nullptr ||
		obj->isEffectivelyDead() || objectToAttack->isEffectivelyDead() ||
		objectToAttack == obj)
	{
		return ATTACKRESULT_NOT_POSSIBLE;
	}

	// 0x004974D4..0x00497542: HORDE <-> own member and sibling members of the same parent HORDE
	const Object *objSquad = RA3HordeMemberUpdate::squadOf(obj);
	const Object *targetSquad = RA3HordeMemberUpdate::squadOf(objectToAttack);
	if ((RA3HordeContain::of(obj) != nullptr && targetSquad == obj) ||
		(objSquad != nullptr && objSquad == objectToAttack) ||
		(objSquad != nullptr && objSquad == targetSquad))
	{
		return ATTACKRESULT_NOT_POSSIBLE;
	}

	// 0x00497545
	if (!obj->isAbleToAttack())
		return ATTACKRESULT_NOT_POSSIBLE;

	// 0x00497552..0x00497569
	if (obj->isDisabledByType(DISABLED_PARALYZED) && !isForcedAttack(attackType) && !isContinuedAttack(attackType))
		return ATTACKRESULT_NOT_POSSIBLE;

	// Squad speaker delegation (0x00645C70..0x00645CE8 via RA3HordeContain)
	CanAttackResult hordeResult = ATTACKRESULT_NOT_POSSIBLE;
	if (judgesAttack(obj, objectToAttack, commandSource, attackType, hordeResult))
		return hordeResult;

	// 0x0049756B..0x0049758B -> 0x0049742A -> 0x004949F9: garrisoned STRUCTURE passengers
	if (obj->isKindOf(KINDOF_STRUCTURE) && obj->testStatus(OBJECT_STATUS_CAN_ATTACK))
	{
		const ContainModuleInterface *contain = obj->getContain();
		const ContainedItemsList *riders = contain != nullptr ? contain->getContainedItemsList() : nullptr;
		if (riders != nullptr)
		{
			for (ContainedItemsList::const_iterator it = riders->begin(); it != riders->end(); ++it)
			{
				const Object *rider = *it;
				if (rider == nullptr || RA3HordeContain::of(rider) != nullptr)
					continue;
				if (getCanAttackObject(rider, objectToAttack, commandSource, attackType) == ATTACKRESULT_POSSIBLE)
					return ATTACKRESULT_POSSIBLE;
			}
		}
	}

	// 0x0049758D..0x004975C5: SPAWNS_ARE_THE_WEAPONS
	if (obj->isKindOf(KINDOF_SPAWNS_ARE_THE_WEAPONS))
	{
		SpawnBehaviorInterface *spawnInterface = obj->getSpawnBehaviorInterface();
		if (spawnInterface != nullptr)
		{
			Object *slave = spawnInterface->getClosestSlave(objectToAttack->getPosition());
			if (slave != nullptr)
			{
				const CanAttackResult r = slave->getAbleToAttackSpecificObject(attackType, objectToAttack, commandSource);
				if (r != ATTACKRESULT_NOT_POSSIBLE)
					return r;
			}
		}
	}

	// 0x004975C7..0x004975D3
	return obj->getAbleToAttackSpecificObject(attackType, objectToAttack, commandSource);
}
