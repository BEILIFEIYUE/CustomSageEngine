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

#include "GameLogic/Damage.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class FXList;
class WeaponTemplate;
class ThingTemplate;

//-------------------------------------------------------------------------------------------------
class RA3FlungUpdateModuleData : public UpdateModuleData
{
public:
	Bool m_orientToFlight = FALSE;   ///< (2026-10-29) pointed along its way (pitched too), not only turned to it about z
	/// OpenCNC (rules 4, E213 12-08, 9-4 OCP1-2) its locomotor's z step (6FAF10's data, 744BA0's height), the importer's RA3FallStep*;
	/// given only with GGC_RA3_HEIGHT_DIE_OLD unset at the import
	Bool m_ra3FallStep = FALSE;
	Real m_ra3FallSpeed = 0.0f;      ///< TakeOffAndLandingSpeed, a logic frame's (may be below 0: the rising balloon's -1)
	Real m_ra3FallDelta = 0.0f;      ///< TakeOffAndLandingSlowDownDelta
	Real m_ra3FallTime = 2.0f;       ///< TakeOffAndLandingSlowDownTime, seconds
	Real m_ra3FallEasing = -1.0f;    ///< EasingPercentage with EasingTakeOffAndLanding; below 0: without
	Real m_ra3FallHeight = 0.0f;     ///< PreferredHeight
	Real m_ra3FallDamping = 1.0f;    ///< PreferredHeightDamping

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3FlungUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3FlungUpdate, "RA3FlungUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3FlungUpdate, RA3FlungUpdateModuleData )

public:
	RA3FlungUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static RA3FlungUpdate *of(const Object *obj);
	/// it flies to `to` at `speed` a logic frame, and dies there; (V3) after `delayFrames`, hidden until then. (P2) With
	/// its physics in Red Alert 3's ballistic flight: along the physics' curve (757840: apex 0.5, `speed` a sample's arc;
	/// held still while it waits)
	void launch(const Coord3D &to, Real speed, UnsignedInt delayFrames = 0);
	/// OpenCNC (E150 12-05, the OCL package 2: the scenario's "expect <a> flungto"; reads only) where it flies to
	const Coord3D &ra3To() const { return m_to; }
	/// OpenCNC (rules 4, E213 12-08, 9-4 OCP1-2) a Red Alert 3 game of rules 4 with GGC_RA3_HEIGHT_DIE_OLD not 1 and its step given
	Bool ra3CanDescend() const;
	/// (E213) from now on its z goes by its locomotor's step toward `goal`'s ground (744BA0 / 6FAF10), at goal's x, y; it is not killed
	/// by the step (its RA3HeightDie)
	void ra3Descend(const Coord3D &goal);
	/// (E213, 9-4 HEIGHT_DIE) a Red Alert 3 game of rules 4 with GGC_RA3_HEIGHT_DIE_OLD not 1
	static Bool ra3HeightDieOn();

	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual UpdateSleepTime update() override;

private:
	Coord3D m_to;
	Real m_speed;
	Bool m_flying;
	UnsignedInt m_waitUntil = 0;	///< (V3) the frame it starts flying (the nugget's InitialDelay)
	Bool m_curve = FALSE;			///< (P2) its physics flies it (along the curve); dies when that lands

	void startCurve();	///< (P2)
	Bool m_ra3Descend = FALSE;   ///< (rules 4, E213 12-08) ra3Descend's way
	Real m_ra3Z = 0.0f;          ///< (E213) its z by the step (not our physics')
	UpdateSleepTime ra3DescendStep();	///< (E213) one frame of it
};

