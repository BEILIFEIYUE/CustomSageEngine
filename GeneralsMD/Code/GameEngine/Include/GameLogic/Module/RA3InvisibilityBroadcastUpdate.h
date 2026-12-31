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
// RA3InvisibilityBroadcastUpdate.h -- CustomSageEngine (Red Alert 3, R5.10): Red Alert 3's InvisibilityBroadcastUpdate (the
// Mirage tank's field). Every UpdatePeriod while it has all of RequiredStatus (Red Alert 3's statuses), the objects
// within BroadcastRange that Filter takes (itself too if AffectsSelf) are stealthed till a little after the next time:
// the stealth the importer gives every Red Alert 3 infantryman and vehicle (a StealthUpdate GrantedBySpecialPower, kept on
// commands; it goes while they fire). Red Alert 3's give its InvisibilityTemplate to the InvisibilityManager (RA3Invisibility.h).
//
//   Behavior = RA3InvisibilityBroadcastUpdate ModuleTag_RA3InvisibilityBroadcast
//     BroadcastRange = 175
//     UpdatePeriod = 200
//     AffectsSelf = No
//     Filter = ANY +INFANTRY +VEHICLE ALLIES -STATUS:AIRBORNE_TARGET -STATUS:BROADCASTING_INVISIBILITY
//     RequiredStatus = GENERIC_TOGGLE_STATE
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/AsciiString.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3InvisibilityBroadcastUpdateModuleData : public UpdateModuleData
{
public:
	Real m_range = 0.0f;
	UnsignedInt m_period = 30;          ///< frames
	Bool m_affectsSelf = TRUE;
	WeaponObjectFilter m_filter;
	std::vector<AsciiString> m_requiredStatus;
	AsciiString m_invisibilityTemplate;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3InvisibilityBroadcastUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3InvisibilityBroadcastUpdate, "RA3InvisibilityBroadcastUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3InvisibilityBroadcastUpdate, RA3InvisibilityBroadcastUpdateModuleData )

public:
	RA3InvisibilityBroadcastUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override;
	Real getBroadcastRange() const { return getRA3InvisibilityBroadcastUpdateModuleData()->m_range; }
	Bool takes( const Object *o ) const;		///< (6F2690) within its range as the data have it, and one its filter takes
};
