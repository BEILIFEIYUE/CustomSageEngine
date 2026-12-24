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

// CC3RadarJamSpecialPower.h -- Command & Conquer 3's RadarJamSpecialPower (1.9: 631225: Nod's radar jamming missile). As Red Alert 3's

#pragma once

#include "GameLogic/Module/RA3RadarJamSpecialPower.h"

//-------------------------------------------------------------------------------------------------
class CC3RadarJamSpecialPower : public RA3RadarJamSpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3RadarJamSpecialPower, "CC3RadarJamSpecialPower" )
	MAKE_CC3_MODULE_MACRO( CC3RadarJamSpecialPower )

public:
	CC3RadarJamSpecialPower( Thing *thing, const ModuleData *moduleData ) : RA3RadarJamSpecialPower( thing, moduleData ) { }
	// virtual destructor prototype provided by memory pool declaration
};
inline CC3RadarJamSpecialPower::~CC3RadarJamSpecialPower() { }
