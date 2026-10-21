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
//   RA3StatusBitsUpgrade           Red Alert 3's StatusBitsUpgrade: sets and clears statuses (Red Alert 3's names): for
//                                  the object's weapons (RA3WeaponStatuses: WEAPON_UPGRADED_01..03, the heroic weapons),
//                                  and the engine's status of that name, if it has one.
//     StatusToSet = WEAPON_UPGRADED_01
//     StatusToClear = ...
//   RA3WeaponSetUpgrade            (R5.8) its weapons that need an upgrade (a WeaponSetUpdate's Weapon Upgrade=...): the
//                                  engine weapon sets for "this upgrade" have the flags RA3_UPGRADE_BIT0..4 of its
//                                  Index (1..31) in binary, which this sets while the object has the upgrade; the
//                                  IFV's and the Multigunner turret's weapon for who is inside (the passengers give the
//                                  upgrades: OpenContain's PassengerUpgrade)
//     Index = 3
//   RA3TechUpgrade                 (R6.5) Red Alert 3's TechUpgrade: the upgrade that starts it (the Allied construction
//                                  yard's security clearance, Upgrade_AlliedTech2) goes to those Objects of its own or
//                                  its allies within Radius (Rectangular: a square, |dx| and |dy|), the factories.
//     TriggeredBy = RA3_Upgrade_AlliedTech2
//     Radius = 600
//     Rectangular = Yes
//     Objects = AlliedBarracks AlliedWarFactory ...
//   RA3TechUpgradeReceiver         (R6.5) Red Alert 3's TechUpgradeReceiver (a create module): finished, the factory
//                                  takes Upgrade when one of the Sources within Radius has it
//     Upgrade = RA3_Upgrade_AlliedTech2
//     Radius = 600
//     Rectangular = Yes
//     Sources = AlliedConstructionYard AlliedOutpost
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/CreateModule.h"
#include "GameLogic/Module/UpgradeModule.h"

#include <vector>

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

//-------------------------------------------------------------------------------------------------
class RA3WeaponSetUpgradeModuleData : public UpgradeModuleData
{
public:
	Int m_index;

	RA3WeaponSetUpgradeModuleData() : m_index(0) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3WeaponSetUpgrade : public UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3WeaponSetUpgrade, "RA3WeaponSetUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3WeaponSetUpgrade, RA3WeaponSetUpgradeModuleData );

public:
	RA3WeaponSetUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	/// the upgrade is gone (Object::removeUpgrade): its weapons too, when they are the ones on
	virtual Bool resetUpgrade( const UpgradeMaskType& keyMask ) override;

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return false; }
};

//-------------------------------------------------------------------------------------------------
class RA3TechUpgradeModuleData : public UpgradeModuleData
{
public:
	Real m_radius;
	Bool m_rectangular;
	std::vector<AsciiString> m_objects;

	RA3TechUpgradeModuleData() : m_radius(0), m_rectangular(FALSE) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3TechUpgrade : public UpgradeModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TechUpgrade, "RA3TechUpgrade" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TechUpgrade, RA3TechUpgradeModuleData );

public:
	RA3TechUpgrade( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	/// whether a place is within its reach of that object (a circle, or a square)
	static Bool within(const Object *from, const Coord3D &pos, Real radius, Bool rectangular);

protected:
	virtual void upgradeImplementation() override;
	virtual Bool isSubObjectsUpgrade() override { return false; }
};

//-------------------------------------------------------------------------------------------------
class RA3TechUpgradeReceiverModuleData : public BehaviorModuleData
{
public:
	AsciiString m_upgrade;
	Real m_radius;
	Bool m_rectangular;
	std::vector<AsciiString> m_sources;

	RA3TechUpgradeReceiverModuleData() : m_radius(0), m_rectangular(FALSE) {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

class RA3TechUpgradeReceiver : public CreateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3TechUpgradeReceiver, "RA3TechUpgradeReceiver" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3TechUpgradeReceiver, RA3TechUpgradeReceiverModuleData );

public:
	RA3TechUpgradeReceiver( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype defined by MemoryPoolObject

	virtual void onCreate() override {}
	virtual void onBuildComplete() override;
};
