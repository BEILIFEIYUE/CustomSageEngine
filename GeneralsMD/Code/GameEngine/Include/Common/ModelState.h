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

// ModelState.h
// Basic data types needed for the game engine. This is an extension of BaseType.h.
// Author: Michael S. Booth, April 2001

#pragma once

#include "Common/INI.h"
#include "Common/BitFlags.h"
#include "Common/BitFlagsIO.h"

//-------------------------------------------------------------------------------------------------

/**
	THE PROBLEM
	-----------

	-- there are lots of different states. (consider that structures can be: day/night, snow/nosnow,
	powered/not, garrisoned/empty, damaged/not... you do the math.)

	-- some states are mutually exclusive (idle vs. moving), others are not (snow/nosnow, day/night).
	generally, humanoid units have mostly the former, while structure units have mostly the latter.
	The current ModelState system really only supports the mutually-exclusive states well.

	-- we'd rather not have to specify every state in the INI files, BUT we do want to be able
	to intelligently choose the best model for a given state, whether or not a "real" state exists for it.

	-- it would be desirable to have a unified way of representing "ModelState" so that we don't
	have multiple similar-yet-different systems.

	YUCK, WHAT NOW
	--------------

	Let's represent the Model State with two distinct pieces:

	-- an "ActionState" piece, representing the mutually-exclusive states, which are almost
		always an action of some sort

	-- and a "ConditionState" piece, which is a set of bitflags to indicate the static "condition"
		of the model.

	Note that these are usually set independently in code, but they are lumped together in order to
	determine the actual model to be used.

	(Let's require all objects would be required to have an "Idle" ActionState, which is the
	normal, just-sitting there condition.)

	From a code point of view, this becomes an issue of requesting a certain state, and
	finding the best-fit match for it. So, what are the rules for finding a good match?

	-- Action states must match exactly. If the desired action state is not found, then the
	IDLE state is substituted (but this should generally be considered an error condition).

	-- Condition states choose the match with the closest match among the "Condition" bits in the
	INI file, based on satisfying the most of the "required" conditions and the fewest of the
	"forbidden" conditions.

*/

#define NUM_MODELCONDITION_DOOR_STATES 4

