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
// CC3ShroudCrateCollide.h -- Command & Conquer 3 1.9 ShroudCrateCollide
// (ShroudCrateCollide.xsd, Neutral/Crates/ShroudCrate.xml; IDA 0x671CC2 ctor,
// 0x5D1F9E executeCrateBehavior, 0x7FB820 / 0x7FEE61 revealMapForPlayer).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3CrateCollide.h"

class CC3ShroudCrateCollideModuleData : public RA3CrateCollideModuleData
{
public:
	CC3ShroudCrateCollideModuleData() = default;

	static void buildFieldParse(MultiIniFieldParse &p)
	{
		RA3CrateCollideModuleData::buildFieldParse(p);
	}
};

class CC3ShroudCrateCollide : public RA3CrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3ShroudCrateCollide, "CC3ShroudCrateCollide")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(CC3ShroudCrateCollide, CC3ShroudCrateCollideModuleData)

public:
	CC3ShroudCrateCollide(Thing *thing, const ModuleData *moduleData);

protected:
	virtual Bool executeCrateBehavior(Object *other) override;
};
