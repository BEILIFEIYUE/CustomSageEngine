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

#pragma once

#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
// RA3StreamStateModule -- 1:1 module for StreamStateModule.xsd (retail 0x006E5730)
//-------------------------------------------------------------------------------------------------
class RA3StreamStateModuleData : public UpdateModuleData
{
public:
	Int m_streamId = 0;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3StreamStateModule : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StreamStateModule, "RA3StreamStateModule" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StreamStateModule, RA3StreamStateModuleData )

public:
	RA3StreamStateModule( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	Int getStreamId() const { return getRA3StreamStateModuleData()->m_streamId; }
	virtual UpdateSleepTime update() override { return UPDATE_SLEEP_FOREVER; }
};
