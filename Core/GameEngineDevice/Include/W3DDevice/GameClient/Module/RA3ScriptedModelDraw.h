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
// RA3ScriptedModelDraw -- 1:1 module for ScriptedModelDraw.xsd (retail W3DScriptedModelDraw 0x00911A40)
//-------------------------------------------------------------------------------------------------
class RA3ScriptedModelDrawModuleData : public RA3ModelDrawModuleData
{
public:
	RA3ScriptedModelDrawModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3ScriptedModelDraw : public RA3ModelDraw
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ScriptedModelDraw, "RA3ScriptedModelDraw" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ScriptedModelDraw, RA3ScriptedModelDrawModuleData )

public:
	RA3ScriptedModelDraw( Thing *thing, const ModuleData *moduleData );
};
