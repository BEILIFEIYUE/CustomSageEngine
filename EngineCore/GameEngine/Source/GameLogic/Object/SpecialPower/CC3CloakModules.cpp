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

// CC3CloakModules.cpp -- Command & Conquer 3 / Kane's Wrath SAGE 2.0 derived cloak modules

#include "PreRTS.h"

#include "GameLogic/Module/CC3CloakModules.h"

//-------------------------------------------------------------------------------------------------
CC3GrantUpgradeAreaSpecialPower::CC3GrantUpgradeAreaSpecialPower( Thing *thing, const ModuleData *moduleData )
	: RA3GrantUpgradeAreaSpecialPower( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3GrantUpgradeAreaSpecialPower::~CC3GrantUpgradeAreaSpecialPower()
{
}

//-------------------------------------------------------------------------------------------------
CC3StealthUpgrade::CC3StealthUpgrade( Thing *thing, const ModuleData *moduleData )
	: RA3StealthUpgrade( thing, moduleData )
{
}

//-------------------------------------------------------------------------------------------------
CC3StealthUpgrade::~CC3StealthUpgrade()
{
}
