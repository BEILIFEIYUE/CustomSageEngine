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

// ---------------------------------------------------------------------------
// CC3RestrictSpecialPowerBehavior.h -- Command & Conquer 3 1.9
// AreaRestrictSpecialPowerBehavior (0x66E915, 0x5BF90F) and
// RestrictSpecialPowerBehavior (0x66E8FD, 0x5E38E7, 0x5D04B3, 0x5D058E,
// 0x5D05EA), derived from RA3AreaRestrictSpecialPowerBehavior and
// RA3RestrictSpecialPowerBehavior.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3RestrictSpecialPowerBehavior.h"

//-------------------------------------------------------------------------------------------------
class CC3AreaRestrictSpecialPowerBehavior : public RA3AreaRestrictSpecialPowerBehavior
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3AreaRestrictSpecialPowerBehavior, "CC3AreaRestrictSpecialPowerBehavior")
	MAKE_CC3_MODULE_MACRO(CC3AreaRestrictSpecialPowerBehavior)

public:
	CC3AreaRestrictSpecialPowerBehavior(Thing *thing, const ModuleData *moduleData);
};

//-------------------------------------------------------------------------------------------------
class CC3RestrictSpecialPowerBehavior : public RA3RestrictSpecialPowerBehavior
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3RestrictSpecialPowerBehavior, "CC3RestrictSpecialPowerBehavior")
	MAKE_CC3_MODULE_MACRO(CC3RestrictSpecialPowerBehavior)

public:
	CC3RestrictSpecialPowerBehavior(Thing *thing, const ModuleData *moduleData);
};
