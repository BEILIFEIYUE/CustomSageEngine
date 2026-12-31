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

// CC3CloakModules.h -- Command & Conquer 3 / Kane's Wrath SAGE 2.0 derived
// GrantUpgradeAreaOfEffectSpecialPower (0x640F30, 0x630A9B) and StealthUpgrade
// (0x670F66, 0x603158, 0x603165).

#pragma once

#include "GameLogic/Module/RA3GrantUpgradeAreaSpecialPower.h"

//-------------------------------------------------------------------------------------------------
class CC3GrantUpgradeAreaSpecialPower : public RA3GrantUpgradeAreaSpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3GrantUpgradeAreaSpecialPower, "CC3GrantUpgradeAreaSpecialPower" )
	MAKE_CC3_MODULE_MACRO( CC3GrantUpgradeAreaSpecialPower )

public:
	CC3GrantUpgradeAreaSpecialPower( Thing *thing, const ModuleData *moduleData );
};

//-------------------------------------------------------------------------------------------------
class CC3StealthUpgrade : public RA3StealthUpgrade
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3StealthUpgrade, "CC3StealthUpgrade" )
	MAKE_CC3_MODULE_MACRO( CC3StealthUpgrade )

public:
	CC3StealthUpgrade( Thing *thing, const ModuleData *moduleData );
};
