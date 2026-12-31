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
// CC3HordeContain.h -- Command & Conquer 3 / Kane's Wrath SAGE 2.0 derived
// squad container and member modules over RA3HordeContain / RA3HordeMemberUpdate.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3HordeContain.h"

using CC3HordeContainModuleData = RA3HordeContainModuleData;
using CC3HordeMemberUpdateModuleData = RA3HordeMemberUpdateModuleData;

//-------------------------------------------------------------------------------------------------
class CC3HordeContain : public RA3HordeContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3HordeContain, "CC3HordeContain" )
	MAKE_CC3_MODULE_MACRO( CC3HordeContain )

public:
	CC3HordeContain( Thing *thing, const ModuleData *moduleData );
};

//-------------------------------------------------------------------------------------------------
class CC3HordeMemberUpdate : public RA3HordeMemberUpdate
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3HordeMemberUpdate, "CC3HordeMemberUpdate" )
	MAKE_CC3_MODULE_MACRO( CC3HordeMemberUpdate )

public:
	CC3HordeMemberUpdate( Thing *thing, const ModuleData *moduleData );
};
