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

#include "W3DDevice/GameClient/Module/RA3ModelDraw.h"

//-------------------------------------------------------------------------------------------------
// RA3PropDraw -- 1:1 module for PropDraw.xsd (retail W3DPropDraw 0x008EDB80)
//-------------------------------------------------------------------------------------------------
class RA3PropDrawModuleData : public RA3ModelDrawModuleData
{
public:
	RA3PropDrawModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3PropDraw : public RA3ModelDraw
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3PropDraw, "RA3PropDraw" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3PropDraw, RA3PropDrawModuleData )

public:
	RA3PropDraw( Thing *thing, const ModuleData *moduleData );
};
