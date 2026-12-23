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
// RA3DynamicsDraw -- 1:1 module for DynamicsDraw.xsd
// (retail W3DDynamicsDraw ctor 0x009125F0, hash 0x9BE6ADBB).
//-------------------------------------------------------------------------------------------------
class RA3DynamicsDrawModuleData : public RA3ModelDrawModuleData
{
public:
	Int m_collision = 0;
	Int m_intuitiveCollision = 0;
	Int m_drawPriority = 0;
	Int m_lodPriority = 0;
	Real m_explodiness = 0.0f;
	Real m_flingPerturbation = 0.0f;
	Bool m_initiallyActive = TRUE;

	RA3DynamicsDrawModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3DynamicsDraw : public RA3ModelDraw
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DynamicsDraw, "RA3DynamicsDraw" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3DynamicsDraw, RA3DynamicsDrawModuleData )

public:
	RA3DynamicsDraw( Thing *thing, const ModuleData *moduleData );
};
