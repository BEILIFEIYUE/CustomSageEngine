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

// CC3UnpauseSpecialPowerUpgrade.h -- Command & Conquer 3: a power of its object usable while it has an upgrade
// (UnpauseSpecialPowerUpgrade; 1.9: 5DD3E8 when the upgrade comes, 5DD452 when it goes).

#pragma once

#include "GameLogic/Module/RA3UpgradeModule.h"

class RA3SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class CC3UnpauseSpecialPowerUpgradeModuleData : public RA3UpgradeModuleData
{
public:
	const RA3SpecialPowerTemplate *m_specialPower = nullptr;
	Bool m_obeyRecharge = FALSE;	///< ObeyRechageOnTrigger: it charges on from where it was; else ready at once
};

//-------------------------------------------------------------------------------------------------
class CC3UnpauseSpecialPowerUpgrade : public RA3UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3UnpauseSpecialPowerUpgrade, "CC3UnpauseSpecialPowerUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3UnpauseSpecialPowerUpgrade, CC3UnpauseSpecialPowerUpgradeModuleData )

public:
	CC3UnpauseSpecialPowerUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	virtual void undoUpgrade() override;

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return false; }
};
