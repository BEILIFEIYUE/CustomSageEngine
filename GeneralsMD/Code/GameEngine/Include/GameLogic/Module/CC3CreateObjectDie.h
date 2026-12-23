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

// CC3CreateObjectDie.h -- Command & Conquer 3: what it leaves when it dies (CreateObjectDie).
// Its parameters are Red Alert 3's of the same names (RA3CreateObjectDie); what is the game's own goes here.

#pragma once

#include "GameLogic/Module/RA3CreateObjectDie.h"

//-------------------------------------------------------------------------------------------------
class CC3CreateObjectDie : public RA3CreateObjectDie
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3CreateObjectDie, "CC3CreateObjectDie" )
	MAKE_CC3_MODULE_MACRO( CC3CreateObjectDie )

public:
	CC3CreateObjectDie( Thing *thing, const ModuleData *moduleData );
};
