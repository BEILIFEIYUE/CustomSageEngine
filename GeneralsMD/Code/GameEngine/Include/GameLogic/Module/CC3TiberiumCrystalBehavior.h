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
// CC3TiberiumCrystalBehavior.h -- Command & Conquer 3 1.9 TiberiumCrystalBehavior
// (0x6716A7, 0x5E3E84, 0x5F8336, 0x65C64C, 0x5F83C8), derived from RA3TiberiumCrystalBehavior.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3TiberiumCrystalBehavior.h"

using CC3TiberiumCrystalBehaviorModuleData = RA3TiberiumCrystalBehaviorModuleData;

//-------------------------------------------------------------------------------------------------
class CC3TiberiumCrystalBehavior : public RA3TiberiumCrystalBehavior
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3TiberiumCrystalBehavior, "CC3TiberiumCrystalBehavior")
	MAKE_CC3_MODULE_MACRO(CC3TiberiumCrystalBehavior)

public:
	CC3TiberiumCrystalBehavior(Thing *thing, const ModuleData *moduleData);

	static CC3TiberiumCrystalBehavior *of(const Object *obj);
};
