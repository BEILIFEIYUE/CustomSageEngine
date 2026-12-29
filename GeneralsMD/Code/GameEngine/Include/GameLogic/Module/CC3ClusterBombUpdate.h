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
// CC3ClusterBombUpdate.h -- Command & Conquer 3 1.9 ClusterBombUpdate
// (0x66F58A, 0x64344D, 0x6434D0, 0x655D74, 0x64CD12, 0x61FB1C), derived from
// RA3ClusterBombUpdate.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3ClusterBombUpdate.h"

//-------------------------------------------------------------------------------------------------
class CC3ClusterBombUpdate : public RA3ClusterBombUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3ClusterBombUpdate, "CC3ClusterBombUpdate")
	MAKE_CC3_MODULE_MACRO(CC3ClusterBombUpdate)

public:
	CC3ClusterBombUpdate(Thing *thing, const ModuleData *moduleData);
};
