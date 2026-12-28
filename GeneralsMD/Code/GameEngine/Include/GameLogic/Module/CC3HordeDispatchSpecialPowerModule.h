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

// CC3HordeDispatchSpecialPowerModule.h -- Command & Conquer 3 / Kane's Wrath
// SAGE 2.0 derived HordeDispatchSpecialPower over RA3HordeDispatchSpecialPower.

#pragma once

#include "GameLogic/Module/RA3HordeDispatchSpecialPower.h"

using CC3HordeDispatchSpecialPowerModuleData = RA3HordeDispatchSpecialPowerModuleData;

//-------------------------------------------------------------------------------------------------
class CC3HordeDispatchSpecialPowerModule : public RA3HordeDispatchSpecialPower
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3HordeDispatchSpecialPowerModule, "CC3HordeDispatchSpecialPowerModule" )
	MAKE_CC3_MODULE_MACRO( CC3HordeDispatchSpecialPowerModule )

public:
	CC3HordeDispatchSpecialPowerModule( Thing *thing, const ModuleData *moduleData );

	const CC3HordeDispatchSpecialPowerModuleData *getCC3HordeDispatchSpecialPowerModuleData() const
	{
		return static_cast<const CC3HordeDispatchSpecialPowerModuleData *>( getModuleData() );
	}

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
	virtual void doSpecialPowerAtLocation( const Coord3D *loc, Real angle, UnsignedInt commandOptions ) override;
};
