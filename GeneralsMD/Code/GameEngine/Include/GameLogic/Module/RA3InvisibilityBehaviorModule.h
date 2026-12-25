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
// RA3InvisibilityBehaviorModule.h -- 1:1 module for InvisibilityBehaviorModule.xsd
// (XML type InvisibilityBehavior, retail ctor 0x006E93C0, hash 0x054B09C4).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/BehaviorModule.h"

//-------------------------------------------------------------------------------------------------
class RA3InvisibilityBehaviorModuleData : public BehaviorModuleData
{
public:
	AsciiString m_invisibilityTemplateName;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3InvisibilityBehaviorModule : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3InvisibilityBehaviorModule, "RA3InvisibilityBehaviorModule" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3InvisibilityBehaviorModule, RA3InvisibilityBehaviorModuleData )

public:
	RA3InvisibilityBehaviorModule( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onObjectCreated() override;

	static RA3InvisibilityBehaviorModule *of( const Object *obj );
	const AsciiString &getInvisibilityTemplateName() const { return getRA3InvisibilityBehaviorModuleData()->m_invisibilityTemplateName; }
};
