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

// CC3CloakModules.h -- Command & Conquer 3: Nod's cloaking field (GrantUpgradeAreaOfEffectSpecialPower 640F30, 630A9B: Red
// Alert 3's, nothing of its own) and what its upgrade does to a vehicle (StealthUpgrade 603158, 603165: CAN_STEALTH on, off
// again with the upgrade; Red Alert 3 has no such module)

#pragma once

#include "GameLogic/Module/RA3GrantUpgradeAreaSpecialPower.h"
#include "GameLogic/Module/RA3UpgradeModule.h"

//-------------------------------------------------------------------------------------------------
class CC3GrantUpgradeAreaSpecialPower : public RA3GrantUpgradeAreaSpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3GrantUpgradeAreaSpecialPower, "CC3GrantUpgradeAreaSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3GrantUpgradeAreaSpecialPower, RA3GrantUpgradeAreaSpecialPowerModuleData )

public:
	CC3GrantUpgradeAreaSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration
};

//-------------------------------------------------------------------------------------------------
class CC3StealthUpgrade : public RA3UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3StealthUpgrade, "CC3StealthUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3StealthUpgrade, RA3UpgradeModuleData )

public:
	CC3StealthUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void undoUpgrade() override { canStealth( FALSE ); }

protected:
	virtual void upgradeImplementation() override { canStealth( TRUE ); }

private:
	void canStealth( Bool on );
};
