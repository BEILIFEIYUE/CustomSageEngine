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
// RA3LUAEventListBehavior.h -- 1:1 module for LUAEventList.xsd
// (retail LUAEventListBehavior ctor 0x006E3920, hash 0xFA6AC8B6).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/BehaviorModule.h"

//-------------------------------------------------------------------------------------------------
class RA3LUAEventListBehaviorModuleData : public BehaviorModuleData
{
public:
	AsciiString m_eventListName;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3LUAEventListBehavior : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LUAEventListBehavior, "RA3LUAEventListBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3LUAEventListBehavior, RA3LUAEventListBehaviorModuleData )

public:
	RA3LUAEventListBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	const AsciiString &getEventListName() const { return getRA3LUAEventListBehaviorModuleData()->m_eventListName; }
};