//-------------------------------------------------------------------------------------------------
// IMPORTANT NOTE: you should endeavor to set up states such that the most "normal"
// state is defined by the bit being off. That is, the typical "normal" condition
// has all condition flags set to zero.
enum ModelConditionFlagType CPP_11(: Int)
{
	MODELCONDITION_INVALID = -1,

//
// Note: these values are saved in save files, so you MUST NOT REMOVE OR CHANGE
// existing values!
//
	MODELCONDITION_TOPPLED,
	MODELCONDITION_FRONTCRUSHED,
	MODELCONDITION_BACKCRUSHED,
	MODELCONDITION_DAMAGED,
	MODELCONDITION_REALLY_DAMAGED,
	MODELCONDITION_RUBBLE,
	MODELCONDITION_SPECIAL_DAMAGED,
	MODELCONDITION_NIGHT,
	MODELCONDITION_SNOW,
	MODELCONDITION_PARACHUTING,
	MODELCONDITION_GARRISONED,
	MODELCONDITION_ENEMYNEAR,
	MODELCONDITION_WEAPONSET_VETERAN,
	MODELCONDITION_WEAPONSET_ELITE,
	MODELCONDITION_WEAPONSET_HERO,
	MODELCONDITION_WEAPONSET_CRATEUPGRADE_ONE,
	MODELCONDITION_WEAPONSET_CRATEUPGRADE_TWO,
	MODELCONDITION_WEAPONSET_PLAYER_UPGRADE,
	MODELCONDITION_DOOR_1_OPENING,
	MODELCONDITION_DOOR_1_CLOSING,
	MODELCONDITION_DOOR_1_WAITING_OPEN,
	MODELCONDITION_DOOR_1_WAITING_TO_CLOSE,
	MODELCONDITION_DOOR_2_OPENING,
	MODELCONDITION_DOOR_2_CLOSING,
	MODELCONDITION_DOOR_2_WAITING_OPEN,
	MODELCONDITION_DOOR_2_WAITING_TO_CLOSE,
	MODELCONDITION_DOOR_3_OPENING,
	MODELCONDITION_DOOR_3_CLOSING,
	MODELCONDITION_DOOR_3_WAITING_OPEN,
	MODELCONDITION_DOOR_3_WAITING_TO_CLOSE,
	MODELCONDITION_DOOR_4_OPENING,
	MODELCONDITION_DOOR_4_CLOSING,
	MODELCONDITION_DOOR_4_WAITING_OPEN,
	MODELCONDITION_DOOR_4_WAITING_TO_CLOSE,
	MODELCONDITION_ATTACKING,		//Simply set when a unit is fighting -- terrorist moving with a target will flail arms like a psycho.
	MODELCONDITION_PREATTACK_A,		//Use for pre-attack animations (like aiming, pulling out a knife, or detonating explosives).
	MODELCONDITION_FIRING_A,
	MODELCONDITION_BETWEEN_FIRING_SHOTS_A,
	MODELCONDITION_RELOADING_A,
	MODELCONDITION_PREATTACK_B,		//Use for pre-attack animations (like aiming, pulling out a knife, or detonating explosives).
	MODELCONDITION_FIRING_B,
	MODELCONDITION_BETWEEN_FIRING_SHOTS_B,
	MODELCONDITION_RELOADING_B,
	MODELCONDITION_PREATTACK_C,		//Use for pre-attack animations (like aiming, pulling out a knife, or detonating explosives).
	MODELCONDITION_FIRING_C,
	MODELCONDITION_BETWEEN_FIRING_SHOTS_C,
	MODELCONDITION_RELOADING_C,
	MODELCONDITION_TURRET_ROTATE,
	MODELCONDITION_POST_COLLAPSE,
	MODELCONDITION_MOVING,
	MODELCONDITION_DYING,
	MODELCONDITION_AWAITING_CONSTRUCTION,
	MODELCONDITION_PARTIALLY_CONSTRUCTED,
	MODELCONDITION_ACTIVELY_BEING_CONSTRUCTED,
	MODELCONDITION_PRONE,
	MODELCONDITION_FREEFALL,
	MODELCONDITION_ACTIVELY_CONSTRUCTING,
	MODELCONDITION_CONSTRUCTION_COMPLETE,
	MODELCONDITION_RADAR_EXTENDING,
	MODELCONDITION_RADAR_UPGRADED,
	MODELCONDITION_PANICKING,	// yes, it's spelled with a "k". look it up.
	MODELCONDITION_AFLAME,
	MODELCONDITION_SMOLDERING,
	MODELCONDITION_BURNED,
	MODELCONDITION_DOCKING,						///< This encloses the whole time you are Entering, Actioning, and Exiting a dock
	MODELCONDITION_DOCKING_BEGINNING,	///< From Enter to Action
	MODELCONDITION_DOCKING_ACTIVE,		///< From Action to Exit
	MODELCONDITION_DOCKING_ENDING,		///< Exit all the way to next enter (use only animations that end with this)
	MODELCONDITION_CARRYING,
	MODELCONDITION_FLOODED,
	MODELCONDITION_LOADED,				// loaded woot! ... like a transport is loaded
	MODELCONDITION_JETAFTERBURNER,// shows "flames" for extra motive force (eg, when taking off)
	MODELCONDITION_JETEXHAUST,		// shows "exhaust" for motive force
	MODELCONDITION_PACKING,				// packs an object
	MODELCONDITION_UNPACKING,			// unpacks an object
	MODELCONDITION_DEPLOYED,			// a deployed object state
	MODELCONDITION_OVER_WATER,		// Units that can go over water want cool effects for doing so
	MODELCONDITION_POWER_PLANT_UPGRADED,	// to show special control rods on the cold fusion plant
	MODELCONDITION_CLIMBING,	//For units climbing up or down cliffs.
	MODELCONDITION_SOLD,					// object is being sold
#ifdef ALLOW_SURRENDER
	MODELCONDITION_SURRENDER,			//When units surrender...
#endif
	MODELCONDITION_RAPPELLING,
	MODELCONDITION_ARMED,					// armed like a mine or bomb is armed (not like a human is armed)
	MODELCONDITION_POWER_PLANT_UPGRADING,	// while special control rods on the cold fusion plant are extending

