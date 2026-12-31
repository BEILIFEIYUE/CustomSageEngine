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
// RA3SalvageCrateCollide.h -- 1:1 Red Alert 3 module for
// SalvageCrateCollide.xsd (completely decoupled from Zero Hour
// SalvageCrateCollide).
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/RA3CrateCollide.h"

class Thing;

//-------------------------------------------------------------------------------------------------
class RA3SalvageCrateCollideModuleData : public RA3CrateCollideModuleData
{
public:
	Real m_weaponChance = 0.0f;
	Real m_levelChance = 0.0f;
	Real m_moneyChance = 1.0f;
	Int m_minimumMoney = 1000;
	Int m_maximumMoney = 1000;
	Real m_levelUpRadius = 0.0f;
	Bool m_allowAIPickup = TRUE;
	Bool m_anyUnitPickup = TRUE;

	RA3SalvageCrateCollideModuleData() {}

	static void buildFieldParse(MultiIniFieldParse &p)
	{
		RA3CrateCollideModuleData::buildFieldParse(p);
		static const FieldParse dataFieldParse[] =
		{
			{ "WeaponChance", INI::parsePercentToReal, nullptr, offsetof(RA3SalvageCrateCollideModuleData, m_weaponChance) },
			{ "LevelChance", INI::parsePercentToReal, nullptr, offsetof(RA3SalvageCrateCollideModuleData, m_levelChance) },
			{ "MoneyChance", INI::parsePercentToReal, nullptr, offsetof(RA3SalvageCrateCollideModuleData, m_moneyChance) },
			{ "MinMoney", INI::parseInt, nullptr, offsetof(RA3SalvageCrateCollideModuleData, m_minimumMoney) },
			{ "MaxMoney", INI::parseInt, nullptr, offsetof(RA3SalvageCrateCollideModuleData, m_maximumMoney) },
			{ "LevelUpRadius", INI::parseReal, nullptr, offsetof(RA3SalvageCrateCollideModuleData, m_levelUpRadius) },
			{ "AllowAIPickup", INI::parseBool, nullptr, offsetof(RA3SalvageCrateCollideModuleData, m_allowAIPickup) },
			{ "RA3AnyUnitPickup", INI::parseBool, nullptr, offsetof(RA3SalvageCrateCollideModuleData, m_anyUnitPickup) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		p.add(dataFieldParse);
	}
};

//-------------------------------------------------------------------------------------------------
class RA3SalvageCrateCollide : public RA3CrateCollide
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE(RA3SalvageCrateCollide, "RA3SalvageCrateCollide")
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA(RA3SalvageCrateCollide, RA3SalvageCrateCollideModuleData)

public:
	RA3SalvageCrateCollide(Thing *thing, const ModuleData *moduleData);
	// virtual destructor prototype provided by memory pool declaration

	virtual Bool isSalvageCrateCollide() const override { return TRUE; }

protected:
	virtual Bool isValidToExecute(const Object *other) const override;
	virtual Bool executeCrateBehavior(Object *other) override;

private:
	Bool eligibleForLevel(Object *other) const;
	Bool testLevelChance() const;
	void doLevelGain(Object *other);
	void doMoney(Object *other);
	Bool isValidToExecuteOld(const Object *other) const;
	Bool executeCrateBehaviorOld(Object *other);
};
