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

// FILE: LifetimeUpdate.h /////////////////////////////////////////////////////////////////////////
// Author: Colin Day, December 2001
// Desc:   Update that will count down a lifetime and destroy object when it reaches zero
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Damage.h"

//-------------------------------------------------------------------------------------------------
class LifetimeUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_minFrames;
	UnsignedInt m_maxFrames;
	DeathType m_ra3DeathType;		///< OpenCNC (Red Alert 3, 2026-10-31): the death it dies (DeathType: the Nanoswarm's FADED)
	UnsignedInt m_ra3MinFramesR4;	///< OpenCNC (rules 4, E179 12-06, BHR-7) MinLifetimeR4: the original's frames (trunc(15 x s), 70E590); UINT_MAX: none
	UnsignedInt m_ra3MaxFramesR4;	///< (BHR-7) MaxLifetimeR4, the same
	Bool m_ra3DeathNone;		///< OpenCNC (rules 4, E188 / E194 12-07, R48C-7) RA3LifetimeDeathNone: no DeathType in the data = the original's NONE
	Bool m_ra3IgnoreProjectileState;	///< OpenCNC (RAU 0x007EF020, +42 IgnoreProjectileState): if FALSE, wait while PhysicsBehavior::ra3InFlight()
	AsciiString m_ra3CountdownSound;	///< OpenCNC (RAU 0x007EF020, +20 CountdownSound)
	AsciiString m_ra3CountdownCompleteSound;	///< OpenCNC (RAU 0x007EF020, +24 CountdownCompleteSound)
	UnsignedInt m_ra3CountdownCompleteLeadFrames;	///< OpenCNC (RAU 0x007EF020, +28 TimeBeforeDeathThatCountdownCompletes)
	UnsignedInt m_ra3CountdownIntervalFrames;	///< OpenCNC (RAU 0x007EF020, +32 TimeBetweenCountdownSounds)
	Int m_ra3CountdownPlays;	///< OpenCNC (RAU 0x007EF020, +36 NumberOfCountdownSoundPlays)

	LifetimeUpdateModuleData()
	{
		m_minFrames = 0.0f;
		m_maxFrames = 0.0f;
		m_ra3DeathType = DEATH_NORMAL;
		m_ra3MinFramesR4 = UINT_MAX;
		m_ra3MaxFramesR4 = UINT_MAX;
		m_ra3DeathNone = FALSE;
		m_ra3IgnoreProjectileState = FALSE;
		m_ra3CountdownCompleteLeadFrames = 0;
		m_ra3CountdownIntervalFrames = 0;
		m_ra3CountdownPlays = 0;
	}

	static void buildFieldParse(MultiIniFieldParse& p);	///< (OpenCNC: in LifetimeUpdate.cpp, for TheDeathNames)
};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class LifetimeUpdate : public UpdateModule
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( LifetimeUpdate, "LifetimeUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( LifetimeUpdate, LifetimeUpdateModuleData )

public:

	LifetimeUpdate( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	void setLifetimeRange( UnsignedInt minFrames, UnsignedInt maxFrames );
	UnsignedInt getDieFrame() const { return m_dieFrame; }
	/// Retail 1.12 0x006DA110: elapsed lifetime ratio [0..1] for KindOf TIME_BOMB countdown UI (0-CRC: m_startFrame not in crc)
	Real getLifetimeProgress() const;

	virtual UpdateSleepTime update() override;

private:

	UnsignedInt calcSleepDelay(UnsignedInt minFrames, UnsignedInt maxFrames);
	UnsignedInt scheduleNextCountdown(UnsignedInt now);

	UnsignedInt m_dieFrame;
	UnsignedInt m_startFrame = 0;
	UnsignedInt m_nextCountdownFrame = 0;
	Int m_countdownRemaining = 0;
};
