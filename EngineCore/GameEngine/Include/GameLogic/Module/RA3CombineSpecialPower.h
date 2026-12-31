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

// RA3CombineSpecialPower.h -- a unit's power to join another one, and that one's to send it away
// (CombineSpecialPower, UncombineSpecialPower; Red Alert 3 1.12: 7362F0, 720C70, none of its units has them; the same in
// Command & Conquer 3 1.9: 640CB0, 61AE58: the buzzers on the Scrin's vehicles). Being joined is the AI's
// (RA3AIUpdateInterface::combineWith, state 81): these only start and end it.

#pragma once

#include "GameLogic/Module/RA3SpecialPowerModule.h"

//-------------------------------------------------------------------------------------------------
class RA3CombineSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3CombineSpecialPower, "RA3CombineSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3CombineSpecialPower, RA3SpecialPowerModuleData )

public:
	RA3CombineSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
};

//-------------------------------------------------------------------------------------------------
class RA3UncombineSpecialPower : public RA3SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3UncombineSpecialPower, "RA3UncombineSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3UncombineSpecialPower, RA3SpecialPowerModuleData )

public:
	RA3UncombineSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
};
