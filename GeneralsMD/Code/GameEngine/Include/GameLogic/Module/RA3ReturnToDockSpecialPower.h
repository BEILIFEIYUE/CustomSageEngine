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

// RA3ReturnToDockSpecialPower.h -- a harvester's button: back to a refinery (ReturnToDockSpecialPower)
// With a load: to unload there; empty: to where it would dock. Red Alert 3 (1.12: 7C9EB0; none of its units has it): the
// refinery that made it; Command & Conquer 3's (CC3ReturnToDockSpecialPower): the best one.

#pragma once

#include "GameLogic/Module/RA3SpecialPowerModule.h"

//-------------------------------------------------------------------------------------------------
class RA3ReturnToDockSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ReturnToDockSpecialPower, "RA3ReturnToDockSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ReturnToDockSpecialPower, RA3SpecialPowerModuleData )

public:
	RA3ReturnToDockSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;

protected:
	/// the one to go to
	virtual Object *refinery( Bool empty ) const;
};