	//Special model conditions work as following:
	//Something turns it on... but a timer in the object will turn them off after a given
	//amount of time. If you add any more special animations, then you'll need to add the
	//code to turn off the state.
	MODELCONDITION_SPECIAL_CHEERING,	//When units do a victory cheer (or player initiated cheer).

	MODELCONDITION_CONTINUOUS_FIRE_SLOW,
	MODELCONDITION_CONTINUOUS_FIRE_MEAN,
	MODELCONDITION_CONTINUOUS_FIRE_FAST,

	MODELCONDITION_RAISING_FLAG,
	MODELCONDITION_CAPTURED,

	MODELCONDITION_EXPLODED_FLAILING,
	MODELCONDITION_EXPLODED_BOUNCING,
	MODELCONDITION_SPLATTED,

	// this is an easier-to-use variant on the whole FIRING_A deal...
	// these bits are set if firing, reloading, between shots, or preattack.
	MODELCONDITION_USING_WEAPON_A,
	MODELCONDITION_USING_WEAPON_B,
	MODELCONDITION_USING_WEAPON_C,

	MODELCONDITION_PREORDER,

	MODELCONDITION_CENTER_TO_LEFT,
	MODELCONDITION_LEFT_TO_CENTER,
	MODELCONDITION_CENTER_TO_RIGHT,
	MODELCONDITION_RIGHT_TO_CENTER,

	MODELCONDITION_RIDER1,	//Added these for different riders
	MODELCONDITION_RIDER2,
	MODELCONDITION_RIDER3,
	MODELCONDITION_RIDER4,
	MODELCONDITION_RIDER5,
	MODELCONDITION_RIDER6,
	MODELCONDITION_RIDER7,
	MODELCONDITION_RIDER8,

	MODELCONDITION_STUNNED_FLAILING, // Daniel Teh's idea, added by Lorenzen, 5/28/03
	MODELCONDITION_STUNNED,
	MODELCONDITION_SECOND_LIFE,
	MODELCONDITION_JAMMED,	///< Jammed as in missile jammed by ECM
	MODELCONDITION_ARMORSET_CRATEUPGRADE_ONE,
	MODELCONDITION_ARMORSET_CRATEUPGRADE_TWO,

	MODELCONDITION_USER_1,		///< Wildcard flag to use with upgrade modules or other random little things
	MODELCONDITION_USER_2,

	MODELCONDITION_DISGUISED,

