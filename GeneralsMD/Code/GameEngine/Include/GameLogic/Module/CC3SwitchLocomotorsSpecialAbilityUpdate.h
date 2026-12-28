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
// CC3SwitchLocomotorsSpecialAbilityUpdate.h -- Command & Conquer 3 1.9
// SwitchLocomotorsSpecialAbilityUpdate (0x66FECB, 0x6411DE, 0x631CA4,
// 0x631D39, 0x631D60), derived from RA3SwitchLocomotorsSpecialAbilityUpdate.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3SwitchLocomotorsSpecialAbilityUpdate.h"

//-------------------------------------------------------------------------------------------------
class CC3SwitchLocomotorsSpecialAbilityUpdate : public RA3SwitchLocomotorsSpecialAbilityUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(CC3SwitchLocomotorsSpecialAbilityUpdate, "CC3SwitchLocomotorsSpecialAbilityUpdate")
	MAKE_CC3_MODULE_MACRO(CC3SwitchLocomotorsSpecialAbilityUpdate)

public:
	CC3SwitchLocomotorsSpecialAbilityUpdate(Thing *thing, const ModuleData *moduleData);
};
