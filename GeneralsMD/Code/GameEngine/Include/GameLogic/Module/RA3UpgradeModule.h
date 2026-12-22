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
// RA3UpgradeModule.h -- Red Alert 3 RA3UpgradeMuxData, RA3UpgradeUndoInterface,
// and abstract RA3UpgradeModule base (completely decoupled from Zero Hour
// UpgradeMuxData / UpgradeModuleData).
// ---------------------------------------------------------------------------

#pragma once

#include "Common/Module.h"
#include "Common/STLTypedefs.h"
#include "Common/Upgrade.h"
#include "GameClient/FXList.h"
#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/UpgradeModule.h"

class Object;

//-------------------------------------------------------------------------------------------------
class RA3UpgradeUndoInterface
{
public:
	virtual ~RA3UpgradeUndoInterface() {}
	virtual Bool isPermanent() const = 0;
	virtual void undoUpgrade() = 0;
};

//-------------------------------------------------------------------------------------------------
class RA3UpgradeMuxData
{
public:
	mutable std::vector<AsciiString> m_triggerUpgradeNames;
	mutable std::vector<AsciiString> m_activationUpgradeNames;
	mutable std::vector<AsciiString> m_conflictingUpgradeNames;
	mutable std::vector<AsciiString> m_removalUpgradeNames;

	mutable const FXList *m_fxListUpgrade;
	mutable UpgradeMaskType m_activationMask;
	mutable UpgradeMaskType m_conflictingMask;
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
			{ "FXListUpgrade", INI::parseFXList, nullptr, offsetof(RA3UpgradeMuxData, m_fxListUpgrade) },
			{ "RequiresAllTriggers", INI::parseBool, nullptr, offsetof(RA3UpgradeMuxData, m_requiresAllTriggers) },
			{ "Permanent", INI::parseBool, nullptr, offsetof(RA3UpgradeMuxData, m_permanent) },
			{ "RA3Permanent", INI::parseBool, nullptr, offsetof(RA3UpgradeMuxData, m_permanent) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		return dataFieldParse;
	}

	Bool requiresAllActivationUpgrades() const { return m_requiresAllTriggers; }
	void getUpgradeActivationMasks(UpgradeMaskType &activation, UpgradeMaskType &conflicting) const;
	void performUpgradeFX(Object *obj) const;
	void muxDataProcessUpgradeRemoval(Object *obj) const;
	Bool isTriggeredBy(const std::string &upgrade) const;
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
                         public UpgradeMux,
                         public RA3UpgradeUndoInterface
{
	MEMORY_POOL_GLUE_ABC(RA3UpgradeModule)
	MAKE_STANDARD_MODULE_MACRO_ABC(RA3UpgradeModule)
	MAKE_STANDARD_MODULE_DATA_MACRO_ABC(RA3UpgradeModule, RA3UpgradeModuleData)

public:
	RA3UpgradeModule(Thing *thing, const ModuleData *moduleData) : BehaviorModule(thing, moduleData) {}

	static Int getInterfaceMask() { return MODULEINTERFACE_UPGRADE; }

	virtual UpgradeModuleInterface *getUpgrade() override { return this; }

	bool isTriggeredBy(const std::string &upgrade) const
	{
		return getRA3UpgradeModuleData()->m_upgradeMuxData.isTriggeredBy(upgrade);
	}

	virtual Bool isPermanent() const override
	{
		return getRA3UpgradeModuleData()->m_upgradeMuxData.m_permanent;
	}

	virtual void undoUpgrade() override {}

protected:
	virtual void processUpgradeRemoval() override
	{
		getRA3UpgradeModuleData()->m_upgradeMuxData.muxDataProcessUpgradeRemoval(getObject());
	}

	virtual Bool requiresAllActivationUpgrades() const override
	{
		return getRA3UpgradeModuleData()->m_upgradeMuxData.m_requiresAllTriggers;
	}

	virtual void getUpgradeActivationMasks(UpgradeMaskType &activation, UpgradeMaskType &conflicting) const override
	{
		getRA3UpgradeModuleData()->m_upgradeMuxData.getUpgradeActivationMasks(activation, conflicting);
	}

	virtual void performUpgradeFX() override
	{
		getRA3UpgradeModuleData()->m_upgradeMuxData.performUpgradeFX(getObject());
	}
};
inline RA3UpgradeModule::~RA3UpgradeModule() {}
