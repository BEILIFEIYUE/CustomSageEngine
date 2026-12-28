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
// CC3DistributedMoney.h -- Command & Conquer 3 1.9 DistributedMoneyBehavior
// (0x66E36F, 0x5CEEC5, 0x5BFE41, 0x5CEE76, 0x5CEF0A), derived from RA3DistributedMoney.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3DistributedMoney.h"

using CC3DistributedMoneyModuleData = RA3DistributedMoneyModuleData;

//-------------------------------------------------------------------------------------------------
class CC3DistributedMoney : public RA3DistributedMoney
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3DistributedMoney, "CC3DistributedMoney")
	MAKE_CC3_MODULE_MACRO(CC3DistributedMoney)

public:
	CC3DistributedMoney(Thing *thing, const ModuleData *moduleData);

	static CC3DistributedMoney *of(const Object *obj);
};
