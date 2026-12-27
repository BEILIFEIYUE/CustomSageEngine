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

// CC3TiberiumCrystalBehavior.h -- Command & Conquer 3: a crystal of a Tiberium field (TiberiumCrystalBehavior; 1.9: made
// 6716A7, grows 5E3E84, started by its field 5F8336, boxes taken 65C64C, held by one harvester 5F83C8).

#pragma once

#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class CC3TiberiumCrystalBehaviorModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_numBoxes = 0;
	UnsignedInt m_valuePerBox = 0;
	UnsignedInt m_growthStages = 1;
	Real m_timeBetweenGrowthStages = 5.0f;	///< seconds
	Real m_growthTimePerStage = 3.0f;		///< seconds

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3TiberiumCrystalBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3TiberiumCrystalBehavior, "CC3TiberiumCrystalBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3TiberiumCrystalBehavior, CC3TiberiumCrystalBehaviorModuleData )

public:
	CC3TiberiumCrystalBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static CC3TiberiumCrystalBehavior *of( const Object *obj );

	/// its field made it: full grown, or from its first stage
	void start( Bool fullGrown );
	/// that many boxes are gone; the last one: so is the crystal
	void takeBoxes( UnsignedInt boxes );
	void hold( ObjectID harvester );
	void letGo();
	Bool isHeld() const { return m_heldBy != INVALID_ID; }
	ObjectID getHeldBy() const { return m_heldBy; }

	UnsignedInt getBoxes() const { return m_boxes; }
	UnsignedInt getValuePerBox() const { return getCC3TiberiumCrystalBehaviorModuleData()->m_valuePerBox; }

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;

private:
	void showBoxes() const;

	UnsignedInt m_boxes;
	UnsignedInt m_maxBoxes;
	ObjectID m_heldBy;
	UnsignedInt m_stageFrame;	///< when its last stage began or ended
	UnsignedInt m_stage;
	Bool m_growing;
	Bool m_stageDone;			///< grown this stage: it waits for the next
};
