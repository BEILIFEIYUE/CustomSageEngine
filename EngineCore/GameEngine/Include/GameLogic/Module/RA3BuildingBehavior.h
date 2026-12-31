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
// RA3BuildingBehavior.h -- 1:1 module for Building.xsd
// (XML type BuildingBehavior, retail ctor 0x006E1610, hash 0x815A9161).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class RA3BuildingBehaviorModuleData : public UpdateModuleData
{
public:
	AsciiString m_nightWindowObject;
	AsciiString m_fireWindowObject;
	AsciiString m_glowWindowObject;
	AsciiString m_nightFireWindowObject;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3BuildingBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3BuildingBehavior, "RA3BuildingBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3BuildingBehavior, RA3BuildingBehaviorModuleData )

public:
	RA3BuildingBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;

	/// (6E1700, E1) a building breaks its first piece: its lights go out; all its pieces are whole again: they are back. Only at night
	static void setLightsOut( Object *building, Bool out );

protected:
	Bool burnsInside() const;		///< it has windows for a fire
	static Bool isNight();
	static void showPart( Object *building, const AsciiString &part, Bool shown );

	Bool m_aflame = FALSE;		///< as its windows are now
	Bool m_fresh = TRUE;		///< its windows are to be set from the start

private:
	void showAll( Bool lit );
	void flicker();

	UnsignedInt m_flickers = 0;		///< frames till its lights are out for good
	Bool m_out = FALSE;		///< its lights are out
	Bool m_lit = FALSE;		///< while they flicker
};
