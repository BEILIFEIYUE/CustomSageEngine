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

// CC3UpgradeGrantModules.h -- Command & Conquer 3's GrantUpgradeCreate (6182B2, 618316), UpgradeDie (64065F) and
// RemoveUpgradeUpgrade (644817, 636E32): Red Alert 3's, nothing of their own.

#pragma once

#include "GameLogic/Module/RA3UpgradeGrantModules.h"

//-------------------------------------------------------------------------------------------------
class CC3GrantUpgradeCreate : public RA3GrantUpgradeCreate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3GrantUpgradeCreate, "CC3GrantUpgradeCreate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3GrantUpgradeCreate, RA3GrantUpgradeCreateModuleData )

public:
	CC3GrantUpgradeCreate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration
};

//-------------------------------------------------------------------------------------------------
class CC3UpgradeDie : public RA3UpgradeDie
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3UpgradeDie, "CC3UpgradeDie" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3UpgradeDie, RA3UpgradeDieModuleData )

public:
	CC3UpgradeDie( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration
};

//-------------------------------------------------------------------------------------------------
class CC3RemoveUpgradeUpgrade : public RA3RemoveUpgradeUpgrade
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3RemoveUpgradeUpgrade, "CC3RemoveUpgradeUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3RemoveUpgradeUpgrade, RA3RemoveUpgradeUpgradeModuleData )

public:
	CC3RemoveUpgradeUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration
};
