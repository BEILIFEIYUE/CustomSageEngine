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

// CC3OCLSpecialPower.h -- Command & Conquer 3's OCLSpecialPower (1.9: 64A948): Red Alert 3's (RA3OCLSpecialPower), but a place
// on the map's edge goes to the nearest free one of its own path cells, 10 wide (6FF8D7, 6FDB04), not 20

#pragma once

#include "GameLogic/Module/RA3OCLSpecialPower.h"

//-------------------------------------------------------------------------------------------------
class CC3OCLSpecialPower : public RA3OCLSpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3OCLSpecialPower, "CC3OCLSpecialPower" )
	MAKE_CC3_MODULE_MACRO( CC3OCLSpecialPower )

public:
	CC3OCLSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

protected:
	virtual void snapEdgePlace( Coord3D *p ) const override;
};
