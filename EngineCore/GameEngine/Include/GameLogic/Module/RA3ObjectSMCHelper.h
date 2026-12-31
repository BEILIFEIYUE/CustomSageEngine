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
// RA3ObjectSMCHelper.h -- 1:1 module for ObjectSMCHelper.xsd
// (retail ObjectSMCHelper ctor 0x0071FB50, hash 0x7F72F242).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/ObjectHelper.h"

//-------------------------------------------------------------------------------------------------
class RA3ObjectSMCHelperModuleData : public UpdateModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ObjectSMCHelper : public ObjectHelper
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ObjectSMCHelper, "RA3ObjectSMCHelper" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ObjectSMCHelper, RA3ObjectSMCHelperModuleData )

public:
	RA3ObjectSMCHelper( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;
};
