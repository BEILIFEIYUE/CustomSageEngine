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
// RA3UpgradeModule.h -- Standalone Red Alert 3 RA3UpgradeMuxInterface,
// RA3UpgradeMuxData, RA3UpgradeMux, RA3UpgradeUndoInterface, and abstract
// RA3UpgradeModule base (100% decoupled from Zero Hour Upgrade.h /
// UpgradeModule.h / UpgradeMux / UpgradeMaskType).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/INI.h"
#include "Common/Module.h"
#include "Common/STLTypedefs.h"
#include "GameClient/RA3FXList/SageFXList.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/RA3UpgradeTemplate.h"

class Object;
class Xfer;

//-------------------------------------------------------------------------------------------------
class RA3UpgradeUndoInterface
{
public:
	virtual ~RA3UpgradeUndoInterface() {}
	virtual Bool isPermanent() const = 0;
	virtual void undoUpgrade() = 0;
};

//-------------------------------------------------------------------------------------------------
class RA3UpgradeMuxInterface
{
public:
	virtual ~RA3UpgradeMuxInterface() {}
	virtual Bool isAlreadyUpgraded() const = 0;
	virtual Bool attemptUpgrade(const RA3UpgradeMaskType &keyMask) = 0;
	virtual Bool wouldUpgrade(const RA3UpgradeMaskType &keyMask) const = 0;
	virtual Bool resetUpgrade(const RA3UpgradeMaskType &keyMask) = 0;
	virtual Bool isSubObjectsUpgrade() { return FALSE; }
	virtual void forceRefreshUpgrade() = 0;
	virtual Bool testUpgradeConditions(const RA3UpgradeMaskType &keyMask) const = 0;
	/// (slot 24 of the original's, 779220) the object's upgrades were looked at, whether this one is done or not
	virtual void lookAgain(const RA3UpgradeMaskType &) {}
	/// (6E8580, 7279C0, E1) its object has none of its upgrades any more: what it gave is off again and it may give it anew, unless for good
	virtual void takeBack() {}
};

//-------------------------------------------------------------------------------------------------
class RA3UpgradeMuxData
{
public:
	mutable std::vector<AsciiString> m_triggerUpgradeNames;
	mutable std::vector<AsciiString> m_activationUpgradeNames;
	mutable std::vector<AsciiString> m_conflictingUpgradeNames;
	mutable std::vector<AsciiString> m_removalUpgradeNames;

	/// CustomAnimAndDuration
	struct CustomAnim
	{
		Int condition = -1;	///< none
		UnsignedInt frames = 0;	///< 0: until it is undone
		void show(Object *obj, Bool on) const;
	};
	CustomAnim m_customAnim;

	mutable const SageFXList *m_fxListUpgrade;
	mutable RA3UpgradeMaskType m_activationMask;
	mutable RA3UpgradeMaskType m_conflictingMask;
	mutable Bool m_requiresAllTriggers;
	mutable Bool m_permanent;

	RA3UpgradeMuxData()
	{
		m_triggerUpgradeNames.clear();
		m_activationUpgradeNames.clear();
		m_conflictingUpgradeNames.clear();
		m_removalUpgradeNames.clear();

		m_fxListUpgrade = nullptr;
		m_activationMask.clear();
		m_conflictingMask.clear();
		m_requiresAllTriggers = FALSE;
		m_permanent = FALSE;
	}

