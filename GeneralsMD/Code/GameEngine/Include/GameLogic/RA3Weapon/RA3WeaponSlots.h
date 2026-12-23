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

// FILE: RA3WeaponSlots.h //////////////////////////////////////////////////////////////////////////
// Desc:   the engine slots of SAGE 2 weapons: twelve, the first three being Zero Hour's
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#include "Common/GameType.h"
#include "Common/INI.h"

inline constexpr Int RA3_WEAPONSLOT_COUNT = 12;

inline constexpr WeaponSlotType RA3_WEAPON_4 = (WeaponSlotType)3;
inline constexpr WeaponSlotType RA3_WEAPON_5 = (WeaponSlotType)4;
inline constexpr WeaponSlotType RA3_WEAPON_6 = (WeaponSlotType)5;
inline constexpr WeaponSlotType RA3_WEAPON_7 = (WeaponSlotType)6;
inline constexpr WeaponSlotType RA3_WEAPON_8 = (WeaponSlotType)7;
inline constexpr WeaponSlotType RA3_WEAPON_9 = (WeaponSlotType)8;
inline constexpr WeaponSlotType RA3_WEAPON_10 = (WeaponSlotType)9;
inline constexpr WeaponSlotType RA3_WEAPON_11 = (WeaponSlotType)10;
inline constexpr WeaponSlotType RA3_WEAPON_12 = (WeaponSlotType)11;

/// TheWeaponSlotTypeNames with SAGE 2's slots
inline constexpr const char *TheRA3WeaponSlotTypeNames[] =
{
	"PRIMARY", "SECONDARY", "TERTIARY",
	"RA3_SLOT4", "RA3_SLOT5", "RA3_SLOT6", "RA3_SLOT7", "RA3_SLOT8", "RA3_SLOT9", "RA3_SLOT10", "RA3_SLOT11", "RA3_SLOT12",
	nullptr
};
static_assert(ARRAY_SIZE(TheRA3WeaponSlotTypeNames) == RA3_WEAPONSLOT_COUNT + 1, "Incorrect array size");

/// TheWeaponSlotTypeNamesLookupList with SAGE 2's slots
inline constexpr LookupListRec TheRA3WeaponSlotTypeNamesLookupList[] =
{
	{ "PRIMARY", 0 }, { "SECONDARY", 1 }, { "TERTIARY", 2 },
	{ "RA3_SLOT4", 3 }, { "RA3_SLOT5", 4 }, { "RA3_SLOT6", 5 }, { "RA3_SLOT7", 6 }, { "RA3_SLOT8", 7 }, { "RA3_SLOT9", 8 },
	{ "RA3_SLOT10", 9 }, { "RA3_SLOT11", 10 }, { "RA3_SLOT12", 11 },
	{ nullptr, 0 }
};
static_assert(ARRAY_SIZE(TheRA3WeaponSlotTypeNamesLookupList) == RA3_WEAPONSLOT_COUNT + 1, "Incorrect array size");
