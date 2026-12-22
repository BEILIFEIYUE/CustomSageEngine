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
// RA3FireWeaponWhenDeadBehavior.h -- 1:1 module for FireWeaponWhenDeadBehavior.xsd
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/RA3DieModule.h"
#include "GameLogic/Module/RA3UpgradeModule.h"

#include <utility>
#include <vector>

class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3FireWeaponWhenDeadBehaviorModuleData : public BehaviorModuleData
{
public:
	RA3UpgradeMuxData m_upgradeMuxData;
	Bool m_initiallyActive = FALSE;
	RA3DieMuxData m_dieMuxData;
	const WeaponTemplate *m_deathWeapon = nullptr;
	Bool m_atDestination = FALSE;
	Bool m_killerIsSource = FALSE;
	Bool m_fireAtGround = FALSE;
	KindOfMaskType m_focusFireKindOf;
	std::vector<std::pair<Int, DeathTypeFlags> > m_fireChance;

	RA3FireWeaponWhenDeadBehaviorModuleData()
	{
		m_focusFireKindOf.clear();
	}

	static void parseFireChance(INI *ini, void *instance, void *store, const void *userData);
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3FireWeaponWhenDeadBehavior : public BehaviorModule,
                                      public UpgradeMux,
                                      public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3FireWeaponWhenDeadBehavior, "RA3FireWeaponWhenDeadBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3FireWeaponWhenDeadBehavior, RA3FireWeaponWhenDeadBehaviorModuleData)

public:
	RA3FireWeaponWhenDeadBehavior(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return BehaviorModule::getInterfaceMask() | MODULEINTERFACE_UPGRADE | MODULEINTERFACE_DIE; }

	virtual UpgradeModuleInterface *getUpgrade() override { return this; }
	virtual DieModuleInterface *getDie() override { return this; }

	virtual void onDie(const DamageInfo *damageInfo) override;

protected:
	virtual void upgradeImplementation() override {}

	virtual void getUpgradeActivationMasks(UpgradeMaskType &activation, UpgradeMaskType &conflicting) const override
	{
		getRA3FireWeaponWhenDeadBehaviorModuleData()->m_upgradeMuxData.getUpgradeActivationMasks(activation, conflicting);
	}

	virtual void performUpgradeFX() override
	{
		getRA3FireWeaponWhenDeadBehaviorModuleData()->m_upgradeMuxData.performUpgradeFX(getObject());
	}

	virtual void processUpgradeRemoval() override
	{
		getRA3FireWeaponWhenDeadBehaviorModuleData()->m_upgradeMuxData.muxDataProcessUpgradeRemoval(getObject());
	}

	virtual Bool requiresAllActivationUpgrades() const override
	{
		return getRA3FireWeaponWhenDeadBehaviorModuleData()->m_upgradeMuxData.m_requiresAllTriggers;
	}

	Bool isUpgradeActive() const { return isAlreadyUpgraded(); }

	virtual Bool isSubObjectsUpgrade() override { return FALSE; }
};
