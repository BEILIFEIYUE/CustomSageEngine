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

// CC3SupplyCenterCreate.h -- Command & Conquer 3: a refinery the players' harvesters know of (SupplyCenterCreate; 1.9: vtable
// A7B568, 5C2E4A): Red Alert 3's, nothing of its own.

#pragma once

#include "GameLogic/Module/RA3SupplyCenterCreate.h"

//-------------------------------------------------------------------------------------------------
/** its module name key stays RA3SupplyCenterCreate's */
class CC3SupplyCenterCreate : public RA3SupplyCenterCreate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3SupplyCenterCreate, "CC3SupplyCenterCreate" )
	MAKE_CC3_MODULE_MACRO( CC3SupplyCenterCreate )

public:
	CC3SupplyCenterCreate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration
};
