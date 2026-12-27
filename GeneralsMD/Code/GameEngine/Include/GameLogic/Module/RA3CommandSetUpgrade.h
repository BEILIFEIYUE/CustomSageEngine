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
// RA3CommandSetUpgrade.h -- 1:1 Red Alert 3 module for CommandSetUpgrade.xsd
// (completely decoupled from Zero Hour CommandSetUpgrade).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3UpgradeModule.h"

//-------------------------------------------------------------------------------------------------
class RA3CommandSetUpgradeModuleData : public RA3UpgradeModuleData
{
public:
	AsciiString m_newCommandSet;

	RA3CommandSetUpgradeModuleData() {}

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3CommandSetUpgrade : public RA3UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3CommandSetUpgrade, "RA3CommandSetUpgrade")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3CommandSetUpgrade, RA3CommandSetUpgradeModuleData)

public:
	RA3CommandSetUpgrade(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype defined by MemoryPoolObject

	virtual void undoUpgrade() override;
	virtual void lookAgain(const RA3UpgradeMaskType &held) override;

protected:
	void setOverride(const AsciiString &commandSet);
	virtual void upgradeImplementation() override;
	virtual Bool undoneOnlyIfDone() const override { return RA3UpgradeMuxData::ownTakeBack(); }
	virtual Bool isSubObjectsUpgrade() override { return FALSE; }
};
