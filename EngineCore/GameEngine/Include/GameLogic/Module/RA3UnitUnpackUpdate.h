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

#include "GameLogic/Module/RA3StructureUnpackUpdate.h"

//-------------------------------------------------------------------------------------------------
// RA3UnitUnpackUpdate -- 1:1 module for UnitUnpackUpdate.xsd (RAU 0x00752720 / 0x0076F5A0)
//-------------------------------------------------------------------------------------------------
class RA3UnitUnpackUpdateModuleData : public RA3StructureUnpackUpdateModuleData
{
public:
	RA3UnitUnpackUpdateModuleData() { m_offsetHeightAboveWater = 5.0f; }
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3UnitUnpackUpdate : public RA3StructureUnpackUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UnitUnpackUpdate, "RA3UnitUnpackUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3UnitUnpackUpdate, RA3UnitUnpackUpdateModuleData )

public:
	RA3UnitUnpackUpdate( Thing *thing, const ModuleData *moduleData );

	virtual Bool isUnitUnpack() const override;
};
