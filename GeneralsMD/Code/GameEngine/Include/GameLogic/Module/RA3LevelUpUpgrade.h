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

#pragma once

#include "Common/DisabledTypes.h"
#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/RA3UpgradeModule.h"

#include <vector>

class Player;

//-------------------------------------------------------------------------------------------------
class RA3LevelUpUpgradeModuleData : public RA3UpgradeModuleData
{
public:
	Int m_levelsToGain;
	Int m_levelCap;

	RA3LevelUpUpgradeModuleData() : m_levelsToGain(1), m_levelCap(4) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3LevelUpUpgrade : public RA3UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LevelUpUpgrade, "RA3LevelUpUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3LevelUpUpgrade, RA3LevelUpUpgradeModuleData );

public:
	RA3LevelUpUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	virtual Bool wouldUpgrade(const RA3UpgradeMaskType &keyMask) const override;

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return false; }
};
