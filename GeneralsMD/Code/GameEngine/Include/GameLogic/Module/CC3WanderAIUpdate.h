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
// CC3WanderAIUpdate.h -- Command & Conquer 3 1.9 WanderAIUpdate
// (0x670969, 0x66CA84), derived from RA3WanderAIUpdate.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3WanderAIUpdate.h"

//-------------------------------------------------------------------------------------------------
class CC3WanderAIUpdate : public RA3WanderAIUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3WanderAIUpdate, "CC3WanderAIUpdate")
	MAKE_CC3_MODULE_MACRO(CC3WanderAIUpdate)

public:
	CC3WanderAIUpdate(Thing *thing, const ModuleData *moduleData);
};
