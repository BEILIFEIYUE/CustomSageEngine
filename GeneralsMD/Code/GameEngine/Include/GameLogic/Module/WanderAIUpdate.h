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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// WanderAIUpdate.h //////////
// Will give self random move commands
// Author: Graham Smallwood, April 2002

#pragma once

#include "GameLogic/Module/AIUpdate.h"

//-------------------------------------------------------------------------------------------------
/**
 * Soldier behavior implementation.
 * Override or extend AIUpdate methods to customize the Soldier's behavior.
 */
class WanderAIUpdate : public AIUpdateInterface
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( WanderAIUpdate, "WanderAIUpdate" )
	MAKE_STANDARD_MODULE_MACRO( WanderAIUpdate )

	/*
		IMPORTANT NOTE: if you ever add module data to this, you must have it inherit from
		AIUpdateModuleData to allow locomotors to work correctly. (see SupplyTruckAIUpdate
		for an example.)
	*/

	virtual UpdateSleepTime update() override;

public:

	WanderAIUpdate( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration


protected:

	virtual AIStateMachine* makeStateMachine() override;

};

//-------------------------------------------------------------------------------------------------
class RA3AnimalAIUpdateModuleData : public AIUpdateModuleData
{
public:
	Int m_fleeRadius = 20;
	Int m_fleeDistance = 100;
	Int m_wanderPercentage = 35;
	Int m_minDistance = 15;
	Int m_maxDistance = 50;
	Int m_radius = 25;
	UnsignedInt m_fleeUpdateFrames = 12;
	UnsignedInt m_wanderUpdateFrames = 30;
	Bool m_afraidOfCastles = TRUE;
	Real m_initialFleeBlindlyRadius = 50.0f;

	RA3AnimalAIUpdateModuleData() = default;
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3AnimalAIUpdate : public AIUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AnimalAIUpdate, "RA3AnimalAIUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3AnimalAIUpdate, RA3AnimalAIUpdateModuleData )

	virtual UpdateSleepTime update() override;

public:
	RA3AnimalAIUpdate( Thing *thing, const ModuleData *moduleData );

private:
	Bool m_hasHome = FALSE;
	Coord3D m_homePos;
	UnsignedInt m_nextFleeFrame = 0;
	UnsignedInt m_nextWanderFrame = 0;
	Bool m_fleeing = FALSE;
};
