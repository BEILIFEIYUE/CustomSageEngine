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
// RA3TiberiumCrystalBehavior.h -- Red Alert 3 1.12 & Command & Conquer 3 1.9
// TiberiumCrystalBehavior (CC3 1.9: 0x6716A7 create, 0x5E3E84 update,
// 0x5F8336 start, 0x65C64C takeBoxes, 0x5F83C8 hold).
// ---------------------------------------------------------------------------

#pragma once

#include "GameClient/Color.h"
#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class RA3TiberiumCrystalBehaviorModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_numBoxes = 0;
	UnsignedInt m_valuePerBox = 0;
	UnsignedInt m_growthStages = 1;
	Real m_timeBetweenGrowthStages = 5.0f;
	Real m_growthTimePerStage = 3.0f;
	RGBAColorInt m_radarColor = { 0, 0, 0, 0 };
	Bool m_hasRadarColor = FALSE;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3TiberiumCrystalBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3TiberiumCrystalBehavior, "RA3TiberiumCrystalBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3TiberiumCrystalBehavior, RA3TiberiumCrystalBehaviorModuleData)

public:
	RA3TiberiumCrystalBehavior(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static RA3TiberiumCrystalBehavior *of(const Object *obj);

	void start(Bool fullGrown);
	void takeBoxes(UnsignedInt boxes);
	void hold(ObjectID harvester);
	void letGo();
	Bool isHeld() const { return m_heldBy != INVALID_ID; }
	ObjectID getHeldBy() const { return m_heldBy; }

	UnsignedInt getBoxes() const { return m_boxes; }
	UnsignedInt getValuePerBox() const { return getRA3TiberiumCrystalBehaviorModuleData()->m_valuePerBox; }
	Bool hasRadarColor() const { return getRA3TiberiumCrystalBehaviorModuleData()->m_hasRadarColor; }
	const RGBAColorInt &getRadarColor() const { return getRA3TiberiumCrystalBehaviorModuleData()->m_radarColor; }
	/// CC3 1.9 IDA 0x005F8336 + 0x005E3E84 -> 0x00471037/0x0047158F: client visual fullness in [0, 1]
	/// (0 = underground / empty at last manual anim frame, 1 = fully emerged at manual anim frame 0)
	Real visualFullnessFraction(Real subFrameAlpha = 0.0f) const;

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;

private:
	void showBoxes() const;

	UnsignedInt m_boxes;
	UnsignedInt m_maxBoxes;
	ObjectID m_heldBy;
	UnsignedInt m_stageFrame;
	UnsignedInt m_stage;
	Bool m_growing;
	Bool m_stageDone;
};
