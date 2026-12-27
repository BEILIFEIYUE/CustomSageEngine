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

// CC3HordeGarrisonContain.h -- Command & Conquer 3, Kane's Wrath: a building infantry squads garrison (HordeGarrisonContain: the
// civilian buildings, the bunkers, the foxhole; 1.9: vtables A9B2DC, A9B03C): Red Alert 3's (RA3HordeContainers.h), nothing of
// its own.

#pragma once

#include "GameLogic/Module/RA3HordeContainers.h"

//-------------------------------------------------------------------------------------------------
/** its module name key stays RA3HordeGarrisonContain's */
class CC3HordeGarrisonContain : public RA3HordeGarrisonContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3HordeGarrisonContain, "CC3HordeGarrisonContain" )
	MAKE_CC3_MODULE_MACRO( CC3HordeGarrisonContain )

public:
	CC3HordeGarrisonContain( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration
};
