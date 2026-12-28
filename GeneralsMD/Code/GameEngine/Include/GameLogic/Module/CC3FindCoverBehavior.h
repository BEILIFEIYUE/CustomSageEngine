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
// CC3FindCoverBehavior.h -- Command & Conquer 3 1.9 FindCoverBehavior
// (0x66E8E5 create, 0x5CEFF6 xfer, 0x612F68 update, 0x5F68FB enterCover,
// 0x5F697B exitCover), derived from RA3FindCoverBehavior.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3FindCoverBehavior.h"

using CC3FindCoverBehaviorModuleData = RA3FindCoverBehaviorModuleData;

//-------------------------------------------------------------------------------------------------
class CC3FindCoverBehavior : public RA3FindCoverBehavior
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3FindCoverBehavior, "CC3FindCoverBehavior")
	MAKE_CC3_MODULE_MACRO(CC3FindCoverBehavior)

public:
	CC3FindCoverBehavior(Thing *thing, const ModuleData *moduleData);
};
