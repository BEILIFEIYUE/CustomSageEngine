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
// CC3HealContain.h -- Command & Conquer 3 1.9 HealContain (0x66E993, 0x5FBE70,
// 0x5FBD45, 0x62E720), derived from RA3HealContain with squad replenishment.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3HealContain.h"

//-------------------------------------------------------------------------------------------------
class CC3HealContain : public RA3HealContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3HealContain, "CC3HealContain")
	MAKE_CC3_MODULE_MACRO(CC3HealContain)

public:
	CC3HealContain(Thing *thing, const ModuleData *moduleData);

	virtual void exitObjectViaDoor(Object *exitObj, ExitDoorType exitDoor) override;

protected:
	virtual Bool needsHealing(const Object *obj) const override;
	virtual Bool tryHealRider(Object *rider, UnsignedInt requiredFrames, UnsignedInt now) override;
};
