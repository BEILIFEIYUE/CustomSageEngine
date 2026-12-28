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
// RA3StorePurchasedUpgradeBehavior.h -- Red Alert 3 1.12
// StorePurchasedUpgradeBehavior (0x77D2A0, 0x7642B0, 0x77D3D0, 0x6E5610,
// 0xA87550) / SAGE 2.0 base module for StorePurchasedUpgradeBehavior.xsd.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/DieModule.h"

#include <vector>

class RA3UpgradeTemplate;

//-------------------------------------------------------------------------------------------------
class RA3StorePurchasedUpgradeBehaviorModuleData : public BehaviorModuleData
{
public:
	UnsignedInt m_maxPlayerUpgrades = 0;

	RA3StorePurchasedUpgradeBehaviorModuleData() = default;
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3StorePurchasedUpgradeBehavior : public BehaviorModule,
                                         public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3StorePurchasedUpgradeBehavior, "RA3StorePurchasedUpgradeBehavior")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3StorePurchasedUpgradeBehavior, RA3StorePurchasedUpgradeBehaviorModuleData)

public:
	RA3StorePurchasedUpgradeBehavior(Thing *thing, const ModuleData *moduleData);

	static Int getInterfaceMask() { return MODULEINTERFACE_DIE; }
	virtual DieModuleInterface *getDie() override { return this; }

	static RA3StorePurchasedUpgradeBehavior *of(const Object *obj);

	Bool hasRoomForUpgrade() const;
	UnsignedInt getStoredUpgradeCount() const { return (UnsignedInt)m_storedUpgrades.size(); }
	void recordPurchasedUpgrade(const RA3UpgradeTemplate *upgrade);
	void clearStoredUpgrades();

	virtual void onDie(const DamageInfo *damageInfo) override;
	virtual void onDelete() override;

protected:
	std::vector<AsciiString> m_storedUpgrades;
};
