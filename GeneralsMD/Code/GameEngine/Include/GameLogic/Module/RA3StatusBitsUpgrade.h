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
class RA3StatusBitsUpgradeModuleData : public RA3UpgradeModuleData
{
public:
	std::vector<AsciiString> m_statusToSet;
	std::vector<AsciiString> m_statusToClear;
	Bool m_applyToContained = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3StatusBitsUpgrade : public RA3UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StatusBitsUpgrade, "RA3StatusBitsUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StatusBitsUpgrade, RA3StatusBitsUpgradeModuleData );

public:
	RA3StatusBitsUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	/// sets or clears a status by Red Alert 3's name (a weapon set flag RA3_<name>, else the engine's status)
	static void setStatus(Object *obj, const AsciiString &name, Bool on);
	/// (rules 4, E104 UG-4: 79B140, E1) StatusToSet cleared, then StatusToClear set
	virtual void undoUpgrade() override;

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return false; }
};
