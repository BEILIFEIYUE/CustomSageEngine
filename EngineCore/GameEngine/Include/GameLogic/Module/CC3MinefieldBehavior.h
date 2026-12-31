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

// CC3MinefieldBehavior.h -- Command & Conquer 3: mines (MinefieldBehavior; 1.9: 65B482, 65B302, 65B669): Red Alert 3's,
// nothing of its own.

#pragma once

#include "GameLogic/Module/RA3MinefieldBehavior.h"

//-------------------------------------------------------------------------------------------------
/** its module name key stays RA3MinefieldBehavior's */
class CC3MinefieldBehavior : public RA3MinefieldBehavior
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3MinefieldBehavior, "CC3MinefieldBehavior" )
	MAKE_CC3_MODULE_MACRO( CC3MinefieldBehavior )

public:
	CC3MinefieldBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration
};
