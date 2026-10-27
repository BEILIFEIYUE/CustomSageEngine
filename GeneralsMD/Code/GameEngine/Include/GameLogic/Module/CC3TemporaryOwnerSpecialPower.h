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
// CC3TemporaryOwnerSpecialPower.h -- OpenCNC (Command & Conquer 3, Kane's Wrath: multi-game 1.3.17b): mind control.
//
// CC3TemporaryOwnerSpecialPower (the games' TemporaryOwnerSpecialPower, switched on by an ActivateModuleSpecialPower: the
// importer's RA3SpecialAbilityUpdate with this power as its ChainedPower): the Scrin Mastermind's manipulator, the
// Traveler-59 cultist's mind control. Used at a unit its Filter takes (the activating power's targets: its template's
// ObjectFilter and DisallowedTargetObjectStatus), that unit is its user's player's for now (Object::setTemporaryTeam); a
// squad's member: the whole squad (CC3Horde.h). It holds one at a time: the one it held goes back to its own player
// first. When its user dies, the one it holds goes back (if it is still its user's); one that dies is let go.
//
//   Behavior = CC3TemporaryOwnerSpecialPower ModuleTag_CC3TemporaryOwner1
//     SpecialPowerTemplate = CC3_SpecialPowerDummyTriggered3
//     Filter = ALL -BRIDGE -WALL_HUB ENEMIES NEUTRAL -THING:CC3_GDICommando -STATUS:UNATTACKABLE
//     StartsReady = Yes
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/DieModule.h"
#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/WeaponEffect.h"

//-------------------------------------------------------------------------------------------------
class CC3TemporaryOwnerSpecialPowerModuleData : public SpecialPowerModuleData
{
public:
	WeaponObjectFilter m_filter;

	CC3TemporaryOwnerSpecialPowerModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3TemporaryOwnerSpecialPower : public SpecialPowerModule, public DieModuleInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3TemporaryOwnerSpecialPower, "CC3TemporaryOwnerSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3TemporaryOwnerSpecialPower, CC3TemporaryOwnerSpecialPowerModuleData )

public:
	CC3TemporaryOwnerSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	static Int getInterfaceMask() { return SpecialPowerModule::getInterfaceMask() | (MODULEINTERFACE_DIE); }

	virtual DieModuleInterface* getDie() override { return this; }
	virtual void onDie( const DamageInfo *damageInfo ) override;

	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;

	/// the one it holds now (a squad, for its members too); INVALID_ID: none
	ObjectID getControlled() const { return m_controlled; }

private:
	/// the one it holds goes back to its own player (if it is still its user's player's)
	void release();

	ObjectID m_controlled;
};
