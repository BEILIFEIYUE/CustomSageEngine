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

////////////////////////////////////////////////////////////////////////////////
//																																						//
//  (c) 2001-2003 Electronic Arts Inc.																				//
//																																						//
////////////////////////////////////////////////////////////////////////////////

// FILE: FireWeaponWhenDeadBehavior.h /////////////////////////////////////////////////////////////////////////
// Author: Colin Day, December 2001
// Desc:   Update that will count down a lifetime and destroy object when it reaches zero
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

// INCLUDES ///////////////////////////////////////////////////////////////////////////////////////

#include "GameLogic/Module/BehaviorModule.h"
#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/UpgradeModule.h"


//-------------------------------------------------------------------------------------------------
class FireWeaponWhenDeadBehaviorModuleData : public BehaviorModuleData
{
public:
	UpgradeMuxData				m_upgradeMuxData;
	Bool									m_initiallyActive;
	DieMuxData						m_dieMuxData;
	const WeaponTemplate* m_deathWeapon;						///< fire this weapon when we are damaged
	Bool									m_ra3AtDestination;				///< OpenCNC (Red Alert 3, R5.11): a projectile's, at where it was going (ContinueToBezierDestination: the V4's MIRV)
	Bool									m_ra3KillerIsSource;			///< OpenCNC (Red Alert 3, R5.11): fired by its killer (UseMyKillerAsWeaponSource: a catalyst chain)
	Bool									m_ra3FireAtGround;				///< OpenCNC (RAU 0x007A7030, +143 FireAtGround): snap fire Z to water/ground height
	KindOfMaskType				m_ra3FocusFireKindOf;			///< OpenCNC (Red Alert 3, r26 D S-7): FocusFireKindOfFlag (7A0C90)
	/// OpenCNC (rules 4, E128 12-01, NBM-15; 7A0C90, E1) WeaponFireProbability (RA3FireChance = <percentage> <deaths>): its
	/// ChancePercentage and DeathType, in order
	std::vector< std::pair<Int, DeathTypeFlags> > m_ra3FireChance;
	static void parseRA3FireChance( INI *ini, void *instance, void *store, const void *userData );

	FireWeaponWhenDeadBehaviorModuleData()
	{
		m_initiallyActive = false;
		m_deathWeapon = nullptr;
		m_ra3AtDestination = false;
		m_ra3KillerIsSource = false;
		m_ra3FireAtGround = false;
		m_ra3FocusFireKindOf.clear();
	}

	static void buildFieldParse(MultiIniFieldParse& p)
	{
		static const FieldParse dataFieldParse[] =
		{
			{ "StartsActive",	INI::parseBool, nullptr, offsetof( FireWeaponWhenDeadBehaviorModuleData, m_initiallyActive ) },
			{ "DeathWeapon", INI::parseWeaponTemplate,	nullptr, offsetof( FireWeaponWhenDeadBehaviorModuleData, m_deathWeapon ) },
			{ "RA3AtDestination", INI::parseBool, nullptr, offsetof( FireWeaponWhenDeadBehaviorModuleData, m_ra3AtDestination ) },
			{ "RA3KillerIsSource", INI::parseBool, nullptr, offsetof( FireWeaponWhenDeadBehaviorModuleData, m_ra3KillerIsSource ) },
			{ "RA3FireAtGround", INI::parseBool, nullptr, offsetof( FireWeaponWhenDeadBehaviorModuleData, m_ra3FireAtGround ) },
			{ "RA3FocusFireKindOf", KindOfMaskType::parseFromINI, nullptr, offsetof( FireWeaponWhenDeadBehaviorModuleData, m_ra3FocusFireKindOf ) },
			{ "RA3FireChance", FireWeaponWhenDeadBehaviorModuleData::parseRA3FireChance, nullptr, offsetof( FireWeaponWhenDeadBehaviorModuleData, m_ra3FireChance ) },
			{ nullptr, nullptr, nullptr, 0 }
		};

		BehaviorModuleData::buildFieldParse(p);
		p.add(dataFieldParse);
		p.add(UpgradeMuxData::getFieldParse(), offsetof( FireWeaponWhenDeadBehaviorModuleData, m_upgradeMuxData ));
		p.add(DieMuxData::getFieldParse(), offsetof( FireWeaponWhenDeadBehaviorModuleData, m_dieMuxData ));
	}
};

//-------------------------------------------------------------------------------------------------
//-------------------------------------------------------------------------------------------------
class FireWeaponWhenDeadBehavior : public BehaviorModule,
																	 public UpgradeMux,
																	 public DieModuleInterface
{

	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( FireWeaponWhenDeadBehavior, "FireWeaponWhenDeadBehavior" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( FireWeaponWhenDeadBehavior, FireWeaponWhenDeadBehaviorModuleData )

public:

	FireWeaponWhenDeadBehavior( Thing *thing, const ModuleData* moduleData );
	// virtual destructor prototype provided by memory pool declaration

	// module methods
	static Int getInterfaceMask() { return BehaviorModule::getInterfaceMask() | (MODULEINTERFACE_UPGRADE) | (MODULEINTERFACE_DIE); }

	// BehaviorModule
	virtual UpgradeModuleInterface* getUpgrade() override { return this; }
	virtual DieModuleInterface* getDie() override { return this; }

	// DamageModuleInterface
	virtual void onDie( const DamageInfo *damageInfo ) override;

protected:

	virtual void upgradeImplementation() override
	{
		// nothing!
	}

	virtual void getUpgradeActivationMasks(UpgradeMaskType& activation, UpgradeMaskType& conflicting) const override
	{
		getFireWeaponWhenDeadBehaviorModuleData()->m_upgradeMuxData.getUpgradeActivationMasks(activation, conflicting);
	}

	virtual void performUpgradeFX() override
	{
		getFireWeaponWhenDeadBehaviorModuleData()->m_upgradeMuxData.performUpgradeFX(getObject());
	}

	virtual void processUpgradeRemoval() override
	{
		// I can't take it any more.  Let the record show that I think the UpgradeMux multiple inheritance is CRAP.
		getFireWeaponWhenDeadBehaviorModuleData()->m_upgradeMuxData.muxDataProcessUpgradeRemoval(getObject());
	}

	virtual Bool requiresAllActivationUpgrades() const override
	{
		return getFireWeaponWhenDeadBehaviorModuleData()->m_upgradeMuxData.m_requiresAllTriggers;
	}

	Bool isUpgradeActive() const { return isAlreadyUpgraded(); }

	virtual Bool isSubObjectsUpgrade() override { return false; }

};
