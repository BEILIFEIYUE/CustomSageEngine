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
// RA3ModelConditionUpgrade.h -- Red Alert 3's ModelConditionUpgrade (1:1 per
// XML <ModelConditionUpgrade>, holding full AddConditionFlags and
// RemoveConditionFlags bitsets in one instance, matching retail 0x00712310).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/ModelState.h"
#include "GameLogic/Module/RA3UpgradeModule.h"

//-------------------------------------------------------------------------------------------------
class RA3ModelConditionUpgradeModuleData : public RA3UpgradeModuleData
{
public:
	ModelConditionFlags m_addFlags;
	ModelConditionFlags m_removeFlags;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ModelConditionUpgrade : public RA3UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ModelConditionUpgrade, "RA3ModelConditionUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ModelConditionUpgrade, RA3ModelConditionUpgradeModuleData )

public:
	RA3ModelConditionUpgrade( Thing *thing, const ModuleData *moduleData );

	virtual void undoUpgrade() override;

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return FALSE; }
};
