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
// RA3TimedOpacityUpdate.h -- 1:1 module for TimedOpacityUpdate.xsd
// (retail TimedOpacityUpdate ctor 0x006F7830, hash 0xFB57AB87).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class RA3TimedOpacityUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_moduleId;
	Real m_opacity = 0.5f;
	UnsignedInt m_durationFrames = 75;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3TimedOpacityUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TimedOpacityUpdate, "RA3TimedOpacityUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TimedOpacityUpdate, RA3TimedOpacityUpdateModuleData )

public:
	RA3TimedOpacityUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Bool triggerByModuleId( Object *obj, const AsciiString &moduleId, Bool deactivate );

	void triggerOpacity( Bool deactivate );

	virtual UpdateSleepTime update() override;

private:
	UnsignedInt m_expireFrame = 0;
};
