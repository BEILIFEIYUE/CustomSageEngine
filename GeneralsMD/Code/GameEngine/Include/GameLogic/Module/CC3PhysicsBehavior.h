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

// CC3PhysicsBehavior.h -- Command & Conquer 3: its physics (Physics).
// Its parameters are Red Alert 3's of the same names (RA3PhysicsBehavior); what is the game's own goes here.

#pragma once

#include "GameLogic/Module/RA3PhysicsBehavior.h"

//-------------------------------------------------------------------------------------------------
/// (PhysicsBehavior.xsd of Command & Conquer 3 and Kane's Wrath) lying 5 to 10 frames, getting up 5
class CC3PhysicsBehaviorModuleData : public RA3PhysicsBehaviorModuleData
{
public:
	CC3PhysicsBehaviorModuleData();
	static void buildFieldParse( MultiIniFieldParse &p ) { RA3PhysicsBehaviorModuleData::buildFieldParse( p ); }
};

//-------------------------------------------------------------------------------------------------
class CC3PhysicsBehavior : public RA3PhysicsBehavior
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3PhysicsBehavior, "CC3PhysicsBehavior" )
	MAKE_CC3_MODULE_MACRO( CC3PhysicsBehavior )
	MAKE_STANDARD_MODULE_DATA_MACRO_ABC( CC3PhysicsBehavior, CC3PhysicsBehaviorModuleData )

public:
	CC3PhysicsBehavior( Thing *thing, const ModuleData *moduleData );
};
