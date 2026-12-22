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
// RA3StoreTemplateIDBehavior.h -- 1:1 module for StoreTemplateIDBehavior.xsd
// (retail StoreTemplateIDBehavior ctor 0x00705540, hash 0x50B8001C).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/BehaviorModule.h"

class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3StoreTemplateIDBehaviorModuleData : public BehaviorModuleData
{
public:
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3StoreTemplateIDBehavior : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StoreTemplateIDBehavior, "RA3StoreTemplateIDBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StoreTemplateIDBehavior, RA3StoreTemplateIDBehaviorModuleData )

public:
	RA3StoreTemplateIDBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3StoreTemplateIDBehavior *of( const Object *obj );
	static Bool hasModule( const ThingTemplate *t );
};
