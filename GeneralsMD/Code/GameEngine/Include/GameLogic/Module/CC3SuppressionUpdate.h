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
// CC3SuppressionUpdate.h -- Command & Conquer 3 1.9 SuppressionUpdate
// (0x670C33 create, 0x5C8882 xfer, 0x5EB6C9 update, 0x5DC737 applyForceMove,
// 0x5DC6D2 applySuppressed), derived from RA3SuppressionUpdate.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3SuppressionUpdate.h"

using CC3SuppressionUpdateModuleData = RA3SuppressionUpdateModuleData;

//-------------------------------------------------------------------------------------------------
class CC3SuppressionUpdate : public RA3SuppressionUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3SuppressionUpdate, "CC3SuppressionUpdate")
	MAKE_CC3_MODULE_MACRO(CC3SuppressionUpdate)

public:
	CC3SuppressionUpdate(Thing *thing, const ModuleData *moduleData);

	static CC3SuppressionUpdate *of(const Object *obj);
};
