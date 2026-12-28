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
// CC3SuppressionUpdate.cpp -- Command & Conquer 3 1.9 SuppressionUpdate (0x670C33, 0x5EB6C9)
// ---------------------------------------------------------------------------

#include "PreRTS.h"

#include "GameLogic/Module/CC3SuppressionUpdate.h"

//-------------------------------------------------------------------------------------------------
CC3SuppressionUpdate::CC3SuppressionUpdate(Thing *thing, const ModuleData *moduleData)
	: RA3SuppressionUpdate(thing, moduleData)
{
}

//-------------------------------------------------------------------------------------------------
CC3SuppressionUpdate::~CC3SuppressionUpdate()
{
}

//-------------------------------------------------------------------------------------------------
CC3SuppressionUpdate *CC3SuppressionUpdate::of(const Object *obj)
{
	return dynamic_cast<CC3SuppressionUpdate *>(RA3SuppressionUpdate::of(obj));
}
