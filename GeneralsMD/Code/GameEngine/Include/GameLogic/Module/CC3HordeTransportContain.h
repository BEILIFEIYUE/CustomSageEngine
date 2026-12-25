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

// CC3HordeTransportContain.h -- Command & Conquer 3, Kane's Wrath: a transport that takes infantry squads (HordeTransportContain:
// the GDI APC, the Ox and Nod transports; 1.9: vtables A9972C, A9948C): Red Alert 3's (RA3HordeContainers.h), and
//   - who may get out, and where (5D323E): anyone while it is in the air, else where the rider's own way of moving can stand;
//   - it takes whoever runs into it in the air too (617B63: no test of it).

#pragma once

#include "GameLogic/Module/RA3HordeContainers.h"

//-------------------------------------------------------------------------------------------------
/** its module name key stays RA3HordeTransportContain's */
class CC3HordeTransportContain : public RA3HordeTransportContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3HordeTransportContain, "CC3HordeTransportContain" )
	MAKE_CC3_MODULE_MACRO( CC3HordeTransportContain )

public:
	CC3HordeTransportContain( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

protected:
	virtual Bool isSpecificRiderFreeToExit( Object *obj ) override;
	virtual Bool takesWhileFlying() const override { return TRUE; }
};
