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

#include "GameLogic/Module/RA3LaserStateModule.h"

class SageFXList;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
// RA3SweepingLaserStateModule -- 1:1 module for SweepingLaserStateModule.xsd (retail 0x007C3D30)
//-------------------------------------------------------------------------------------------------
class RA3SweepingLaserStateModuleData : public RA3LaserStateModuleData
{
public:
	Real m_radius = 10.0f;
	Real m_sweepAngle = 0.0f;
	UnsignedInt m_sweepOptions = 2; ///< 1=HORIZONTAL, 2=VERTICAL, 4=BACK_AND_FORTH, 8=FROM_SOURCE_ON_ANGLE
	Bool m_followTerrain = FALSE;
	const SageFXList *m_sweepFX = nullptr;
	const SageFXList *m_veteranSweepFX = nullptr;
	UnsignedInt m_sweepFXTimeout = 0;
	UnsignedInt m_sweepFXTimeoutMs = 0;	///< as it is written: 703F40 cuts its frames off, it does not round them up
	const WeaponTemplate *m_sweepWeapon = nullptr;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3SweepingLaserStateModule : public RA3LaserStateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SweepingLaserStateModule, "RA3SweepingLaserStateModule" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SweepingLaserStateModule, RA3SweepingLaserStateModuleData )

public:
	RA3SweepingLaserStateModule( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual void onActivateLaser(const Coord3D &target, UnsignedInt lifetime, Bool onlyIfInactive) override;
	virtual UpdateSleepTime update() override;

private:
	Bool sparks();	///< 7C3E10 (E1): its frame of the sweep; FALSE: it is over

	UnsignedInt m_lastLaserFireFrame = ~0u;
	// (seen only, so not saved)
	Bool m_fromLeft = FALSE;	///< (+188) which end it begins at
	Int m_sparkWait = 0;		///< (+180)
};
