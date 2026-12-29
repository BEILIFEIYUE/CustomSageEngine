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
// RA3LocomotorSetUpgrade.h -- Red Alert 3 1.12 LocomotorSetUpgrade (0x7E1740) /
// SAGE 2.0 base module for LocomotorSetUpgrade.xsd (decoupled from ZH).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3UpgradeModule.h"

//-------------------------------------------------------------------------------------------------
class RA3LocomotorSetUpgradeModuleData : public RA3UpgradeModuleData
{
public:
	Bool m_killLocomotorUpgrade = FALSE;

	RA3LocomotorSetUpgradeModuleData() = default;
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3LocomotorSetUpgrade : public RA3UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3LocomotorSetUpgrade, "RA3LocomotorSetUpgrade")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3LocomotorSetUpgrade, RA3LocomotorSetUpgradeModuleData)

public:
	RA3LocomotorSetUpgrade(Thing *thing, const ModuleData *moduleData);

	virtual void undoUpgrade() override;

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return FALSE; }
};
