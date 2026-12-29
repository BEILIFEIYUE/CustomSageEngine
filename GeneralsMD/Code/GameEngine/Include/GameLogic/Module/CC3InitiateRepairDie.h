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
// CC3InitiateRepairDie.h -- Command & Conquer 3 1.9 InitiateRepairDie
// (0x67082B ctor, 0x6012AC onDie, 0x634454 update), derived from RA3InitiateRepairDie.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3InitiateRepairDie.h"

//-------------------------------------------------------------------------------------------------
class CC3InitiateRepairDie : public RA3InitiateRepairDie
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3InitiateRepairDie, "CC3InitiateRepairDie")
	MAKE_CC3_MODULE_MACRO(CC3InitiateRepairDie)

public:
	CC3InitiateRepairDie(Thing *thing, const ModuleData *moduleData);
};
