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
// CC3TiberiumGrowthModBehavior.h -- Command & Conquer 3 1.9
// TiberiumGrowthModBehavior (0x66F011, 0x5F89E8, 0x5F88EF, 0x5F8A35),
// derived from RA3TiberiumGrowthModBehavior.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3TiberiumGrowthModBehavior.h"

//-------------------------------------------------------------------------------------------------
class CC3TiberiumGrowthModBehavior : public RA3TiberiumGrowthModBehavior
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3TiberiumGrowthModBehavior, "CC3TiberiumGrowthModBehavior")
	MAKE_CC3_MODULE_MACRO(CC3TiberiumGrowthModBehavior)

public:
	CC3TiberiumGrowthModBehavior(Thing *thing, const ModuleData *moduleData);

protected:
	virtual void attachToNearestField() override;
	virtual void detachFromField() override;
};