	MODELCONDITION_STUNNED_STANDING_UP,	///< OpenCNC (Red Alert 3, R5.7): getting up after being thrown down (STUNNED: lying)
	MODELCONDITION_USER_3,	///< OpenCNC (Red Alert 3, R5.7): more wildcard flags (ModelConditionUpgrade: the factions' looks)
	MODELCONDITION_USER_4,
	MODELCONDITION_USER_5,
	MODELCONDITION_USER_6,
	MODELCONDITION_USER_7,
	MODELCONDITION_USER_8,
	MODELCONDITION_USER_9,
	MODELCONDITION_DEATH_1,	///< OpenCNC (Red Alert 3, R5.11): a slow death's look (its DeathFlags: a Tesla's, a laser's, fire's, a sword's,
	MODELCONDITION_DEATH_2,	///< radiation's, a bite's ...)
	MODELCONDITION_DEATH_3,
	MODELCONDITION_DEATH_4,
	MODELCONDITION_DEATH_5,
	MODELCONDITION_DEATH_9,
	MODELCONDITION_DEATH_10,
	MODELCONDITION_WEAPONSTATE_ONE,	///< OpenCNC (Red Alert 3, R5.13): a toggle's other weapon state (the ore collectors', the Tesla
	MODELCONDITION_WEAPONSTATE_TWO,	///< trooper's short circuit, the Hydrofoil's scrambler): the model shows it
	MODELCONDITION_WEAPONSET_TOGGLE_1,	///< (the Japanese base defence's anti-air guns)
	MODELCONDITION_SHRINK_EFFECT,	///< OpenCNC (Red Alert 3, R5.13): what attribute modifiers set (the Shrink ray's: shots scatter
	MODELCONDITION_TAKING_OFF,	///< against it, ScatterRadiusVsType; the transformers' animation; ...), for the models and the filters
	MODELCONDITION_USER_10,
	MODELCONDITION_BEING_MAULED,
	MODELCONDITION_SUPPRESSED,
	MODELCONDITION_COVER,
	MODELCONDITION_IRONCURTAIN,
	MODELCONDITION_HIGH_TECH_EFFECT,
	MODELCONDITION_AIR_POWER_EFFECT,
	MODELCONDITION_STRUCTURE_UNPACKING,	///< OpenCNC (Red Alert 3, R6.4): a building unpacking where it was put down (its build-up
	MODELCONDITION_WALL_SEGMENT,	///< animation); a wall piece between two others (the wall's look, not a post's)
	MODELCONDITION_SPECIALPOWER1_READY,	///< OpenCNC (Red Alert 3, R6.8 (2)): a superweapon ready (RA3MonitorSpecialPowerTimerUpdate)
	MODELCONDITION_TURN_LEFT,	///< OpenCNC (1.1): only for the SAGE games' model states (RA3ModelDraw), never set by the logic
	MODELCONDITION_TURN_RIGHT,	///< (drawConditions works them out from the object): turning, at speed or not; speeding up,
	MODELCONDITION_TURN_LEFT_HIGH_SPEED,	///< slowing down, backing up; selected; attacking; aiming at something in the
	MODELCONDITION_TURN_RIGHT_HIGH_SPEED,	///< air; firing or pre-attacking / firing or reloading with a weapon
	MODELCONDITION_ACCELERATE,
	MODELCONDITION_DECELERATE,
	MODELCONDITION_BACKING_UP,
	MODELCONDITION_SELECTED,
	MODELCONDITION_ENGAGED,
	MODELCONDITION_AIM_HIGH,
	MODELCONDITION_FIRING_OR_PREATTACK_A,
	MODELCONDITION_FIRING_OR_PREATTACK_B,
	MODELCONDITION_FIRING_OR_PREATTACK_C,
	MODELCONDITION_FIRING_OR_RELOADING_A,
	MODELCONDITION_FIRING_OR_RELOADING_B,
	MODELCONDITION_FIRING_OR_RELOADING_C,
	MODELCONDITION_USER_11,	///< OpenCNC (2.1a): Command & Conquer 3's and Kane's Wrath's (their upgrades set them: Kane's Wrath's
	MODELCONDITION_USER_12,	///< MARVs, power plants, Tiberium crystals...)
	MODELCONDITION_USER_13,
	MODELCONDITION_USER_14,
	MODELCONDITION_USER_15,
	MODELCONDITION_USER_16,
	MODELCONDITION_USER_17,
	MODELCONDITION_PARKINGPLACE_1_DOOR_OPENING,	///< OpenCNC (Red Alert 3, R10.10): an airfield's hangar doors (its parking places'), for the model
	MODELCONDITION_PARKINGPLACE_2_DOOR_OPENING,	///< states only (drawConditions works them out from the places and the doors; the logic never sets them)
	MODELCONDITION_PARKINGPLACE_3_DOOR_OPENING,
	MODELCONDITION_PARKINGPLACE_4_DOOR_OPENING,
	MODELCONDITION_PARKINGPLACE_1_DOOR_OPEN,
	MODELCONDITION_PARKINGPLACE_2_DOOR_OPEN,
	MODELCONDITION_PARKINGPLACE_3_DOOR_OPEN,
	MODELCONDITION_PARKINGPLACE_4_DOOR_OPEN,
	MODELCONDITION_PARKINGPLACE_1_DOOR_CLOSING,
	MODELCONDITION_PARKINGPLACE_2_DOOR_CLOSING,
	MODELCONDITION_PARKINGPLACE_3_DOOR_CLOSING,
	MODELCONDITION_PARKINGPLACE_4_DOOR_CLOSING,
	MODELCONDITION_PARKINGPLACE_1_DOOR_CLOSED,
	MODELCONDITION_PARKINGPLACE_2_DOOR_CLOSED,
	MODELCONDITION_PARKINGPLACE_3_DOOR_CLOSED,
	MODELCONDITION_PARKINGPLACE_4_DOOR_CLOSED,
	MODELCONDITION_LOCOMOTOR_NORMAL_UPGRADED,	///< OpenCNC (Red Alert 3, R10.18): what a ShieldSphereUpdate sets while it is up (the
	                                         	///< Athena's animation state for it shows its dome)
	MODELCONDITION_FLYING,	///< OpenCNC (multi-game 1.3.10b): Command & Conquer 3's and Kane's Wrath's, for the model states only
	                      	///< (drawConditions: an airborne target; the Shadows' gliders, the Orcas)
	MODELCONDITION_COMBINED_PARENT,	///< OpenCNC (multi-game 1.3.17c1): Command & Conquer 3's and Kane's Wrath's: a Scrin vehicle the
	MODELCONDITION_COMBINED_CHILD,	///< buzzers combined with, and the buzzers (CC3Combine.h)
	MODELCONDITION_TIBERIUM_CRYSTAL_TYPE1,	///< OpenCNC (multi-game 1.4.1): Command & Conquer 3's and Kane's Wrath's: a Tiberium
	MODELCONDITION_TIBERIUM_CRYSTAL_TYPE2,	///< crystal's look, one of five (its field gives it one: CC3Tiberium.h; its model's
	MODELCONDITION_TIBERIUM_CRYSTAL_TYPE3,	///< frame shows how much it holds, RA3ModelDraw)
	MODELCONDITION_TIBERIUM_CRYSTAL_TYPE4,
	MODELCONDITION_TIBERIUM_CRYSTAL_TYPE5,
	MODELCONDITION_MONEY_STORED_AMOUNT_1,	///< OpenCNC (Red Alert 3, V4 step 3): for the model states only (drawConditions: how
	MODELCONDITION_MONEY_STORED_AMOUNT_2,	///< full an ore mine is, a miner's load: one quarter each)
	MODELCONDITION_MONEY_STORED_AMOUNT_3,
	MODELCONDITION_MONEY_STORED_AMOUNT_4,
	MODELCONDITION_DOCKING_EXTRACT,		///< OpenCNC (Red Alert 3, the miner module): an ore mine's crane on its trip for the next
	MODELCONDITION_DOCKING_RETURN,		///< load (OreNodeBehavior's ExtractAnimation, ReturnAnimation, MoveBackAnimation:
	MODELCONDITION_DOCKING_MOVEBACK,	///< SupplyWarehouseDockUpdate)
	MODELCONDITION_LAUNCHED,			///< OpenCNC (Red Alert 3): shot up by a man-cannon, before its parachute (RA3EjectPassengersUpdate)
	MODELCONDITION_THROWN_PROJECTILE,	///< OpenCNC (Red Alert 3): a unit flying itself as a projectile (the Sickle's leap, the Dolphin's jump: RA3SelfProjectileUpdate)
	MODELCONDITION_AFFECTED_BY_EMP,		///< OpenCNC (Red Alert 3, 2026-10-29): disabled by an EMP, for the model states only (RA3DrawableExtension::getDrawConditions)
	MODELCONDITION_SPECIAL_WEAPON_ONE,	///< OpenCNC (rules 4, MC-1 L2): Red Alert 3's 56..61, a WeaponFire ability's WhichSpecialWeapon from
	MODELCONDITION_SPECIAL_WEAPON_TWO,	///< its unpacking to its end (busy34.c 76C3E0 / 785870, E1; RA3SpecialAbilityUpdate); read by
	MODELCONDITION_SPECIAL_WEAPON_THREE,	///< the Sickle's ExtraCrushLevels (crusher level 11 in its leap)
	MODELCONDITION_SPECIAL_WEAPON_FOUR,
	MODELCONDITION_SPECIAL_WEAPON_FIVE,
	MODELCONDITION_SPECIAL_WEAPON_SIX,
	MODELCONDITION_ATTACK_MOVING,		///< OpenCNC (rules 4, result-A package 1): Red Alert 3's 153, while an attack-move runs
	// (8019C0 / 8000E0 / 81A990 on, 801A40 / 80C1E0 off, E2); read by the target scan's gate (7FE520, E1)
	MODELCONDITION_JUST_BUILT,			///< OpenCNC (rules 4, E148 12-04, GOA-1): Red Alert 3's 266, JustBuiltTime frames from a unit's exit
	// (7BA770 7BB3E5 E2, R45B-7 E3; RA3WeaponStatuses::setTimedCondition); the release list tells its HELD by it (Object::isMobile)
	MODELCONDITION_PACKING_TYPE_1,		///< OpenCNC (rules 4, E235 12-12, P2 MOVE_EXIT_PARALYZE): Red Alert 3's 202, n frames from a
	// MovementSpecialPower's end with BusyDurationOnExit (7B58F0 -> 734FC0(0xCA, n), E2: the Imperial engineer's pant; RA3WeaponStatuses::
	// setTimedCondition); for its model states
	MODELCONDITION_WEAPONBARREL_01,		///< OpenCNC (Uprising RU1-16, 0x786C90 +320 UpdateBarrelModelConditions): bits 456..460
	MODELCONDITION_WEAPONBARREL_02,
	MODELCONDITION_WEAPONBARREL_03,
	MODELCONDITION_WEAPONBARREL_04,
	MODELCONDITION_WEAPONBARREL_05,
	MODELCONDITION_SPECIAL_POWER_SELECTED,		///< OpenCNC (Uprising RU1-17, 0x73BD40 / 0x75CE30): bits 461..462
	MODELCONDITION_SPECIAL_POWER_SELECTED_PENDING,
	MODELCONDITION_BUILD_PLACEMENT_CURSOR,		///< OpenCNC (rules 4, E273 12-18, GHOST_STATE: R52-51 = R52C-21, A8D3F0 / B126E0, E2)
	MODELCONDITION_PARKINGPLACE_HELIPAD_DOOR_OPENING,	///< OpenCNC (rules 4, Phase 1B-1 PARKING_DOORS_FILTER: 0xCB17B8 door 4 bits 139..142, E2)
	MODELCONDITION_PARKINGPLACE_HELIPAD_DOOR_OPEN,
	MODELCONDITION_PARKINGPLACE_HELIPAD_DOOR_CLOSING,
	MODELCONDITION_PARKINGPLACE_HELIPAD_DOOR_CLOSED,
	MODELCONDITION_EMOTION_CELEBRATING,	///< OpenCNC (rules 4, Phase 1C EMOTION_TRACKER: EmotionTemplate CheerIdle_Base / CheerBusy_Base bit 357, E1 + E2)
	MODELCONDITION_HIDDEN,				///< OpenCNC (rules 4, RA3 1.12 parity: bit 360 HIDDEN - Terror Drone attached FX/sound state)
	MODELCONDITION_BUILD_VARIATION_ONE,	///< OpenCNC (rules 4, RA3 1.12 parity: bit 411 BUILD_VARIATION_ONE - Soviet Engineer bunker assembly)
	MODELCONDITION_BUILD_VARIATION_TWO,	///< OpenCNC (rules 4, RA3 1.12 parity: bit 412 BUILD_VARIATION_TWO)
	MODELCONDITION_IMPENDING_DOOM,		///< OpenCNC (rules 4, RA3 1.12 parity: bit 390 IMPENDING_DOOM - Yuriko lift low-HP infantry flail)
	MODELCONDITION_LANDING,				///< OpenCNC (rules 4, RA3 1.12 parity: LANDING - Twinblade transport landing animation/sound)
	MODELCONDITION_LOCOMOTOR_TAXIING,	///< OpenCNC (rules 4, RA3 1.12 parity S15: bit 394 LOCOMOTOR_TAXIING - suppresses MiG idle hover sway on airfield)
//
// Note: these values are saved in save files, so you MUST NOT REMOVE OR CHANGE
// existing values!
//

	MODELCONDITION_COUNT,
	MODELCONDITION_FIRST = 0,
};

//-------------------------------------------------------------------------------------------------

typedef BitFlags<MODELCONDITION_COUNT, struct ModelConditionFlagsTag> ModelConditionFlags;

#define MAKE_MODELCONDITION_MASK(k) ModelConditionFlags(ModelConditionFlags::kInit, (k))
#define MAKE_MODELCONDITION_MASK2(k,a) ModelConditionFlags(ModelConditionFlags::kInit, (k), (a))
#define MAKE_MODELCONDITION_MASK3(k,a,b) ModelConditionFlags(ModelConditionFlags::kInit, (k), (a), (b))
#define MAKE_MODELCONDITION_MASK4(k,a,b,c) ModelConditionFlags(ModelConditionFlags::kInit, (k), (a), (b), (c))
#define MAKE_MODELCONDITION_MASK5(k,a,b,c,d) ModelConditionFlags(ModelConditionFlags::kInit, (k), (a), (b), (c), (d))

//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------

//-------------------------------------------------------------------------------------------------
