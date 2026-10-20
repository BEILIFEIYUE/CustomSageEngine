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
// RA3ToggleAbilityUpdate.h -- OpenCNC (Red Alert 3, R5.9): Red Alert 3's ToggleStatusSpecialAbilityUpdate. Its
// special power (a SpecialPowerModule with UpdateModuleStartsAttack) switches the object to its next state; it starts
// in the first. A state: statuses (Red Alert 3's names: for its weapons, RA3WeaponStatuses, and the engine's status of
// that name, if any), model conditions, an armor set flag, an attribute modifier (RA3AttributeModifierPool), a locomotor
// set (the Kirov's afterburners: NORMAL_UPGRADED; leaving it: NORMAL; the Japanese transformers' flying form:
// SUPERSONIC), the sound on entering it. The state is saved with the object. TriggerModifier: an attribute modifier on each
// switch (the transformers': TAKING_OFF USER_3 for 1.6 s, the transformation's animation).
//
//   Behavior = RA3ToggleAbilityUpdate ModuleTag_RA3Toggle1
//     SpecialPowerTemplate = RA3_SpecialPower_ToggleRiotShield
//     State = SOUND:ALL_Peacekeeper_GunModeMS
//     State = STATUS:GENERIC_TOGGLE_STATE CONDITION:USER_6 ARMOR:PLAYER_UPGRADE MODIFIER:AttributeModifier_RiotShield
//     (LOCOMOTOR:NORMAL_UPGRADED ...)
//     (TriggerModifier = AttributeModifier_JapanAntiAirVehicleTransformation)
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/ModelState.h"
#include "GameLogic/Module/SpecialPowerUpdateModule.h"

#include <vector>

class SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class RA3ToggleAbilityUpdateModuleData : public UpdateModuleData
{
public:
	struct State
	{
		std::vector<AsciiString> statuses;
		ModelConditionFlags conditions;
		Int armorSet = -1;
		AsciiString modifier;
		AsciiString sound;
		Int locomotorSet = -1;     ///< LocomotorSetType, -1 none
	};

	const SpecialPowerTemplate *m_specialPowerTemplate = nullptr;
	std::vector<State> m_states;
	AsciiString m_triggerModifier;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3ToggleAbilityUpdate : public SpecialPowerUpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3ToggleAbilityUpdate, "RA3ToggleAbilityUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3ToggleAbilityUpdate, RA3ToggleAbilityUpdateModuleData )

public:
	RA3ToggleAbilityUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual SpecialPowerUpdateInterface *getSpecialPowerUpdateInterface() override { return this; }

	// SpecialPowerUpdateInterface
	virtual Bool initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool isSpecialAbility() const override { return TRUE; }
	virtual Bool isSpecialPower() const override { return TRUE; }
	virtual Bool isActive() const override { return FALSE; }
	virtual CommandOption getCommandOption() const override { return (CommandOption)0; }
	virtual Bool doesSpecialPowerHaveOverridableDestinationActive() const override { return FALSE; }
	virtual Bool doesSpecialPowerHaveOverridableDestination() const override { return FALSE; }
	virtual void setSpecialPowerOverridableDestination( const Coord3D * ) override {}
	virtual Bool isPowerCurrentlyInUse( const CommandButton * = nullptr ) const override { return FALSE; }

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override { return UPDATE_SLEEP_FOREVER; }

	/// the state it is in (0: the first)
	Int getState() const { return m_state; }

private:
	void applyState( Int state, Bool on );

	Int m_state;
};
