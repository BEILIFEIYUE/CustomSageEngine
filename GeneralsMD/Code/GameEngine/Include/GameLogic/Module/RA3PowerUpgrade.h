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
// RA3PowerUpgrade.h -- 1:1 Red Alert 3 module for PowerUpgrade.xsd
// (completely decoupled from Zero Hour PowerPlantUpgrade).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3UpgradeModule.h"

class Thing;
class Player;

//-------------------------------------------------------------------------------------------------
class RA3PowerUpgradeModuleData : public RA3UpgradeModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p)
	{
		RA3UpgradeModuleData::buildFieldParse(p);
	}
};

//-------------------------------------------------------------------------------------------------
class RA3PowerUpgrade : public RA3UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3PowerUpgrade, "RA3PowerUpgrade")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3PowerUpgrade, RA3PowerUpgradeModuleData)

public:
	RA3PowerUpgrade(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype defined by MemoryPoolObject

	virtual void onDelete() override;
	virtual void onCapture(Player *oldOwner, Player *newOwner) override;
	virtual void undoUpgrade() override;

protected:
	void passBonus(Player *from, Player *to);
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return FALSE; }
};
