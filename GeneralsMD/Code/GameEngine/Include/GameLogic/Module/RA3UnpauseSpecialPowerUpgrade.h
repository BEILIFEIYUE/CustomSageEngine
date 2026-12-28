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
// RA3UnpauseSpecialPowerUpgrade.h -- SAGE 2.0 UnpauseSpecialPowerUpgrade
// (CC3 1.9: 0x5DD3E8 when upgrade arrives, 0x5DD452 when upgrade is removed).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3UpgradeModule.h"

class RA3SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class RA3UnpauseSpecialPowerUpgradeModuleData : public RA3UpgradeModuleData
{
public:
	const RA3SpecialPowerTemplate *m_specialPower = nullptr;
	Bool m_obeyRecharge = FALSE;	///< ObeyRechageOnTrigger: charges on from where it was; else ready at once

	static void buildFieldParse( MultiIniFieldParse &p );
	static void parseSpecialPower( INI *ini, void *instance, void *store, const void *userData );
};

//-------------------------------------------------------------------------------------------------
class RA3UnpauseSpecialPowerUpgrade : public RA3UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnpauseSpecialPowerUpgrade, "RA3UnpauseSpecialPowerUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3UnpauseSpecialPowerUpgrade, RA3UnpauseSpecialPowerUpgradeModuleData )

public:
	RA3UnpauseSpecialPowerUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	virtual void undoUpgrade() override;

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return false; }
};
