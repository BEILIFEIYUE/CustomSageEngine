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
// RA3WeaponStatuses.h -- OpenCNC (Red Alert 3, R5.9): the statuses an object comes into and out of that its weapons
// depend on (Red Alert 3's Weapon ObjectStatus / ForbiddenObjectStatus). Each has one of the engine's weapon set flags
// RA3_STATUS_1..8, in the order listed, which the imported weapon sets name (one set for each combination). Whatever
// changes such a status calls set(): the submarines (SUBMERGED, SURFACED: AIUpdateInterface), the upgrades
// (WEAPON_UPGRADED_01..03: RA3StatusBitsUpgrade), the containers (CONTAINER_OCCUPIED: OpenContain), the toggle
// abilities (GENERIC_TOGGLE_STATE...: RA3ToggleAbilityUpdate). Initial: those on from the start.
// (R5.9 (4)) It also keeps every Red Alert 3 status the object has (any of Red Alert 3's 223, whether its weapons depend
// on it or not: the attribute modifiers', the abilities'), for what checks them (an AutoHealBehavior that needs
// GENERIC_TOGGLE_STATE: the Tsunami tank's nano armor). Every Red Alert 3 object has one.
//
//   Behavior = RA3WeaponStatuses ModuleTag_RA3WeaponStatuses
//     Statuses = GENERIC_TOGGLE_STATE WEAPON_UPGRADED_01
//     Initial = GENERIC_TOGGLE_STATE
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3WeaponStatusesModuleData : public UpdateModuleData
{
public:
	std::vector<AsciiString> m_statuses;
	std::vector<AsciiString> m_initial;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3WeaponStatuses : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3WeaponStatuses, "RA3WeaponStatuses" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3WeaponStatuses, RA3WeaponStatusesModuleData )

public:
	RA3WeaponStatuses( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// a status (Red Alert 3's name) on or off: kept, and for the object's weapons its weapon set flag; FALSE when the
	/// object has none of these modules or the name is not one of Red Alert 3's
	static Bool set(Object *obj, const char *status, Bool on);
	/// whether the status (Red Alert 3's name) is on
	static Bool isOn(const Object *obj, const char *status);
	/// Red Alert 3's index of a status name (Sage::ObjectStatusNames), -1 when unknown
	static Int statusIndex(const char *status);

	/// the status's index (its flag RA3_STATUS_<index + 1>), -1 when not listed
	Int slotOf(const char *status) const;

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override { return UPDATE_SLEEP_FOREVER; }

private:
	enum { STATUS_WORDS = 8 };	///< 256 bits: Red Alert 3 has 223 statuses
	UnsignedInt m_on[STATUS_WORDS];
};
