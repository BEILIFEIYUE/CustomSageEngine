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

// CC3ReturnToDockSpecialPower.h -- Command & Conquer 3's harvesters: back to a refinery (1.9: 63150E): the one it would
// take its load to (49F69C), an empty one too

#pragma once

#include "GameLogic/Module/RA3ReturnToDockSpecialPower.h"

//-------------------------------------------------------------------------------------------------
class CC3ReturnToDockSpecialPower : public RA3ReturnToDockSpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3ReturnToDockSpecialPower, "CC3ReturnToDockSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3ReturnToDockSpecialPower, RA3SpecialPowerModuleData )

public:
	CC3ReturnToDockSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

protected:
	virtual Object *refinery( Bool empty ) const override;
};
