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
// CC3BuildingBehavior.h -- Command & Conquer 3 1.9 BuildingBehavior (0x5CE9AA,
// E1/E2) derived from RA3BuildingBehavior.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3BuildingBehavior.h"

//-------------------------------------------------------------------------------------------------
class CC3BuildingBehavior : public RA3BuildingBehavior
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3BuildingBehavior, "CC3BuildingBehavior" )
	MAKE_CC3_MODULE_MACRO( CC3BuildingBehavior )

public:
	CC3BuildingBehavior( Thing *thing, const ModuleData *moduleData );

	virtual UpdateSleepTime update() override;
};
