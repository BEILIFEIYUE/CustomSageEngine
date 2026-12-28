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

// CC3SpecialPowerDispatchSpecialPower.h -- Command & Conquer 3 / Kane's Wrath
// SAGE 2.0 derived SpecialPowerDispatchSpecialPower over RA3SpecialPowerDispatchSpecialPower.

#pragma once

#include "GameLogic/Module/RA3SpecialPowerDispatchSpecialPower.h"

using CC3SpecialPowerDispatchSpecialPowerModuleData = RA3SpecialPowerDispatchSpecialPowerModuleData;

//-------------------------------------------------------------------------------------------------
class CC3SpecialPowerDispatchSpecialPower : public RA3SpecialPowerDispatchSpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3SpecialPowerDispatchSpecialPower, "CC3SpecialPowerDispatchSpecialPower" )
	MAKE_CC3_MODULE_MACRO( CC3SpecialPowerDispatchSpecialPower )

public:
	CC3SpecialPowerDispatchSpecialPower( Thing *thing, const ModuleData *moduleData );
};
