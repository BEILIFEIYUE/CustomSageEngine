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
// RA3DynamicsUpdate.h -- 1:1 module for DynamicsUpdate.xsd
// (retail DynamicsUpdate ctor 0x008E4770, hash 0x155A87BB).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class RA3DynamicsUpdateModuleData : public UpdateModuleData
{
public:
	Int m_motion = 0;
	Int m_collision = 0;
	Int m_intuitiveCollision = 0;
	Int m_contactTag = 0;
	Int m_drawPriority = 0;
	Bool m_hasVolume = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3DynamicsUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3DynamicsUpdate, "RA3DynamicsUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3DynamicsUpdate, RA3DynamicsUpdateModuleData )

public:
	RA3DynamicsUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3DynamicsUpdate *of( const Object *obj );

	virtual UpdateSleepTime update() override;
};
