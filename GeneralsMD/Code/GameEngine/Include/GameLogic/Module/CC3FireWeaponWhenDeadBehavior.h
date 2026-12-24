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

// CC3FireWeaponWhenDeadBehavior.h -- Command & Conquer 3: the weapon it fires as it dies (FireWeaponWhenDead).
// Its parameters are Red Alert 3's of the same names (RA3FireWeaponWhenDeadBehavior); what is the game's own goes here.

#pragma once

#include "GameLogic/Module/RA3FireWeaponWhenDeadBehavior.h"

//-------------------------------------------------------------------------------------------------
class CC3FireWeaponWhenDeadBehavior : public RA3FireWeaponWhenDeadBehavior
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3FireWeaponWhenDeadBehavior, "CC3FireWeaponWhenDeadBehavior" )
	MAKE_CC3_MODULE_MACRO( CC3FireWeaponWhenDeadBehavior )

public:
	CC3FireWeaponWhenDeadBehavior( Thing *thing, const ModuleData *moduleData );
};
