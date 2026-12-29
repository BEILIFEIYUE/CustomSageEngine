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
// CC3CaptureBehavior.h -- Command & Conquer 3 1.9 CaptureBehavior
// (0x66E2D9 create, 0x5BFCCD xfer, 0x651997 onCapture), derived from RA3CaptureBehavior.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3CaptureBehavior.h"

using CC3CaptureBehaviorModuleData = RA3CaptureBehaviorModuleData;

//-------------------------------------------------------------------------------------------------
class CC3CaptureBehavior : public RA3CaptureBehavior
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3CaptureBehavior, "CC3CaptureBehavior")
	MAKE_CC3_MODULE_MACRO(CC3CaptureBehavior)

public:
	CC3CaptureBehavior(Thing *thing, const ModuleData *moduleData);
};
