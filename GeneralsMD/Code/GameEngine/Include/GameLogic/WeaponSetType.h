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

// WeaponSetType.h ////////////////////////////////////////////////////////////////////////////////
// Part of header detangling
// JKMCD Aug 2002

#pragma once

//-------------------------------------------------------------------------------------------------
// IMPORTANT NOTE: you should endeavor to set up states such that the most "normal"
// state is defined by the bit being off. That is, the typical "normal" condition
// has all condition flags set to zero.
//
// IMPORTANT NOTE #2: if you add or modify this list, be sure to update TheWeaponSetNames,
// *and* TheWeaponSetTypeToModelConditionTypeMap!
//
enum WeaponSetType CPP_11(: Int)
{
	// The access and use of this enum has the bit shifting built in, so this is a 0,1,2,3,4,5 enum
	WEAPONSET_VETERAN		= 0,
	WEAPONSET_ELITE,
	WEAPONSET_HERO,
	WEAPONSET_PLAYER_UPGRADE,			// This weapon set flag comes from a purchased upgrade to the player
	WEAPONSET_CRATEUPGRADE_ONE,
	WEAPONSET_CRATEUPGRADE_TWO,
	WEAPONSET_VEHICLE_HIJACK,
	WEAPONSET_CARBOMB,
	WEAPONSET_MINE_CLEARING_DETAIL,
	WEAPONSET_RIDER1, //Kris: Added these for different combat-bike riders
	WEAPONSET_RIDER2,
	WEAPONSET_RIDER3,
	WEAPONSET_RIDER4,
	WEAPONSET_RIDER5,
	WEAPONSET_RIDER6,
	WEAPONSET_RIDER7,
	WEAPONSET_RIDER8,
	WEAPONSET_RA3_STATUS_1,		// OpenCNC (Red Alert 3, R5.9): a status the object's weapons depend on, each object's own
	WEAPONSET_RA3_STATUS_2,		// (RA3WeaponStatuses: SUBMERGED, WEAPON_UPGRADED_01, GENERIC_TOGGLE_STATE...)
	WEAPONSET_RA3_STATUS_3,
	WEAPONSET_RA3_STATUS_4,
	WEAPONSET_RA3_STATUS_5,
	WEAPONSET_RA3_STATUS_6,
	WEAPONSET_RA3_STATUS_7,
	WEAPONSET_RA3_STATUS_8,
	WEAPONSET_RA3_UPGRADE_BIT0,		// OpenCNC (Red Alert 3, R5.8): which of its weapon upgrades it has, 1..31 in binary
	WEAPONSET_RA3_UPGRADE_BIT1,		// (RA3WeaponSetUpgrade: the IFV's weapon by who is inside)
	WEAPONSET_RA3_UPGRADE_BIT2,
	WEAPONSET_RA3_UPGRADE_BIT3,
	WEAPONSET_RA3_UPGRADE_BIT4,

	WEAPONSET_COUNT
};

/// WeaponSetFlags::s_bitNameList's names of the flags after WEAPONSET_RIDER8
#define WEAPONSET_EXTENSION_NAMES \
	"RA3_STATUS_1", "RA3_STATUS_2", "RA3_STATUS_3", "RA3_STATUS_4", "RA3_STATUS_5", "RA3_STATUS_6", "RA3_STATUS_7", "RA3_STATUS_8", \
	"RA3_UPGRADE_BIT0", "RA3_UPGRADE_BIT1", "RA3_UPGRADE_BIT2", "RA3_UPGRADE_BIT3", "RA3_UPGRADE_BIT4",
