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

// FILE: BitFlags.cpp ///////////////////////////////////////////////////////////
//
// Used to set detail levels of various game systems.
//  Steven Johnson, Sept 2002
//
//
///////////////////////////////////////////////////////////////////////////////

#include "PreRTS.h"	// This must go first in EVERY cpp file in the GameEngine

#include "Common/BitFlags.h"
#include "Common/BitFlagsIO.h"
#include "Common/ModelState.h"
#include "GameLogic/ArmorSet.h"

template<>
const char* const ModelConditionFlags::s_bitNameList[] =
{
	"TOPPLED",
	"FRONTCRUSHED",
	"BACKCRUSHED",
	"DAMAGED",
	"REALLYDAMAGED",
	"RUBBLE",
	"SPECIAL_DAMAGED",
	"NIGHT",
	"SNOW",
	"PARACHUTING",
	"GARRISONED",
	"ENEMYNEAR",
	"WEAPONSET_VETERAN",
	"WEAPONSET_ELITE",
	"WEAPONSET_HERO",
	"WEAPONSET_CRATEUPGRADE_ONE",
	"WEAPONSET_CRATEUPGRADE_TWO",
	"WEAPONSET_PLAYER_UPGRADE",
	"DOOR_1_OPENING",
	"DOOR_1_CLOSING",
	"DOOR_1_WAITING_OPEN",
	"DOOR_1_WAITING_TO_CLOSE",
	"DOOR_2_OPENING",
	"DOOR_2_CLOSING",
	"DOOR_2_WAITING_OPEN",
	"DOOR_2_WAITING_TO_CLOSE",
	"DOOR_3_OPENING",
	"DOOR_3_CLOSING",
	"DOOR_3_WAITING_OPEN",
	"DOOR_3_WAITING_TO_CLOSE",
	"DOOR_4_OPENING",
	"DOOR_4_CLOSING",
	"DOOR_4_WAITING_OPEN",
	"DOOR_4_WAITING_TO_CLOSE",
	"ATTACKING",
	"PREATTACK_A",
	"FIRING_A",
	"BETWEEN_FIRING_SHOTS_A",
	"RELOADING_A",
	"PREATTACK_B",
	"FIRING_B",
	"BETWEEN_FIRING_SHOTS_B",
	"RELOADING_B",
	"PREATTACK_C",
	"FIRING_C",
	"BETWEEN_FIRING_SHOTS_C",
	"RELOADING_C",
	"TURRET_ROTATE",
	"POST_COLLAPSE",
	"MOVING",
	"DYING",
	"AWAITING_CONSTRUCTION",
	"PARTIALLY_CONSTRUCTED",
	"ACTIVELY_BEING_CONSTRUCTED",
	"PRONE",
	"FREEFALL",
	"ACTIVELY_CONSTRUCTING",
	"CONSTRUCTION_COMPLETE",
	"RADAR_EXTENDING",
	"RADAR_UPGRADED",
	"PANICKING",	// yes, it's spelled with a "k". look it up.
	"AFLAME",
	"SMOLDERING",
	"BURNED",
	"DOCKING",
	"DOCKING_BEGINNING",
	"DOCKING_ACTIVE",
	"DOCKING_ENDING",
	"CARRYING",
	"FLOODED",
	"LOADED",
	"JETAFTERBURNER",
	"JETEXHAUST",
	"PACKING",
	"UNPACKING",
	"DEPLOYED",
	"OVER_WATER",
	"POWER_PLANT_UPGRADED",
	"CLIMBING",
	"SOLD",
#ifdef ALLOW_SURRENDER
	"SURRENDER",
#endif
	"RAPPELLING",
	"ARMED",
	"POWER_PLANT_UPGRADING",

	"SPECIAL_CHEERING",

	"CONTINUOUS_FIRE_SLOW",
	"CONTINUOUS_FIRE_MEAN",
	"CONTINUOUS_FIRE_FAST",

	"RAISING_FLAG",
	"CAPTURED",

	"EXPLODED_FLAILING",
	"EXPLODED_BOUNCING",
	"SPLATTED",

	"USING_WEAPON_A",
	"USING_WEAPON_B",
	"USING_WEAPON_C",

	"PREORDER",

	"CENTER_TO_LEFT",
	"LEFT_TO_CENTER",
	"CENTER_TO_RIGHT",
	"RIGHT_TO_CENTER",

	"RIDER1",	//Kris: Added these for different combat-bike riders, but feel free to use these for anything.
	"RIDER2",
	"RIDER3",
	"RIDER4",
	"RIDER5",
	"RIDER6",
	"RIDER7",
	"RIDER8",

  "STUNNED_FLAILING", // Daniel Teh's idea, added by Lorenzen, 5/28/03
	"STUNNED",
	"SECOND_LIFE",
	"JAMMED",
	"ARMORSET_CRATEUPGRADE_ONE",
	"ARMORSET_CRATEUPGRADE_TWO",

	"USER_1",
	"USER_2",

	"DISGUISED",

	"STUNNED_STANDING_UP",
	"USER_3",
	"USER_4",
	"USER_5",
	"USER_6",
	"USER_7",
	"USER_8",
	"USER_9",
	"DEATH_1",
	"DEATH_2",
	"DEATH_3",
	"DEATH_4",
	"DEATH_5",
	"DEATH_9",
	"DEATH_10",
	"WEAPONSTATE_ONE",
	"WEAPONSTATE_TWO",
	"WEAPONSET_TOGGLE_1",
	"SHRINK_EFFECT",
	"TAKING_OFF",
	"USER_10",
	"BEING_MAULED",
	"SUPPRESSED",
	"COVER",
	"IRONCURTAIN",
	"HIGH_TECH_EFFECT",
	"AIR_POWER_EFFECT",
	"STRUCTURE_UNPACKING",
	"WALL_SEGMENT",
	"SPECIALPOWER1_READY",
	"TURN_LEFT",
	"TURN_RIGHT",
	"TURN_LEFT_HIGH_SPEED",
	"TURN_RIGHT_HIGH_SPEED",
	"ACCELERATE",
	"DECELERATE",
	"BACKING_UP",
	"SELECTED",
	"ENGAGED",
	"AIM_HIGH",
	"FIRING_OR_PREATTACK_A",
	"FIRING_OR_PREATTACK_B",
	"FIRING_OR_PREATTACK_C",
	"FIRING_OR_RELOADING_A",
	"FIRING_OR_RELOADING_B",
	"FIRING_OR_RELOADING_C",
	"USER_11",
	"USER_12",
	"USER_13",
	"USER_14",
	"USER_15",
	"USER_16",
	"USER_17",
	"PARKINGPLACE_1_DOOR_OPENING",
	"PARKINGPLACE_2_DOOR_OPENING",
	"PARKINGPLACE_3_DOOR_OPENING",
	"PARKINGPLACE_4_DOOR_OPENING",
	"PARKINGPLACE_1_DOOR_OPEN",
	"PARKINGPLACE_2_DOOR_OPEN",
	"PARKINGPLACE_3_DOOR_OPEN",
	"PARKINGPLACE_4_DOOR_OPEN",
	"PARKINGPLACE_1_DOOR_CLOSING",
	"PARKINGPLACE_2_DOOR_CLOSING",
	"PARKINGPLACE_3_DOOR_CLOSING",
	"PARKINGPLACE_4_DOOR_CLOSING",
	"PARKINGPLACE_1_DOOR_CLOSED",
	"PARKINGPLACE_2_DOOR_CLOSED",
	"PARKINGPLACE_3_DOOR_CLOSED",
	"PARKINGPLACE_4_DOOR_CLOSED",
	"LOCOMOTOR_NORMAL_UPGRADED",
	"FLYING",
	"COMBINED_PARENT",
	"COMBINED_CHILD",
	"TIBERIUM_CRYSTAL_TYPE1",
	"TIBERIUM_CRYSTAL_TYPE2",
	"TIBERIUM_CRYSTAL_TYPE3",
	"TIBERIUM_CRYSTAL_TYPE4",
	"TIBERIUM_CRYSTAL_TYPE5",
	"MONEY_STORED_AMOUNT_1",
	"MONEY_STORED_AMOUNT_2",
	"MONEY_STORED_AMOUNT_3",
	"MONEY_STORED_AMOUNT_4",
	"DOCKING_EXTRACT",
	"DOCKING_RETURN",
	"DOCKING_MOVEBACK",
	"LAUNCHED",
	"THROWN_PROJECTILE",
	"AFFECTED_BY_EMP",
	"SPECIAL_WEAPON_ONE",
	"SPECIAL_WEAPON_TWO",
	"SPECIAL_WEAPON_THREE",
	"SPECIAL_WEAPON_FOUR",
	"SPECIAL_WEAPON_FIVE",
	"SPECIAL_WEAPON_SIX",
	"ATTACK_MOVING",
	"JUST_BUILT",
	"PACKING_TYPE_1",	// OpenCNC (rules 4, E235 12-12, P2 MOVE_EXIT_PARALYZE)
	"WEAPONBARREL_01",	// OpenCNC (Uprising RU1-16, UpdateBarrelModelConditions)
	"WEAPONBARREL_02",
	"WEAPONBARREL_03",
	"WEAPONBARREL_04",
	"WEAPONBARREL_05",
	"SPECIAL_POWER_SELECTED",	// OpenCNC (Uprising RU1-17, 0x73BD40 / 0x75CE30)
	"SPECIAL_POWER_SELECTED_PENDING",
	"BUILD_PLACEMENT_CURSOR",	// OpenCNC (rules 4, E273 12-18, GHOST_STATE: R52-51)
	"PARKINGPLACE_HELIPAD_DOOR_OPENING",	// OpenCNC (rules 4, Phase 1B-1 PARKING_DOORS_FILTER: 0xCB17B8 door 4)
	"PARKINGPLACE_HELIPAD_DOOR_OPEN",
	"PARKINGPLACE_HELIPAD_DOOR_CLOSING",
	"PARKINGPLACE_HELIPAD_DOOR_CLOSED",
	"EMOTION_CELEBRATING",	// OpenCNC (rules 4, Phase 1C EMOTION_TRACKER: bit 357)
	"HIDDEN",				// OpenCNC (rules 4, RA3 1.12 parity: bit 360)
	"BUILD_VARIATION_ONE",	// OpenCNC (rules 4, RA3 1.12 parity: bit 411)
	"BUILD_VARIATION_TWO",	// OpenCNC (rules 4, RA3 1.12 parity: bit 412)
	"IMPENDING_DOOM",		// OpenCNC (rules 4, RA3 1.12 parity: bit 390)
	"LANDING",				// OpenCNC (rules 4, RA3 1.12 parity: Twinblade transport landing)
	"LOCOMOTOR_TAXIING",	// OpenCNC (rules 4, RA3 1.12 parity S15: bit 394 LOCOMOTOR_TAXIING)

	nullptr
};
static_assert(ARRAY_SIZE(ModelConditionFlags::s_bitNameList) == ModelConditionFlags::NumBits + 1, "Incorrect array size");

template<>
const char* const ArmorSetFlags::s_bitNameList[] =
{
	"VETERAN",
	"ELITE",
	"HERO",
	"PLAYER_UPGRADE",
	"WEAK_VERSUS_BASEDEFENSES",
	"SECOND_LIFE",
	"CRATE_UPGRADE_ONE",
	"CRATE_UPGRADE_TWO",
	"PLAYER_UPGRADE_2",
	"PLAYER_UPGRADE_3",
	"AIRBORNE",
	"SECONDARY_DAMAGE",
	"SHRINK_EFFECT",
	"IN_SPIDER_HOLE",
	"SHIELDBODY_ENABLED",
	"ALTERNATE_FORMATION",
	"MOUNTED",
	"UNBESIEGEABLE",

	nullptr
};
static_assert(ARRAY_SIZE(ArmorSetFlags::s_bitNameList) == ArmorSetFlags::NumBits + 1, "Incorrect array size");
