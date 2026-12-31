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

#include "W3DDevice/GameClient/Module/RA3LaserDraw.h"

//-------------------------------------------------------------------------------------------------
// RA3StreamDraw -- 1:1 module for StreamDraw.xsd (retail W3DStreamDraw 0x008EF8D0)
//-------------------------------------------------------------------------------------------------
class RA3StreamDrawModuleData : public RA3ModelDrawModuleData
{
public:
	RA3StreamDrawModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3StreamDraw : public RA3LaserDraw
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StreamDraw, "RA3StreamDraw" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StreamDraw, RA3StreamDrawModuleData )

public:
	RA3StreamDraw( Thing *thing, const ModuleData *moduleData );
};
