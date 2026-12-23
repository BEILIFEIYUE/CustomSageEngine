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
// RA3SpecialPowerAssistResponseBehavior.h -- 1:1 module for
// SpecialPowerAssistResponseBehavior in AssistResponseBehavior.xsd
// (retail SpecialPowerAssistResponseBehavior ctor 0x006E0830, hash 0xC82CB0CC).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/BehaviorModule.h"
#include <vector>

class RA3SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class RA3SpecialPowerAssistResponseBehaviorModuleData : public BehaviorModuleData
{
public:
	const RA3SpecialPowerTemplate *m_specialPowerTemplate = nullptr;
	std::vector<AsciiString> m_assistStatus;

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseAssistStatus(INI *ini, void *instance, void *store, const void *userData);
};

//-------------------------------------------------------------------------------------------------
class RA3SpecialPowerAssistResponseBehavior : public BehaviorModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SpecialPowerAssistResponseBehavior, "RA3SpecialPowerAssistResponseBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SpecialPowerAssistResponseBehavior, RA3SpecialPowerAssistResponseBehaviorModuleData )

public:
	RA3SpecialPowerAssistResponseBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3SpecialPowerAssistResponseBehavior *of( const Object *obj );
};
