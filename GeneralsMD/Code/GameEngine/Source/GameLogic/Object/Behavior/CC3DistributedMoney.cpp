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
// CC3DistributedMoney.cpp -- Command & Conquer 3 1.9 DistributedMoneyBehavior
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/CC3DistributedMoney.h"

//-------------------------------------------------------------------------------------------------
CC3DistributedMoney::CC3DistributedMoney(Thing *thing, const ModuleData *moduleData)
	: RA3DistributedMoney(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
CC3DistributedMoney::~CC3DistributedMoney()
{
}

//-------------------------------------------------------------------------------------------------
CC3DistributedMoney *CC3DistributedMoney::of(const Object *obj)
{
	return dynamic_cast<CC3DistributedMoney *>(RA3DistributedMoney::of(obj));
}
