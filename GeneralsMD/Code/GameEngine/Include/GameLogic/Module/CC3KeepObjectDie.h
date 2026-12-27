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
// CC3KeepObjectDie.h -- Command & Conquer 3 1.9 KeepObjectDie (0x5D39CE ctor,
// 0x609D71 onDie), derived from RA3KeepObjectDie.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3KeepObjectDie.h"

//-------------------------------------------------------------------------------------------------
class CC3KeepObjectDie : public RA3KeepObjectDie
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3KeepObjectDie, "CC3KeepObjectDie")
	MAKE_CC3_MODULE_MACRO(CC3KeepObjectDie)

public:
	CC3KeepObjectDie(Thing *thing, const ModuleData *moduleData);
};
