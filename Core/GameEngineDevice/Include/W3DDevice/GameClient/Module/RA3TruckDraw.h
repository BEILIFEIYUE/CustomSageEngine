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

#include "W3DDevice/GameClient/Module/RA3ScriptedModelDraw.h"

//-------------------------------------------------------------------------------------------------
// RA3TruckDraw -- 1:1 module for TruckDraw.xsd (retail W3DTruckDraw 0x009123B0)
//-------------------------------------------------------------------------------------------------
class RA3TruckDrawModuleData : public RA3ScriptedModelDrawModuleData
{
public:
	RA3TruckDrawModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3TruckDraw : public RA3ScriptedModelDraw
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TruckDraw, "RA3TruckDraw" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TruckDraw, RA3TruckDrawModuleData )

public:
	RA3TruckDraw( Thing *thing, const ModuleData *moduleData );
};
