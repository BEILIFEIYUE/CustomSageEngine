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

// FILE: CC3WeaponSet.h ////////////////////////////////////////////////////////////////////////////
// Desc: Command & Conquer 3 / Kane's Wrath weapon set derived from RA3WeaponSet
//       (CC3 1.9 IDA 0x00645BDF, 0x00644587..0x00644817, 0x00580930).
////////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "GameLogic/RA3Weapon/RA3WeaponSet.h"

class CC3WeaponSet : public RA3WeaponSet
{
public:

	/// True when the primary loaded SAGE 2.0 game is CC3 / Kane's Wrath.
	static Bool isActive();

	/// True when isActive() and CSE_CC3_WEAPON_TARGET_OLD != '1'.
	static Bool weaponTargetOn();

	CC3WeaponSet() = default;
	virtual ~CC3WeaponSet() override = default;

	virtual CanAttackResult getAbleToAttackSpecificObject(
		AbleToAttackType attackType,
		const Object *source,
		const Object *victim,
		CommandSourceType commandSource,
		WeaponSlotType specificSlot = (WeaponSlotType)-1 ) const override;
};
