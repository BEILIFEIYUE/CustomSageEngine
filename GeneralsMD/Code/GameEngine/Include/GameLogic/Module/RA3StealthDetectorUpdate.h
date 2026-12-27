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
// RA3StealthDetectorUpdate.h -- 1:1 Red Alert 3 module for
// StealthDetectorUpdate.xsd (completely decoupled from Zero Hour
// StealthDetectorUpdate).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"

class Thing;

//-------------------------------------------------------------------------------------------------
class RA3StealthDetectorUpdateModuleData : public UpdateModuleData
{
public:
	UnsignedInt m_updateRate;
	Real m_detectionRange;
	Bool m_initiallyDisabled;
	AudioEventRTS m_pingSound;
	AudioEventRTS m_loudPingSound;
	const ParticleSystemTemplate *m_IRBeaconParticleSysTmpl;
	const ParticleSystemTemplate *m_IRParticleSysTmpl;
	const ParticleSystemTemplate *m_IRBrightParticleSysTmpl;
	const ParticleSystemTemplate *m_IRGridParticleSysTmpl;
	AsciiString m_IRParticleSysBone;
	KindOfMaskType m_extraDetectKindof;
	KindOfMaskType m_extraDetectKindofNot;
	Bool m_canDetectWhileGarrisoned;
	Bool m_canDetectWhileTransported;

	RA3StealthDetectorUpdateModuleData()
	{
		m_updateRate = 1;
		m_detectionRange = 0.0f;
		m_initiallyDisabled = false;
		m_IRBeaconParticleSysTmpl = nullptr;
		m_IRParticleSysTmpl = nullptr;
		m_IRBrightParticleSysTmpl = nullptr;
		m_IRGridParticleSysTmpl = nullptr;
		m_extraDetectKindof.clear();
		m_extraDetectKindofNot.clear();
		m_canDetectWhileGarrisoned = false;
		m_canDetectWhileTransported = false;
	}

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3StealthDetectorUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3StealthDetectorUpdate, "RA3StealthDetectorUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3StealthDetectorUpdate, RA3StealthDetectorUpdateModuleData)

public:
	RA3StealthDetectorUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static RA3StealthDetectorUpdate *of(Object *obj);

	Bool isSDEnabled() const { return m_enabled; }
	void setSDEnabled(Bool enabled);
	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return MAKE_DISABLED_MASK(DISABLED_HELD); }

private:
	UpdateSleepTime updateOld();	///< Generals'
	UpdateSleepTime scan();	///< Red Alert 3's (774B20)

	Bool m_enabled;
	Bool m_drowsy = FALSE;	///< (+40) nothing found for a while: seldom, and twice as far
	UnsignedInt m_misses = 0;	///< (+36) scans without a find
};
