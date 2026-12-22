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
// RA3AssistedPlacementInfoBehavior.h -- Standalone 1:1 RA3 AssistedPlacementInfoBehavior
// (retail ctor 0x006E06D0, sizeof=16, ore nodes).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "Common/INI.h"
#include "GameLogic/Module/BehaviorModule.h"

#include <vector>

class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3AssistedPlacementInfoBehaviorModuleData : public BehaviorModuleData
{
public:
	struct HintObject
	{
		AsciiString displayObject;
		Real opacity = 1.0f;
		Bool shaders = FALSE;
		AsciiString playerTemplate;
		AsciiString filter;
	};
	struct Restriction
	{
		Bool set = FALSE;
		Real radius = 0.0f;
		AsciiString filter;
	};

	Coord3D m_suggestedOffset = { 0.0f, 0.0f, 0.0f };
	Bool m_allowShrouded = TRUE;
	Restriction m_restriction;
	std::vector<HintObject> m_hints;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseHintObject(INI *ini, void *instance, void *store, const void *userData);
	static void parseRestriction(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3AssistedPlacementInfoBehavior : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AssistedPlacementInfoBehavior, "RA3AssistedPlacementInfoBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3AssistedPlacementInfoBehavior, RA3AssistedPlacementInfoBehaviorModuleData )

public:
	RA3AssistedPlacementInfoBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static const RA3AssistedPlacementInfoBehaviorModuleData *dataOf( const ThingTemplate *t );
	static RA3AssistedPlacementInfoBehavior *of( Object *obj );
	static const RA3AssistedPlacementInfoBehavior *of( const Object *obj );
};
