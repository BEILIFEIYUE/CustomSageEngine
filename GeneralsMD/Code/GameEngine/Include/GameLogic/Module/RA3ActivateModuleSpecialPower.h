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
// RA3ActivateModuleSpecialPower.h -- 1:1 module for ActivateModuleSpecialPower.xsd
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3SpecialPowerModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3ActivateModuleSpecialPowerModuleData : public RA3SpecialPowerModuleData
{
public:
	struct ActivateModuleEntry
	{
		AsciiString moduleId;
		Bool deactivate = FALSE;
	};

	std::vector<ActivateModuleEntry> m_modules;

	RA3ActivateModuleSpecialPowerModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ActivateModuleSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ActivateModuleSpecialPower, "RA3ActivateModuleSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ActivateModuleSpecialPower, RA3ActivateModuleSpecialPowerModuleData )

public:
	RA3ActivateModuleSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

protected:
	virtual void onTriggerSpecialPower( const Coord3D *location ) override;
};
