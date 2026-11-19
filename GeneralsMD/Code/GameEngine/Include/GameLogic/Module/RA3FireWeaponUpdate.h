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
// RA3FireWeaponUpdate.h -- one FireWeaponNugget of Red Alert 3's FireWeaponUpdate (R5.4): the object fires the
// weapon where it is, InitialDelay after it is made and every Interval after that (once with OneShot). The
// weapon's own aiming and reload do not count (the engine's FireWeaponUpdate waits for them): the Athena
// cannon's beam fires its 20 damage every Red Alert 3 logic frame (1/15 s) for its 2 s.
//
//   Behavior = RA3FireWeaponUpdate ModuleTag_RA3FireWeapon1
//     Weapon = RA3_AthenaCannonWeapon
//     InitialDelay = 100      ; ms (FireDelay)
//     Interval = 67           ; ms (FireInterval, or the weapon's firing and cool-down; at least 1/15 s)
//     OneShot = No
//     (RequiredStatus = GENERIC_TOGGLE_STATE)  (ForbiddenStatus = ...)  (ActiveWhenDisabled = HELD)
//   End
// (R5.13) Its ObjectStatusValidation: it fires only while the object has every RequiredStatus (Red Alert 3's names,
// RA3WeaponStatuses: the Tesla trooper's short circuit, while his toggle is on) and none of the ForbiddenStatus;
// ActiveWhenDisabled: it goes on while disabled so (HELD: the trooper keeps still meanwhile), else not.
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3FireWeaponUpdateModuleData : public UpdateModuleData
{
public:
	AsciiString m_weaponName;
	UnsignedInt m_initialDelay;   ///< logic frames
	UnsignedInt m_initialDelayR4 = ~0u;   ///< (S-A3) rules 4: FireDelay as the original's truncated frames (~0u: not given)
	UnsignedInt m_interval;       ///< logic frames
	Bool m_oneShot;
	std::vector<AsciiString> m_requiredStatus;     ///< (R5.13)
	std::vector<AsciiString> m_forbiddenStatus;
	DisabledMaskType m_activeWhenDisabled;

	RA3FireWeaponUpdateModuleData() : m_initialDelay(0), m_interval(2), m_oneShot(FALSE), m_activeWhenDisabled(DISABLEDMASK_NONE) {}

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3FireWeaponUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3FireWeaponUpdate, "RA3FireWeaponUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3FireWeaponUpdate, RA3FireWeaponUpdateModuleData )

public:
	RA3FireWeaponUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	/// (R5.13) firing while disabled so (ActiveWhenDisabled: the Tesla trooper held in his short circuit)
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return getRA3FireWeaponUpdateModuleData()->m_activeWhenDisabled; }
};
