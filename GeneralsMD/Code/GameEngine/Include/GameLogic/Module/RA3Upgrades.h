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
// RA3Upgrades.h -- Red Alert 3's object upgrade modules the engine has no counterpart for (R5.7). Like the engine's,
// each waits for its upgrades (TriggeredBy, ConflictsWith, RequiresAllTriggers):
//
//   RA3LevelUpUpgrade              Red Alert 3's LevelUpUpgrade: the object gains LevelsToGain veterancy levels (the
//                                  experience for them), not past LevelCap (Red Alert 3's ranks: 1 regular .. 4
//                                  heroic). A unit made at a building with the veterancy upgrades starts veteran.
//     LevelsToGain = 1
//     LevelCap = 4
//   RA3AttributeModifierUpgrade    Red Alert 3's AttributeModifierUpgrade: that AttributeModifier on the object
//                                  (RA3AttributeModifierPool), for as long as it lasts (0: for good).
//     AttributeModifier = AttributeMod_AlliedHighTechnologyAttribute
//   RA3StatusBitsUpgrade           Red Alert 3's StatusBitsUpgrade: sets and clears statuses (Red Alert 3's names). One
//                                  with an engine weapon set flag RA3_<name> (WEAPON_UPGRADED_01..03: the heroic
//                                  weapons) sets that; else the engine's status of that name, if it has one.
//     StatusToSet = WEAPON_UPGRADED_01
//     StatusToClear = ...
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpgradeModule.h"

//-------------------------------------------------------------------------------------------------
class RA3LevelUpUpgradeModuleData : public UpgradeModuleData
{
public:
	Int m_levelsToGain;
	Int m_levelCap;

	RA3LevelUpUpgradeModuleData() : m_levelsToGain(1), m_levelCap(4) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3LevelUpUpgrade : public UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3LevelUpUpgrade, "RA3LevelUpUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3LevelUpUpgrade, RA3LevelUpUpgradeModuleData );

public:
	RA3LevelUpUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return false; }
};

//-------------------------------------------------------------------------------------------------
class RA3AttributeModifierUpgradeModuleData : public UpgradeModuleData
{
public:
	AsciiString m_attributeModifier;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3AttributeModifierUpgrade : public UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AttributeModifierUpgrade, "RA3AttributeModifierUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3AttributeModifierUpgrade, RA3AttributeModifierUpgradeModuleData );

public:
	RA3AttributeModifierUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return false; }
};

//-------------------------------------------------------------------------------------------------
class RA3StatusBitsUpgradeModuleData : public UpgradeModuleData
{
public:
	std::vector<AsciiString> m_statusToSet;
	std::vector<AsciiString> m_statusToClear;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3StatusBitsUpgrade : public UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3StatusBitsUpgrade, "RA3StatusBitsUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3StatusBitsUpgrade, RA3StatusBitsUpgradeModuleData );

public:
	RA3StatusBitsUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	/// sets or clears a status by Red Alert 3's name (a weapon set flag RA3_<name>, else the engine's status)
	static void setStatus(Object *obj, const AsciiString &name, Bool on);

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return false; }
};
