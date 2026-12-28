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
// CC3TiberiumFieldBehavior.h -- Command & Conquer 3 1.9 TiberiumFieldBehavior
// (0x652574, 0x65C67C, 0x61474A, 0x61480E, 0x5D134B), derived from RA3TiberiumFieldBehavior.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3TiberiumFieldBehavior.h"

using CC3TiberiumFieldBehaviorModuleData = RA3TiberiumFieldBehaviorModuleData;

//-------------------------------------------------------------------------------------------------
class CC3TiberiumFieldBehavior : public RA3TiberiumFieldBehavior
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3TiberiumFieldBehavior, "CC3TiberiumFieldBehavior")
	MAKE_CC3_MODULE_MACRO(CC3TiberiumFieldBehavior)

public:
	CC3TiberiumFieldBehavior(Thing *thing, const ModuleData *moduleData);

	static CC3TiberiumFieldBehavior *of(const Object *obj);
};
