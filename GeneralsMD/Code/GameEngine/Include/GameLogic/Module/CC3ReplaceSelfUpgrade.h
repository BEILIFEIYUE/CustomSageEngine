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

// CC3ReplaceSelfUpgrade.h -- Command & Conquer 3's MCVs, rig and outpost trucks (ReplaceSelfUpgrade 636E4A, 6249AC, 5DD15E;
// GiveOrRestoreUpgradeSpecialPower 6306C8, 5F139D, 5E6929)

#pragma once

#include "GameLogic/Module/RA3ReplaceSelfUpgrade.h"

//-------------------------------------------------------------------------------------------------
class CC3ReplaceSelfUpgrade : public RA3ReplaceSelfUpgrade
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3ReplaceSelfUpgrade, "CC3ReplaceSelfUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3ReplaceSelfUpgrade, RA3ReplaceSelfUpgradeModuleData )

public:
	CC3ReplaceSelfUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

protected:
	virtual void upgradeImplementation() override;
};

//-------------------------------------------------------------------------------------------------
class CC3GiveOrRestoreUpgradeSpecialPower : public RA3GiveOrRestoreUpgradeSpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3GiveOrRestoreUpgradeSpecialPower, "CC3GiveOrRestoreUpgradeSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3GiveOrRestoreUpgradeSpecialPower, RA3GiveOrRestoreUpgradeSpecialPowerModuleData )

public:
	CC3GiveOrRestoreUpgradeSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration
};
