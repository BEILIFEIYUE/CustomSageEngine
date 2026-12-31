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

// CC3OCLMonitorSpecialAbilityUpdate.h -- Command & Conquer 3's OCLMonitorSpecialAbilityUpdate (1.9: 6349A0, 64369B): the
// snipers' airstrike, the Planetary Assault Carrier's ion storm. As Red Alert 3's

#pragma once

#include "GameLogic/Module/RA3OCLMonitorSpecialAbilityUpdate.h"

//-------------------------------------------------------------------------------------------------
class CC3OCLMonitorSpecialAbilityUpdate : public RA3OCLMonitorSpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3OCLMonitorSpecialAbilityUpdate, "CC3OCLMonitorSpecialAbilityUpdate" )
	MAKE_CC3_MODULE_MACRO( CC3OCLMonitorSpecialAbilityUpdate )

public:
	CC3OCLMonitorSpecialAbilityUpdate( Thing *thing, const ModuleData *moduleData ) : RA3OCLMonitorSpecialAbilityUpdate( thing, moduleData ) { }
	// virtual destructor prototype provided by memory pool declaration
};
inline CC3OCLMonitorSpecialAbilityUpdate::~CC3OCLMonitorSpecialAbilityUpdate() { }
