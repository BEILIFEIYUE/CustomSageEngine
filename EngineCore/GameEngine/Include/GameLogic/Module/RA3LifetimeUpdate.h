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
// RA3LifetimeUpdate.h -- 1:1 Red Alert 3 module for LifetimeUpdate.xsd
// (completely decoupled from Zero Hour LifetimeUpdate).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Damage.h"
#include "GameLogic/Module/UpdateModule.h"

//-------------------------------------------------------------------------------------------------
class RA3LifetimeUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_minFrames;
	UnsignedInt m_maxFrames;
	DeathType m_deathType;
	UnsignedInt m_minFramesR4;
	UnsignedInt m_maxFramesR4;
	Bool m_deathNone;
	Bool m_ignoreProjectileState;
	AsciiString m_countdownSound;
	AsciiString m_countdownCompleteSound;
	UnsignedInt m_countdownCompleteLeadFrames;
	UnsignedInt m_countdownIntervalFrames;
	Int m_countdownPlays;

	RA3LifetimeUpdateModuleData()
	{
		m_minFrames = 0;
		m_maxFrames = 0;
		m_deathType = DEATH_NORMAL;
		m_minFramesR4 = UINT_MAX;
		m_maxFramesR4 = UINT_MAX;
		m_deathNone = FALSE;
		m_ignoreProjectileState = FALSE;
		m_countdownCompleteLeadFrames = 0;
		m_countdownIntervalFrames = 0;
		m_countdownPlays = 0;
	}

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3LifetimeUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3LifetimeUpdate, "RA3LifetimeUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3LifetimeUpdate, RA3LifetimeUpdateModuleData)

public:
	RA3LifetimeUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static RA3LifetimeUpdate *of(Object *obj);
	static const RA3LifetimeUpdate *of(const Object *obj);

	void setLifetimeRange(UnsignedInt minFrames, UnsignedInt maxFrames);
	UnsignedInt getDieFrame() const { return m_dieFrame; }
	Real getLifetimeProgress() const;
	/// (6F3370, 6F33A0: the second and third of its interface at +36, called by 6DD630 and 6DD670) a kind of disabling came on, or went
	static void ra3NoteDisabled(Object *obj, DisabledType type, Bool on);

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

private:
	UnsignedInt calcSleepDelay(UnsignedInt minFrames, UnsignedInt maxFrames);
	UnsignedInt scheduleNextCountdown(UnsignedInt now);
	void planCountdown();
	UnsignedInt framesToNextEvent() const;

	UnsignedInt m_dieFrame;
	UnsignedInt m_startFrame = 0;
	UnsignedInt m_nextCountdownFrame = 0;
	Int m_countdownRemaining = 0;
	Bool m_paused = FALSE;		///< (+53)
};
