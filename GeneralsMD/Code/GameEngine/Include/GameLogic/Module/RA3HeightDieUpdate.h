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
// RA3HeightDieUpdate.h -- 1:1 module for HeightDieUpdate.xsd
// (retail HeightDieUpdate ctor 0x006F2090, update 0x007AAAE0, hash 0x7517FE52).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class RA3HeightDieUpdateModuleData : public UpdateModuleData
{
public:
	Real m_targetHeight = 0.0f;
	UnsignedInt m_initialDelayFrames = 0;
	Bool m_targetHeightIncludesStructures = FALSE;
	Bool m_onlyWhenMovingDown = FALSE;
	Bool m_snapToGroundOnDeath = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3HeightDieUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3HeightDieUpdate, "RA3HeightDieUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3HeightDieUpdate, RA3HeightDieUpdateModuleData )

public:
	RA3HeightDieUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static RA3HeightDieUpdate *of( const Object *obj );
	static Bool ra3HeightDieOn();

	/// Evaluates retail 0x007AAAE0 height-die threshold check now; returns TRUE if object was killed.
	Bool evaluateHeightDie();
	/// the way down of the old descent (RA3PhysicsBehavior::ra3StartLocomotorDescent) asks it itself
	void setDrivenByDescent(Bool driven);
	/// BALLOON_MOVER (7CFE10, E1): what is made to fall gets a plain order to move to the ground under it, no more: its mover takes it to the place that
	/// order finds free (so it may drift aside) and its locomotor brings it down (744BA0). GGC_RA3_BALLOON_MOVER_OLD=1: straight down where it was made
	static Bool fallsByMover();

	virtual void onObjectCreated() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;

private:
	Bool m_started = FALSE;
	UnsignedInt m_startFrame = 0;
	Bool m_died = FALSE;
	Real m_lastZ = 0.0f;
	Bool m_drivenByFaller = FALSE;
};