	static const FieldParse *getFieldParse()
	{
		static const FieldParse dataFieldParse[] =
		{
			{ "TriggeredBy", INI::parseAsciiStringVector, nullptr, offsetof(RA3UpgradeMuxData, m_activationUpgradeNames) },
			{ "ConflictsWith", INI::parseAsciiStringVector, nullptr, offsetof(RA3UpgradeMuxData, m_conflictingUpgradeNames) },
			{ "RemovesUpgrades", INI::parseAsciiStringVector, nullptr, offsetof(RA3UpgradeMuxData, m_removalUpgradeNames) },
			{ "FXListUpgrade", SageFXListStore::parseRA3FXList, nullptr, offsetof(RA3UpgradeMuxData, m_fxListUpgrade) },
			{ "RequiresAllTriggers", INI::parseBool, nullptr, offsetof(RA3UpgradeMuxData, m_requiresAllTriggers) },
			{ "Permanent", INI::parseBool, nullptr, offsetof(RA3UpgradeMuxData, m_permanent) },
			{ "RA3Permanent", INI::parseBool, nullptr, offsetof(RA3UpgradeMuxData, m_permanent) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return dataFieldParse;
	}

	static Bool ownSteps();
	static Bool ownTakeBack();
	Bool allows(const RA3UpgradeMaskType &held) const;
	Bool requiresAllActivationUpgrades() const { return m_requiresAllTriggers; }
	void getUpgradeActivationMasks(RA3UpgradeMaskType &activation, RA3UpgradeMaskType &conflicting) const;
	void performUpgradeFX(Object *obj) const;
	void muxDataProcessUpgradeRemoval(Object *obj) const;	// RA3UpgradeModuleOld.inl
	Bool isTriggeredBy(const std::string &upgrade) const;
};

//-------------------------------------------------------------------------------------------------
class RA3UpgradeMux : public RA3UpgradeMuxInterface
{
public:
	RA3UpgradeMux();

	virtual Bool isAlreadyUpgraded() const override { return m_upgradeExecuted; }
	virtual void forceRefreshUpgrade() override;
	virtual Bool attemptUpgrade(const RA3UpgradeMaskType &keyMask) override;
	virtual Bool wouldUpgrade(const RA3UpgradeMaskType &keyMask) const override;
	virtual Bool resetUpgrade(const RA3UpgradeMaskType &keyMask) override;
	virtual Bool testUpgradeConditions(const RA3UpgradeMaskType &keyMask) const override;

protected:
	void setUpgradeExecuted(Bool e) { m_upgradeExecuted = e; }
	virtual void upgradeImplementation() = 0;
	virtual void getUpgradeActivationMasks(RA3UpgradeMaskType &activation, RA3UpgradeMaskType &conflicting) const = 0;
	virtual void performUpgradeFX() = 0;
	virtual Bool requiresAllActivationUpgrades() const = 0;
	virtual void processUpgradeRemoval() = 0;

	void giveSelfUpgrade();

	virtual void upgradeMuxCRC(Xfer *xfer);
	virtual void upgradeMuxXfer(Xfer *xfer);
	virtual void upgradeMuxLoadPostProcess();

private:
	Bool m_upgradeExecuted;
};

//-------------------------------------------------------------------------------------------------
struct RA3UpgradeModuleData : public BehaviorModuleData
{
public:
	RA3UpgradeMuxData m_upgradeMuxData;

	static void buildFieldParse(MultiIniFieldParse &p)
	{
		BehaviorModuleData::buildFieldParse(p);
		p.add(RA3UpgradeMuxData::getFieldParse(), offsetof(RA3UpgradeModuleData, m_upgradeMuxData));
	}
};

//-------------------------------------------------------------------------------------------------
class RA3UpgradeModule : public BehaviorModule,
                         public RA3UpgradeMux,
                         public RA3UpgradeUndoInterface
{
	MEMORY_POOL_GLUE_ABC(RA3UpgradeModule)
	MAKE_STANDARD_MODULE_MACRO_ABC(RA3UpgradeModule)
	MAKE_STANDARD_MODULE_DATA_MACRO_ABC(RA3UpgradeModule, RA3UpgradeModuleData)

public:
	RA3UpgradeModule(Thing *thing, const ModuleData *moduleData) : BehaviorModule(thing, moduleData) {}

	static Int getInterfaceMask() { return 0; }

	bool isTriggeredBy(const std::string &upgrade) const
	{
		return getRA3UpgradeModuleData()->m_upgradeMuxData.isTriggeredBy(upgrade);
	}

	virtual Bool isPermanent() const override
	{
		return getRA3UpgradeModuleData()->m_upgradeMuxData.m_permanent;
	}

	virtual void undoUpgrade() override {}
	virtual Bool resetUpgrade(const RA3UpgradeMaskType &keyMask) override;
	virtual void takeBack() override
	{
		if (isPermanent() || (undoneOnlyIfDone() && !isAlreadyUpgraded()))
			return;
		undoUpgrade();
		setUpgradeExecuted( FALSE );
	}

protected:
	void xferPlain(Xfer *xfer);
	/// (79AAF0, 79AB80, E1) whether its undoing asks first if it is done; the others' do not
	virtual Bool undoneOnlyIfDone() const { return FALSE; }

	virtual void processUpgradeRemoval() override
	{
		getRA3UpgradeModuleData()->m_upgradeMuxData.muxDataProcessUpgradeRemoval(getObject());
	}

	virtual Bool requiresAllActivationUpgrades() const override
	{
		return getRA3UpgradeModuleData()->m_upgradeMuxData.m_requiresAllTriggers;
	}

	virtual void getUpgradeActivationMasks(RA3UpgradeMaskType &activation, RA3UpgradeMaskType &conflicting) const override
	{
		getRA3UpgradeModuleData()->m_upgradeMuxData.getUpgradeActivationMasks(activation, conflicting);
	}

	virtual void performUpgradeFX() override
	{
		getRA3UpgradeModuleData()->m_upgradeMuxData.performUpgradeFX(getObject());
	}
};
inline RA3UpgradeModule::~RA3UpgradeModule() {}
