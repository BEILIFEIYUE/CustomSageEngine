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
// CC3StealthDetectorUpdate.h -- Command & Conquer 3 1.9 StealthDetectorUpdate
// (0x602AD6 ctor, 0x62404B update, UpgradeMux TriggeredBy / RequiredUpgrade).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3StealthDetectorUpdate.h"

//-------------------------------------------------------------------------------------------------
class CC3StealthDetectorUpdate : public RA3StealthDetectorUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3StealthDetectorUpdate, "CC3StealthDetectorUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(CC3StealthDetectorUpdate, RA3StealthDetectorUpdateModuleData)

public:
	CC3StealthDetectorUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration
};
