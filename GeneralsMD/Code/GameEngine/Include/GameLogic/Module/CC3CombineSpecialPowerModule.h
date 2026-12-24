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

// CC3CombineSpecialPowerModule.h -- Command & Conquer 3: the buzzers join a vehicle, the vehicle sends them away
// (CombineSpecialPower 640CB0, UncombineSpecialPower 61AE58): Red Alert 3's, nothing of their own.

#pragma once

#include "GameLogic/Module/RA3CombineSpecialPower.h"

//-------------------------------------------------------------------------------------------------
class CC3CombineSpecialPowerModule : public RA3CombineSpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3CombineSpecialPowerModule, "CC3CombineSpecialPowerModule" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3CombineSpecialPowerModule, RA3SpecialPowerModuleData )

public:
	CC3CombineSpecialPowerModule( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration
};

//-------------------------------------------------------------------------------------------------
class CC3UncombineSpecialPowerModule : public RA3UncombineSpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3UncombineSpecialPowerModule, "CC3UncombineSpecialPowerModule" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3UncombineSpecialPowerModule, RA3SpecialPowerModuleData )

public:
	CC3UncombineSpecialPowerModule( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration
};
