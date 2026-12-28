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
// CC3CombinedInfoModule.h -- Command & Conquer 3 1.9 CombinedInfoModule
// (0x5D35E0, 0x5C28E7, 0x5C2915), derived from RA3CombinedInfoModule.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3CombinedInfoModule.h"

//-------------------------------------------------------------------------------------------------
class CC3CombinedInfoModule : public RA3CombinedInfoModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3CombinedInfoModule, "CC3CombinedInfoModule")
	MAKE_CC3_MODULE_MACRO(CC3CombinedInfoModule)

public:
	CC3CombinedInfoModule(Thing *thing, const ModuleData *moduleData);
};
