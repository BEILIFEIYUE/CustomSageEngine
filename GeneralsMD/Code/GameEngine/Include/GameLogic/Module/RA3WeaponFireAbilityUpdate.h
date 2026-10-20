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
// RA3WeaponFireAbilityUpdate.h -- OpenCNC (Red Alert 3, R5.9): Red Alert 3's WeaponFireSpecialAbilityUpdate. Its special
// power (a SpecialPowerModule with UpdateModuleStartsAttack), at a unit, at a place or at none (around itself): the
// object goes within StartAbilityRange of the target, unpacks (UnpackTime, UnpackConditions on), fires its special
// weapon once (at the target, the place, or where it stands), the power reloads from then; then packs (PackTime, busy at
// least BusyTime). Yuriko's psychic blast, Natasha's pilot snipe, the war bear's roar...
//
//   Behavior = RA3WeaponFireAbilityUpdate ModuleTag_RA3WeaponFire1
//     SpecialPowerTemplate = RA3_SpecialPower_PilotSnipe
//     Weapon = RA3_SovietCommandoPilotSnipeWeapon
//     StartAbilityRange = 500
//     UnpackTime = 1000
//     PackTime = 0
//     BusyTime = 200
//     UnpackConditions = USER_1
//     TriggerSound = SOV_Sickle_MoveLeapMS
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/ModelState.h"
#include "GameLogic/Module/SpecialPowerUpdateModule.h"

class SpecialPowerTemplate;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3WeaponFireAbilityUpdateModuleData : public UpdateModuleData
{
public:
	const SpecialPowerTemplate *m_specialPowerTemplate = nullptr;
	const WeaponTemplate *m_weapon = nullptr;
	Real m_startAbilityRange = 10000000.0f;
	UnsignedInt m_unpackTime = 0;       ///< frames
	UnsignedInt m_packTime = 0;
	UnsignedInt m_busyTime = 0;
	ModelConditionFlags m_unpackConditions;
	AsciiString m_triggerSound;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3WeaponFireAbilityUpdate : public SpecialPowerUpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3WeaponFireAbilityUpdate, "RA3WeaponFireAbilityUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3WeaponFireAbilityUpdate, RA3WeaponFireAbilityUpdateModuleData )

public:
	RA3WeaponFireAbilityUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual SpecialPowerUpdateInterface *getSpecialPowerUpdateInterface() override { return this; }

	// SpecialPowerUpdateInterface
	virtual Bool initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool isSpecialAbility() const override { return TRUE; }
	virtual Bool isSpecialPower() const override { return TRUE; }
	virtual Bool isActive() const override { return m_state != STATE_IDLE; }
	virtual CommandOption getCommandOption() const override { return (CommandOption)0; }
	virtual Bool doesSpecialPowerHaveOverridableDestinationActive() const override { return FALSE; }
	virtual Bool doesSpecialPowerHaveOverridableDestination() const override { return FALSE; }
	virtual void setSpecialPowerOverridableDestination( const Coord3D * ) override {}
	virtual Bool isPowerCurrentlyInUse( const CommandButton * = nullptr ) const override { return m_state != STATE_IDLE; }

	virtual UpdateSleepTime update() override;

private:
	enum State { STATE_IDLE, STATE_APPROACH, STATE_UNPACK, STATE_PACK };

	/// where it is aimed now (the target's position, the place, or its own); FALSE when the target is gone
	Bool aimPoint( Coord3D &out ) const;
	void finish();

	Int m_state;
	ObjectID m_target;
	Coord3D m_targetPos;
	Bool m_atPos;               ///< aimed at m_targetPos (else at m_target, or at none)
	Bool m_moving;              ///< told to move into range
	UnsignedInt m_stateEnd;     ///< frame the unpacking or packing ends
};
