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
// RA3ReplaceDrawModuleBehavior.h -- 1:1 module for ReplaceDrawModuleBehavior.xsd
// (XML tag RenderStoredThingTemplate / ReplaceDrawModuleBehavior,
//  retail ReplaceDrawModuleBehavior ctor 0x006E4810, hash 0xB4C271D2).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/BehaviorModule.h"

class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3ReplaceDrawModuleBehaviorModuleData : public BehaviorModuleData
{
public:
	Bool m_consumeItem = TRUE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ReplaceDrawModuleBehavior : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ReplaceDrawModuleBehavior, "RA3ReplaceDrawModuleBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ReplaceDrawModuleBehavior, RA3ReplaceDrawModuleBehaviorModuleData )

public:
	RA3ReplaceDrawModuleBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3ReplaceDrawModuleBehavior *of( const Object *obj );
	static const RA3ReplaceDrawModuleBehaviorModuleData *dataOf( const ThingTemplate *t );
	static void applyOnBirth( Object *obj );
};
