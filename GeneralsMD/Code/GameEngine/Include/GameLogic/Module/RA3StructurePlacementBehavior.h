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
// RA3StructurePlacementBehavior.h -- 1:1 module for StructurePlacementBehavior.xsd
// (retail StructurePlacementBehavior ctor 0x006E5990, hash 0xE9D1B7EB).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/BehaviorModule.h"

class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3StructurePlacementBehaviorModuleData : public BehaviorModuleData
{
public:
	struct RestrictedAreaShape
	{
		Int shape = 0;   ///< 0 none, 1 sphere, 2 cylinder, 3 box
		Real major = 0.0f;
		Real minor = 0.0f;
		Real height = 0.0f;
		Real x = 0.0f;
		Real y = 0.0f;
		Real z = 0.0f;
	};
	RestrictedAreaShape m_restrictedArea;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseRestrictedArea(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3StructurePlacementBehavior : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StructurePlacementBehavior, "RA3StructurePlacementBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StructurePlacementBehavior, RA3StructurePlacementBehaviorModuleData )

public:
	RA3StructurePlacementBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3StructurePlacementBehavior *of( const Object *obj );
	static const RA3StructurePlacementBehaviorModuleData *dataOf( const ThingTemplate *t );
};
