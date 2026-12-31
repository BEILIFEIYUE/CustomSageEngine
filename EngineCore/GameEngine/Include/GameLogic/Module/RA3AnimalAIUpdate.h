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

#include "GameLogic/Module/RA3AIUpdateInterface.h"

//-------------------------------------------------------------------------------------------------
class RA3AnimalAIUpdateModuleData : public RA3AIUpdateModuleData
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
class RA3AnimalAIUpdate : public RA3AIUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AnimalAIUpdate, "RA3AnimalAIUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3AnimalAIUpdate, RA3AnimalAIUpdateModuleData )

	virtual UpdateSleepTime update() override;
	virtual Int ra3FleeDistance() const override { return m_fleeNow; }

public:
	RA3AnimalAIUpdate( Thing *thing, const ModuleData *moduleData );

private:
	Bool m_hasHome = FALSE;
	Coord3D m_homePos;
	UnsignedInt m_nextFleeFrame = 0;
	UnsignedInt m_nextWanderFrame = 0;
	Bool m_fleeing = FALSE;				///< (updateOld)
	ObjectID m_fearedLast = INVALID_ID;	///< (+1320) what it ran from last ...
	Coord3D m_fearedAt = {0.0f, 0.0f, 0.0f};	///< (+1324) ... and where it was then
	Int m_fleeNow = 0;					///< (+1356)
	Bool m_goesHome = FALSE;			///< (+1361)

	UpdateSleepTime updateOld();
	Object *nearestThreat() const;
	void standStill();
	Bool goHomeWhenOff();
	Bool runs();
	void wander();
	Bool mayGoTo( const Coord3D &to ) const;
};
