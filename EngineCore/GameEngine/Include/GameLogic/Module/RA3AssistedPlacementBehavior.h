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
// RA3AssistedPlacementBehavior.h -- Standalone 1:1 RA3 AssistedPlacementBehavior
// (retail ctor 0x006E0570, sizeof=16, refineries).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/INI.h"
#include "GameLogic/Module/BehaviorModule.h"

class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3AssistedPlacementBehaviorModuleData : public BehaviorModuleData
{
public:
	UnsignedInt m_placementHintFlags = 0; ///< bit i for NONE, FACING_TOWARDS, FACING_AWAY, ALLOW_SHROUDED
	Real m_snappingDistance = 0.0f;
	AsciiString m_requirementFilter;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseHintFlags(INI *ini, void *instance, void *store, const void *userData);
	static void parseRest(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3AssistedPlacementBehavior : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AssistedPlacementBehavior, "RA3AssistedPlacementBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3AssistedPlacementBehavior, RA3AssistedPlacementBehaviorModuleData )

public:
	RA3AssistedPlacementBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static const RA3AssistedPlacementBehaviorModuleData *dataOf( const ThingTemplate *t );
	static RA3AssistedPlacementBehavior *of( Object *obj );
	static const RA3AssistedPlacementBehavior *of( const Object *obj );
};
