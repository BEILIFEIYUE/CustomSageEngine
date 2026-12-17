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
// RA3StancesBehavior.h -- Red Alert 3's StancesBehavior (R5.7): the stances a unit (or a building with weapons, or
// one that makes units) may be put on, from its StanceTemplate (globaldata/stances.xml): Generic (all four),
// OffensiveStructures (HOLD_POSITION, HOLD_FIRE), OnlyAggressive. It starts on GUARD when it has all four, else on
// the first one. What the stances do: AIUpdateInterface::setRA3Stance. Saves the stance with the object.
//
//   Behavior = RA3StancesBehavior ModuleTag_RA3Stances
//     Stances = AGGRESSIVE GUARD HOLD_POSITION HOLD_FIRE
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3StancesBehaviorModuleData : public UpdateModuleData
{
public:
	std::vector<AsciiString> m_stances;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3StancesBehavior : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StancesBehavior, "RA3StancesBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StancesBehavior, RA3StancesBehaviorModuleData )

public:
	RA3StancesBehavior( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static RA3StancesBehavior *of(const Object *obj);

	/// whether the unit may be put on that stance (AIUpdateInterface::RA3Stance)
	Bool allows(Int stance) const;
	/// the stance it starts on
	Int initialStance() const;
	/// puts it on that stance (by name), if it may be; FALSE otherwise
	Bool setStance(const char *name);
	/// (R6.3) by number (AIUpdateInterface::RA3Stance)
	Bool setStance(Int stance);
	/// its stance now: its AI's, or (a factory, R6.3: what it gives what it makes) its own
	Int currentStance() const;

	virtual void onObjectCreated() override;
	/// (rules 4, E47 11-24, STRUCT_STANCE) a structure's: once, in the frame it is made (77D260); else never called
	virtual UpdateSleepTime update() override;
	/// (rules 4, E47) a structure, rules 4, GGC_RA3_STRUCT_STANCE_OLD not 1: its first update in the frame it is made
	static Bool ra3PlacedFrame(const Object *obj);

private:
	Int m_stance;	///< (R6.3) the stance of an object without an AI (a factory)
};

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

	virtual UpdateSleepTime update() override;

private:
	Bool m_triggered = FALSE;
	Bool m_orderIssued = FALSE;
	Coord3D m_goalPos;
};

//-------------------------------------------------------------------------------------------------
class RA3SetLocomotorSpeedUpdateModuleData : public UpdateModuleData
{
public:
	Int m_type = 0;
	Real m_speedToSet = 0.0f;
	Real m_deltaPerUpdate = 0.0f;
	Real m_otherScaredScanRangeMultiplier = 0.0f;
	Real m_range = 0.0f;
	UnsignedInt m_updatePeriod = 15;
	Real m_visionArc = PI;
	WeaponObjectFilter m_filter;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SetLocomotorSpeedUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SetLocomotorSpeedUpdate, "RA3SetLocomotorSpeedUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SetLocomotorSpeedUpdate, RA3SetLocomotorSpeedUpdateModuleData )

public:
	RA3SetLocomotorSpeedUpdate( Thing *thing, const ModuleData *moduleData );

	virtual UpdateSleepTime update() override;

private:
	Real m_curSpeedCap = -1.0f;
};
