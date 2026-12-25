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
class RA3RunOffMapBehaviorModuleData : public UpdateModuleData
{
public:
	Bool m_requiresSpecificTrigger = TRUE;
	AsciiString m_waypointName;
	Bool m_dieOnMap = FALSE;
	Bool m_flyingOffMap = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3RunOffMapBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3RunOffMapBehavior, "RA3RunOffMapBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3RunOffMapBehavior, RA3RunOffMapBehaviorModuleData )

public:
	RA3RunOffMapBehavior( Thing *thing, const ModuleData *moduleData );

	static RA3RunOffMapBehavior *of(const Object *obj);
	void triggerRunOffMap();
	void leaveTo( const Coord3D &to ) { leaveNow( &to ); }	///< (7A2790 with a place)
	/// (Command & Conquer 3 1.9: 65BCDE, a place given) FLEE_OFF_MAP: it moves there, past the edge too, and is taken away
	void runOffMapTo( const Coord3D &to );

	virtual UpdateSleepTime update() override;

private:
	void leaveNow( const Coord3D *to = nullptr );

	Bool m_triggered = FALSE;
	Bool m_orderIssued = FALSE;
	Coord3D m_goalPos;
};
