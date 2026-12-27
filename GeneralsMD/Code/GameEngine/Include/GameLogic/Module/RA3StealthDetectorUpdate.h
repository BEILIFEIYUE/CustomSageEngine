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

#include "GameLogic/Module/RA3UpgradeModule.h"
#include "GameLogic/Module/UpdateModule.h"

class Thing;

//-------------------------------------------------------------------------------------------------
class RA3StealthDetectorUpdateModuleData : public UpdateModuleData
{
public:
	RA3UpgradeMuxData m_upgradeMuxData;
	AsciiString m_requiredUpgrade;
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
class RA3StealthDetectorUpdate : public UpdateModule, public RA3UpgradeMux, public RA3UpgradeUndoInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3StealthDetectorUpdate, "RA3StealthDetectorUpdate")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3StealthDetectorUpdate, RA3StealthDetectorUpdateModuleData)

public:
	RA3StealthDetectorUpdate(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return UpdateModule::getInterfaceMask(); }

	static RA3StealthDetectorUpdate *of(Object *obj);

	Bool isSDEnabled() const { return m_enabled; }
	void setSDEnabled(Bool enabled);
	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return MAKE_DISABLED_MASK(DISABLED_HELD); }

	virtual Bool isPermanent() const override { return getRA3StealthDetectorUpdateModuleData()->m_upgradeMuxData.m_permanent; }
	virtual void undoUpgrade() override { setSDEnabled(FALSE); }
	virtual void takeBack() override
	{
		if (isPermanent())
			return;
		undoUpgrade();
		setUpgradeExecuted(FALSE);
	}

protected:
	virtual void upgradeImplementation() override { setSDEnabled(TRUE); }
	virtual void getUpgradeActivationMasks(RA3UpgradeMaskType &activation, RA3UpgradeMaskType &conflicting) const override
	{
		getRA3StealthDetectorUpdateModuleData()->m_upgradeMuxData.getUpgradeActivationMasks(activation, conflicting);
	}
	virtual void performUpgradeFX() override
	{
		getRA3StealthDetectorUpdateModuleData()->m_upgradeMuxData.performUpgradeFX(getObject());
	}
	virtual Bool requiresAllActivationUpgrades() const override
	{
		return getRA3StealthDetectorUpdateModuleData()->m_upgradeMuxData.m_requiresAllTriggers;
	}
	virtual void processUpgradeRemoval() override
	{
		getRA3StealthDetectorUpdateModuleData()->m_upgradeMuxData.muxDataProcessUpgradeRemoval(getObject());
	}

private:
	UpdateSleepTime updateOld();	///< Generals'
	UpdateSleepTime scan();	///< Red Alert 3's (774B20) / Command & Conquer 3's (62404B)

	Bool m_enabled;
	Bool m_drowsy = FALSE;	///< (+40) nothing found for a while: seldom, and twice as far
	UnsignedInt m_misses = 0;	///< (+36) scans without a find
};
