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

// CC3TemporaryOwnerSpecialPowerModule.h -- Command & Conquer 3: mind control (TemporaryOwnerSpecialPower; 1.9: 6664DE,
// released 660B84, told of another's taking it 5C3E0E). Red Alert 3's (RA3TemporaryOwnerSpecialPower), which has a
// SlaveStatus more (Command & Conquer 3's data has none); what is the game's own goes here.

#pragma once

#include "GameLogic/Module/RA3TemporaryOwnerSpecialPower.h"

//-------------------------------------------------------------------------------------------------
class CC3TemporaryOwnerSpecialPowerModule : public RA3TemporaryOwnerSpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3TemporaryOwnerSpecialPowerModule, "CC3TemporaryOwnerSpecialPowerModule" )
	MAKE_CC3_MODULE_MACRO( CC3TemporaryOwnerSpecialPowerModule )

public:
	CC3TemporaryOwnerSpecialPowerModule( Thing *thing, const ModuleData *moduleData );

protected:
	/// (7A9B37) only when one of the two is dead
	virtual Bool hidesConnectionLine() const override { return FALSE; }
};
