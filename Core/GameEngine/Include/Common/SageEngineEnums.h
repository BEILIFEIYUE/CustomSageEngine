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

// FILE: SageEngineEnums.h /////////////////////////////////////////////////////////////////////////
// Desc:   what the later SAGE games add to Zero Hour's enumerations. An enumeration ends with its list (its entries), and its
//         table of names with the same list (its names), so the two always agree. The values are run-time indices, not the
//         data's: those are in SageEnums.h, by game. Append to a list, never insert: saves name flags, but the lists of
//         damage, death and turret types are saved by value
///////////////////////////////////////////////////////////////////////////////////////////////////

#pragma once

#define SAGE_ENUM_NAME(name) #name,
#define SAGE_DAMAGE_ENTRY(name) DAMAGE_##name,
#define SAGE_DEATH_ENTRY(name) DEATH_##name,
#define SAGE_TURRET_ENTRY(number) TURRET_##number,
#define SAGE_WEAPONSLOT_LOOKUP_ENTRY(number, idx) { "RA3_SLOT" #number, idx },
#define SAGE_TURRETAI_ENTRY(name) TURRETAI_##name,
#define SAGE_WEAPONSET_ENTRY(name) WEAPONSET_##name,
#define SAGE_WEAPONSET_NAME(name) "RA3_" #name,			// (as the saved games and the importer's lines have them)
#define SAGE_WEAPONSET_CONDITION(name) MODELCONDITION_INVALID,
#define SAGE_LOCOMOTORSET_ENTRY(name) LOCOMOTORSET_##name,
#define SAGE_LOCOMOTORSET_NAME(name) "SET_" #name,
#define SAGE_KINDOF_ENTRY(name) KINDOF_##name,
#define SAGE_CONDITION_ENTRY(name) MODELCONDITION_##name,

//-------------------------------------------------------------------------------------------------
/** DamageType: those Zero Hour has not got; the shared ones (CRUSH, FLAME, HEALING, LASER, MELEE, POISON, RADIATION, SNIPER...)
	are its own. An armor that does not list one uses its DEFAULT, else 100% */
//-------------------------------------------------------------------------------------------------
#define SAGE_DAMAGE_TYPES(X) \
	X(FORCE) \
	X(SLASH) \
	X(PIERCE) \
	X(BLAST) \
	X(REFLECTED) \
	X(PASSENGER) \
	X(MAGIC) \
	X(UNDEFINED) \
	X(LOGICAL_FIRE) \
	X(PLASMA) \
	X(FIRE) \
	X(ROCKET) \
	X(GUN) \
	X(CANNON) \
	X(GRENADE) \
	X(MINE) \
	X(TIBERIUM) \
	X(STORM_SHIELD) \
	X(AUTO_CANNON) \
	X(IMPACT) \
	X(EXPLOSIVE) \
	X(CONCUSSIVE) \
	X(FLAK) \
	X(PRISM) \
	X(TESLA) \
	X(KI)

//-------------------------------------------------------------------------------------------------
/** DeathType: those Zero Hour has not got; MAULED and SLAUGHTERED, which no data uses, are left out (DeathTypeFlags: 32 bits, the
	type n its bit n - 1) */
//-------------------------------------------------------------------------------------------------
#define SAGE_DEATH_TYPES(X) \
	X(ELECTROCUTED) \
	X(STABBED) \
	X(IRRADIATED) \
	X(BITTEN) \
	X(CATALYST) \
	X(SHATTERED) \
	X(FADED) \
	X(INTERNAL_DESTRUCTION) \
	X(KNOCKBACK) \
	X(SUPERNATURAL) \
	X(PRODUCTION_CANCELLED)

//-------------------------------------------------------------------------------------------------
/** WhichTurretType: each turret slot of an object's weapon set its own turret; no INI bone (W3DModelDraw keeps two) */
//-------------------------------------------------------------------------------------------------
#define SAGE_TURRETS(X) \
	X(3) \
	X(4) \
	X(5) \
	X(6) \
	X(7) \
	X(8) \
	X(9)

#define SAGE_WEAPONSLOTS(X) \
	X(4, 3) \
	X(5, 4) \
	X(6, 5) \
	X(7, 6) \
	X(8, 7) \
	X(9, 8) \
	X(10, 9) \
	X(11, 10) \
	X(12, 11)

//-------------------------------------------------------------------------------------------------
/** WeaponSetType: a status the object's weapons depend on, each object's own (RA3WeaponStatuses: SUBMERGED, WEAPON_UPGRADED_01...);
	which of its weapon upgrades it has, 1..31 in binary (RA3WeaponSetUpgrade: the IFV's weapon by who is inside) */
//-------------------------------------------------------------------------------------------------
#define SAGE_WEAPONSETS(X) \
	X(STATUS_1) \
	X(STATUS_2) \
	X(STATUS_3) \
	X(STATUS_4) \
	X(STATUS_5) \
	X(STATUS_6) \
	X(STATUS_7) \
	X(STATUS_8) \
	X(UPGRADE_BIT0) \
	X(UPGRADE_BIT1) \
	X(UPGRADE_BIT2) \
	X(UPGRADE_BIT3) \
	X(UPGRADE_BIT4)

//-------------------------------------------------------------------------------------------------
/** LocomotorSetType */
//-------------------------------------------------------------------------------------------------
#define SAGE_LOCOMOTOR_SETS(X) \
	X(ATTACKING) \
	X(EXITING_PRODUCTION) \
	X(SPECIALABILITY_ACTIVE)

//-------------------------------------------------------------------------------------------------
/** TurretStateType: 8335E0's states 6-10, the busy family, only while the owner has one of its InvalidIdleScanObjectStatus */
//-------------------------------------------------------------------------------------------------
#define SAGE_TURRETAI_STATES(X) \
	X(BUSY_RECENTER) /* recenter, then wait */ \
	X(BUSY) /* TurretAIBusyState: wait (8805C0) */ \
	X(BUSY_RECENTER_AIM) /* recenter, then aim by the body */ \
	X(BUSY_AIM) /* TurretAIAimTurretStateWhenBusy: the body within 0.1 rad of the target */ \
	X(BUSY_FIRE) /* UnitAIBusyState: may fire (6DBFF0 takes 10 as 3) */

//-------------------------------------------------------------------------------------------------
/** KindOf: those code shared with Zero Hour asks for. Appended: the CRC takes a mask's first 8 bytes (BitFlagsIO.h,
	RETAIL_COMPATIBLE_CRC), whose bits keep their places */
//-------------------------------------------------------------------------------------------------
#define SAGE_KINDOFS(X) \
	X(COVER) /* Command & Conquer 3: infantry next to it are in cover (CC3FindCoverBehavior) CustomSageEngine (multi-game 1.3.17c2): Command & Conquer 3's, Kane's Wrath's kind */ \
	X(GARRISON) /* a building infantry may garrison (a civilian building, a bunker) */ \
	X(HUSK) /* what is left of a vehicle (engineers recover it) */ \
	X(BRIDGE_SEGMENT) /* a piece of a bridge */ \
	X(BRIDGE_ENDCAP) /* a bridge's end piece */ \
	X(BRIDGE_GATEHOUSE) /* a bridge's gatehouse (engineers repair the bridge there) */ \
	X(DONT_DESTROY_IF_ON_BRIDGE) /* not killed when the bridge under it breaks (7D1030 orders it instead) */ \
	X(TARGETABLE) X(ALLY_TARGETABLE) X(CAVALRY) X(MONSTER) \
	X(MACHINE) X(SWARM_DOZER) X(CASTLE_CENTER) X(CANT_TOGGLE_POWER) \
	X(SIEGE_WEAPON) X(CASTLE_KEEP) X(SHADOW_ULTRA_HIGH_ONLY) X(SUPPLY_GATHERING_CENTER) \
	X(AIRFIELD) X(LINKED_TO_FLAG) X(CAN_PLACE_CHARGE) X(CAN_CAPTURE) \
	X(CAN_PLACE_MANIPULATOR) X(SIEGE_TOWER) X(TREE) X(SHRUB) \
	X(CLUB) X(ROCK) X(THROWN_OBJECT) X(GRAB_AND_KILL) \
	X(OPTIMIZED_PROP) X(ENVIRONMENT) X(DEFLECT_BY_SPECIAL_POWER) X(WORKING_PASSENGER) \
	X(BASE_FOUNDATION) X(NEED_BASE_FOUNDATION) X(REACT_WHEN_SELECTED) X(CAN_BE_CAPTURED) \
	X(IGNORED_IN_FINDPOSITIONAROUND) X(HORDE) X(COMBO_HORDE) X(NONOCCLUDING) \
	X(NO_FREEWILL_ENTER) X(TIBERIUM_FIELD) X(BEAM_TARGET) X(BEAM_TARGET_REFLECTOR) \
	X(TACTICAL_MARKER) X(PATH_THROUGH_EACH_OTHER) X(NOTIFY_OF_PREATTACK) X(MELEE_HORDE) \
	X(BASE_SITE) X(INERT_SHROUD_REVEALER) X(OCL_BIT) X(SPELL_BOOK) \
	X(DEPRECATED) X(PATH_THROUGH_INFANTRY) X(NO_FORMATION_MOVEMENT) X(NO_BASE_CAPTURE) \
	X(ARMY_SUMMARY) X(CIVILIAN_UNIT) X(NOT_AUTOACQUIRABLE) X(KEEP_CLASSIFIED_WHEN_DEAD) \
	X(CHUNK_VENDOR) X(ARCHER) X(MOVE_ONLY) X(FS_CASH_PRODUCER) \
	X(ROCK_VENDOR) X(BLOCKING_GATE) X(CRANE) X(SIEGE_LADDER) \
	X(MINE_TRIGGER) X(BUFF) X(GRAB_AND_DROP) X(PORTER) \
	X(SCARY) X(CRITTER_EMITTER) X(BROADCASTS_INVISIBILITY) X(CAN_ATTACK_WALLS) \
	X(IGNORE_FOR_VICTORY) X(DO_NOT_CLASSIFY) X(WALL_UPGRADE) X(ARMY_OF_DEAD) \
	X(TAINT) X(BASE_DEFENSE_FOUNDATION) X(NOT_SELLABLE) X(WEBBED) \
	X(WALL_HUB) X(BUILD_FOR_FREE) X(IGNORE_FOR_EVA_SPEECH_POSITION) X(MADE_OF_WOOD) \
	X(MADE_OF_METAL) X(MADE_OF_STONE) X(MADE_OF_DIRT) X(FACE_AWAY_FROM_CASTLE_KEEP) \
	X(BANNER) X(I_WANT_TO_EAT_YOU) X(CAN_REVERSE_MOVE) X(PASS_EXPERIENCE_TO_SLAVER) \
	X(HAS_HEALTH_BAR) X(BIG_MONSTER) X(DEPLOYED_MINE) X(CREEP) \
	X(TAINTEFFECT) X(POWERED_POWERS_ONLY) X(VITAL_FOR_BASE_SURVIVAL) X(DO_NOT_PICK_ME_WHEN_BUILDING) \
	X(SUMMONED) X(HIDE_IF_FOGGED) X(ALWAYS_SHOW_HOUSE_COLOR) X(MOVE_FOR_NOONE) \
	X(WB_DISPLAY_SCRIPT_NAME) X(CAN_CLIMB_WALLS) X(NO_SHADOW) X(LARGE_RECTANGLE_PATHFIND) \
	X(SUBMARINE) X(PORT) X(WALL_SEGMENT) X(SIMPLE_OBJECT_PROP) \
	X(SHIP) X(OPTIMIZED_SOUND) X(PASS_EXPERIENCE_TO_CONTAINED) X(DOZER_FACTORY) \
	X(THREAT_FINDER) X(ECONOMY_STRUCTURE) X(LIVING_WORLD_BUILDING_MIRROR) X(CAN_TOPPLE) \
	X(NONCOM) X(CAN_SKIP_SHADOW) X(SCALEABLE_WALL) X(SKYBOX) \
	X(WALL_GATE) X(CAPTUREFLAG) X(NEUTRALGOLLUM) X(PASS_EXPERIENCE_TO_CONTAINER) \
	X(RESIST_EMP) X(ORIENTS_TO_CAMERA) X(NEVER_CULL_FOR_MP) X(DONT_USE_CANCEL_BUILD_BUTTON) \
	X(CIVILIAN_BUILDING) X(HEAVY_MELEE_HITTER) X(DONT_HIDE_IF_FOGGED) X(HARVESTABLE) \
	X(GRABBABLE) X(CONSTRUCTION_YARD) X(CAN_SHOOT_OVER_WALLS) X(PASS_EXPERIENCE_TO_PRODUCER) \
	X(EXPANSION_PAD) X(AMPHIBIOUS) X(SHOW_BEHIND_OCCLUDERS) X(FS_MONEY_STORAGE) \
	X(VALID_TARGET_FOR_C4) X(UNIQUE_UNIT) X(SURPRISE_ATTACKER) X(INFILTRATOR) \
	X(FS_WAR_FACTORY) X(FS_RADAR) X(FS_TECH_CENTER) X(TIBERIUM_BASED) \
	X(TIBERIUM) X(CAN_ATTACK_STEALTHED) X(IMMUNE_TO_CYCLONIC_SHOCKWAVE) X(CANNOT_BE_DETECTED) \
	X(AUTO_ACQUIRABLE_BY_AI) X(CRUSHABLE_OBSTACLE) X(SUPER_WEAPON) X(HEALED_BY_TIBERIUM) \
	X(IGNORE_CAN_NOT_BUILD) X(SKIRMISH_AI_DONT_GARRISON) X(ASSAULT_AIRCRAFT) X(BOMBER_AIRCRAFT) \
	X(ANTI_GARRISON) X(ENGINEER) X(EXPANSION_UNIT) X(OUTPOST) \
	X(BEACON) X(IGNORE_FORCE_MOVE) X(LINE_OF_SIGHT_IGNORES_BUILDINGS) X(MOTHERSHIP) \
	X(SNIPER) X(ATTACK_FROM_STRUCTURE_ONLY_WHEN_GARRISONED) X(SKIP_DEFECT_IF_UNCOMBINED) X(SKIP_IDLE_WHEN_CAPTURED) \
	X(CAN_BE_FAVORITE_UNIT) X(SLAVE_OWNER) X(MCV) X(CAN_HEAL_ALLIES) \
	X(PROJECT_BUILDABILITY_FOR_ALLIES) X(META_HORDE) X(METAUNIT) X(META_BASE) \
	X(META_CITY) X(META_STRIKEFORCE) X(META_TIBERIUM_NODE) X(META_ICMUMO) \
	X(META_ALIEN_TOWER) X(AA_STRUCT) X(NOD_SUPER_STRUCTURE) X(RELOAD_AIRCRAFT) \
	X(USE_STRICT_PATHING) X(CAN_FIRE_EVEN_IF_CONTAINED_ARE_NOT_IN_RANGE) X(AI_BUZZERS_CANT_ATTACH_TO_ME)

//-------------------------------------------------------------------------------------------------
/** ModelCondition: those the engine sets or works out */
//-------------------------------------------------------------------------------------------------
#define SAGE_MODEL_CONDITIONS_SET(X) \
	X(STUNNED_STANDING_UP) /* getting up after being thrown down (STUNNED: lying) */ \
	X(USER_3) /* more wildcard flags (ModelConditionUpgrade: the factions' looks) */ \
	X(USER_4) \
	X(USER_5) \
	X(USER_6) \
	X(USER_7) \
	X(USER_8) \
	X(USER_9) \
	X(DEATH_1) /* a slow death's look (its DeathFlags: a Tesla's, a laser's, fire's, a sword's, */ \
	X(DEATH_2) /* radiation's, a bite's ...) */ \
	X(DEATH_3) \
	X(DEATH_4) \
	X(DEATH_5) \
	X(DEATH_9) \
	X(DEATH_10) \
	X(WEAPONSTATE_ONE) /* a toggle's other weapon state (the ore collectors', the Tesla */ \
	X(WEAPONSTATE_TWO) /* trooper's short circuit, the Hydrofoil's scrambler): the model shows it */ \
	X(WEAPONSET_TOGGLE_1) /* (the Japanese base defence's anti-air guns) */ \
	X(SHRINK_EFFECT) /* what attribute modifiers set (the Shrink ray's: shots scatter */ \
	X(TAKING_OFF) /* against it, ScatterRadiusVsType; the transformers' animation; ...), for the models and the filters */ \
	X(USER_10) \
	X(BEING_MAULED) \
	X(SUPPRESSED) \
	X(COVER) \
	X(IRONCURTAIN) \
	X(HIGH_TECH_EFFECT) \
	X(AIR_POWER_EFFECT) \
	X(STRUCTURE_UNPACKING) /* a building unpacking where it was put down (its build-up */ \
	X(WALL_SEGMENT) /* animation); a wall piece between two others (the wall's look, not a post's) */ \
	X(SPECIALPOWER1_READY) /* a superweapon ready (RA3MonitorSpecialPowerTimerUpdate) */ \
	X(TURN_LEFT) /* only for the SAGE games' model states (RA3ModelDraw), never set by the logic */ \
	X(TURN_RIGHT) /* (drawConditions works them out from the object): turning, at speed or not; speeding up, */ \
	X(TURN_LEFT_HIGH_SPEED) /* slowing down, backing up; selected; attacking; aiming at something in the */ \
	X(TURN_RIGHT_HIGH_SPEED) /* air; firing or pre-attacking / firing or reloading with a weapon */ \
	X(ACCELERATE) \
	X(DECELERATE) \
	X(BACKING_UP) \
	X(SELECTED) \
	X(ENGAGED) \
	X(AIM_HIGH) \
	X(FIRING_OR_PREATTACK_A) \
	X(FIRING_OR_PREATTACK_B) \
	X(FIRING_OR_PREATTACK_C) \
	X(FIRING_OR_RELOADING_A) \
	X(FIRING_OR_RELOADING_B) \
	X(FIRING_OR_RELOADING_C) \
	X(USER_11) /* Command & Conquer 3's and Kane's Wrath's (their upgrades set them: Kane's Wrath's */ \
	X(USER_12) /* MARVs, power plants, Tiberium crystals...) */ \
	X(USER_13) \
	X(USER_14) \
	X(USER_15) \
	X(USER_16) \
	X(USER_17) \
	X(PARKINGPLACE_1_DOOR_OPENING) /* an airfield's hangar doors (its parking places'), for the model */ \
	X(PARKINGPLACE_2_DOOR_OPENING) /* states only (drawConditions works them out from the places and the doors; the logic never sets them) */ \
	X(PARKINGPLACE_3_DOOR_OPENING) \
	X(PARKINGPLACE_4_DOOR_OPENING) \
	X(PARKINGPLACE_1_DOOR_OPEN) \
	X(PARKINGPLACE_2_DOOR_OPEN) \
	X(PARKINGPLACE_3_DOOR_OPEN) \
	X(PARKINGPLACE_4_DOOR_OPEN) \
	X(PARKINGPLACE_1_DOOR_CLOSING) \
	X(PARKINGPLACE_2_DOOR_CLOSING) \
	X(PARKINGPLACE_3_DOOR_CLOSING) \
	X(PARKINGPLACE_4_DOOR_CLOSING) \
	X(PARKINGPLACE_1_DOOR_CLOSED) \
	X(PARKINGPLACE_2_DOOR_CLOSED) \
	X(PARKINGPLACE_3_DOOR_CLOSED) \
	X(PARKINGPLACE_4_DOOR_CLOSED) \
	X(LOCOMOTOR_NORMAL_UPGRADED) /* what a ShieldSphereUpdate sets while it is up (the Athena's animation state for it shows its dome) */ \
	X(FLYING) /* Command & Conquer 3's and Kane's Wrath's, for the model states only (drawConditions: an airborne target; the Shadows' gliders, the Orcas) */ \
	X(COMBINED_PARENT) /* Command & Conquer 3's and Kane's Wrath's: a Scrin vehicle the */ \
	X(COMBINED_CHILD) /* buzzers combined with, and the buzzers (CC3Combine.h) */ \
	X(TIBERIUM_CRYSTAL_TYPE1) /* Command & Conquer 3's and Kane's Wrath's: a Tiberium */ \
	X(TIBERIUM_CRYSTAL_TYPE2) /* crystal's look, one of five (its field gives it one: CC3Tiberium.h; its model's */ \
	X(TIBERIUM_CRYSTAL_TYPE3) /* frame shows how much it holds, RA3ModelDraw) */ \
	X(TIBERIUM_CRYSTAL_TYPE4) \
	X(TIBERIUM_CRYSTAL_TYPE5) \
	X(MONEY_STORED_AMOUNT_1) /* for the model states only (drawConditions: how */ \
	X(MONEY_STORED_AMOUNT_2) /* full an ore mine is, a miner's load: one quarter each) */ \
	X(MONEY_STORED_AMOUNT_3) \
	X(MONEY_STORED_AMOUNT_4) \
	X(DOCKING_EXTRACT) /* an ore mine's crane on its trip for the next */ \
	X(DOCKING_RETURN) /* load (OreNodeBehavior's ExtractAnimation, ReturnAnimation, MoveBackAnimation: */ \
	X(DOCKING_MOVEBACK) /* SupplyWarehouseDockUpdate) */ \
	X(LAUNCHED) /* shot up by a man-cannon, before its parachute (RA3EjectPassengersUpdate) */ \
	X(THROWN_PROJECTILE) /* a unit flying itself as a projectile (the Sickle's leap, the Dolphin's jump: RA3SelfProjectileUpdate) */ \
	X(AFFECTED_BY_EMP) /* disabled by an EMP, for the model states only (RA3DrawableExtension::getDrawConditions) */ \
	X(SPECIAL_WEAPON_ONE) /* Red Alert 3's 56..61, a WeaponFire ability's WhichSpecialWeapon from */ \
	X(SPECIAL_WEAPON_TWO) /* its unpacking to its end (busy34.c 76C3E0 / 785870, E1; RA3SpecialAbilityUpdate); read by */ \
	X(SPECIAL_WEAPON_THREE) /* the Sickle's ExtraCrushLevels (crusher level 11 in its leap) */ \
	X(SPECIAL_WEAPON_FOUR) \
	X(SPECIAL_WEAPON_FIVE) \
	X(SPECIAL_WEAPON_SIX) \
	X(ATTACK_MOVING) /* Red Alert 3's 153, while an attack-move runs (8019C0 / 8000E0 / 81A990 on, 801A40 / 80C1E0 off, E2); read by the target scan's gate (7FE520, E1) */ \
	X(JUST_BUILT) /* Red Alert 3's 266, JustBuiltTime frames from a unit's exit (7BA770 7BB3E5 E2, R45B-7 E3; RA3WeaponStatuses::setTimedCondition); the release list tells */ \
	X(PACKING_TYPE_1) /* Red Alert 3's 202, n frames from a MovementSpecialPower's end with BusyDurationOnExit (7B58F0 -> 734FC0(0xCA, n), E2: the Imperial engineer's pant; RA */ \
	X(WEAPONBARREL_01) /* bits 456..460 */ \
	X(WEAPONBARREL_02) \
	X(WEAPONBARREL_03) \
	X(WEAPONBARREL_04) \
	X(WEAPONBARREL_05) \
	X(SPECIAL_POWER_SELECTED) /* bits 461..462 */ \
	X(SPECIAL_POWER_SELECTED_PENDING) \
	X(BUILD_PLACEMENT_CURSOR) \
	X(PARKINGPLACE_HELIPAD_DOOR_OPENING) \
	X(PARKINGPLACE_HELIPAD_DOOR_OPEN) \
	X(PARKINGPLACE_HELIPAD_DOOR_CLOSING) \
	X(PARKINGPLACE_HELIPAD_DOOR_CLOSED) \
	X(EMOTION_CELEBRATING) \
	X(HIDDEN) \
	X(BUILD_VARIATION_ONE) \
	X(BUILD_VARIATION_TWO) \
	X(IMPENDING_DOOM) \
	X(LANDING) \
	X(LOCOMOTOR_TAXIING) \
	X(USER_18) /* Kane's Wrath bit 470: NODBunkerTruck ModelConditionsWhenNotEmpty */ \
	X(BUILDING_A_METAUNIT) /* Kane's Wrath bit 364: Epic unit door exit */ \
	X(CONSTRUCTING_A_METAUNIT) /* Kane's Wrath bit 365: Epic unit under construction */

//-------------------------------------------------------------------------------------------------
/** The rest of Red Alert 3's and Uprising's (XSD ModelConditionFlagType), in the data's order: a state, a filter or an effect of the
	data that names one is kept, and set by the data's own modifiers and nuggets */
//-------------------------------------------------------------------------------------------------
#define SAGE_MODEL_CONDITIONS_DATA(X) \
	X(POST_RUBBLE) X(DECAY) X(DESTROYED_WHILST_BEING_CONSTRUCTED) X(COLLAPSING) X(PARACHUTE_LAND) \
	X(INSIDE_GARRISON) X(WEAPONSET_PASSENGER_TYPE_ONE) X(WEAPONSET_PASSENGER_TYPE_TWO) X(WEAPONSET_TOGGLE_2) \
	X(WEAPONSET_TOGGLE_3) X(WEAPONSET_SPECIAL_UPGRADE) X(WEAPONSET_GARRISONED) X(WEAPONSET_CLOSE_RANGE) \
	X(WEAPONSET_CONTESTING_BUILDING) X(WEAPONSET_RIDER1) X(WEAPONSET_RIDER2) X(WEAPONSET_RIDER3) \
	X(WEAPONSET_RIDER4) X(WEAPONSET_SPECIAL_ONE) X(WEAPONSET_SPECIAL_TWO) X(WEAPONSET_CONTAINED) \
	X(WEAPONSET_MOUNTED) X(SWAPPING_TO_WEAPONSET_1) X(SWAPPING_TO_WEAPONSET_2) X(SWAPPING_TO_WEAPONSET_3) \
	X(WEAPONSTATE_THREE) X(WEAPONSTATE_CLOSE_RANGE) X(WEAPONSTATE_CONTAINED) X(WEAPONSLOTID_01) X(WEAPONSLOTID_02) \
	X(WEAPONSLOTID_03) X(WEAPONSLOTID_04) X(WEAPONSLOTID_05) X(DESTROYED_WEAPON) X(WEAPON_TOGGLING) \
	X(ATTACKING_STRUCTURE) X(ATTACKING_POSITION) X(PREATTACK_D) X(PREATTACK_E) X(FIRING_OR_PREATTACK_D) \
	X(FIRING_OR_PREATTACK_E) X(FIRING_D) X(FIRING_E) X(FIRING_OR_RELOADING_D) X(FIRING_OR_RELOADING_E) \
	X(RELOADING_D) X(RELOADING_E) X(BETWEEN_FIRING_SHOTS_D) X(BETWEEN_FIRING_SHOTS_E) X(USING_WEAPON_D) \
	X(USING_WEAPON_E) X(DOOR_HELIPAD_OPENING) X(DOOR_HELIPAD_CLOSING) X(DOOR_HELIPAD_WAITING_OPEN) \
	X(DOOR_HELIPAD_WAITING_TO_CLOSE) X(DYING_WASMOVING) X(DYING_WASATTACKING) X(WANDER) X(WALKING) X(CHARGING) \
	X(MOVING_OUT_OF_THE_WAY) X(RUNNING_OFF_MAP) X(COMING_OUT_OF_FACTORY) X(DIVING) X(SWOOPING) X(MARCHING) \
	X(WADING) X(SWIMMING) X(SCALING_WALL) X(SCALING_WALL_HORDE) X(UNIT_ACTIVELY_BEING_CONSTRUCTED) X(BURNT_MODEL) \
	X(BURNT_TEXTURE) X(BURNINGDEATH) X(DOCKING_FILL) X(DOCKING_PRE_DOCK) X(HARVEST_PREPARATION) X(HARVEST_ACTION) \
	X(PASSENGER) X(TRANSPORT_MOVING) X(TRANSPORT_STOPPED) X(SIEGE_CONTAIN) X(PREPARING) X(PACKING_TYPE_2) \
	X(PACKING_TYPE_3) X(PACKING_TYPE_4) X(PACKING_TYPE_5) X(PACKING_TYPE_6) X(PHANTOM_STRUCTURE) \
	X(FORMATION_PREVIEW) X(WORLD_BUILDER) X(DEBUG) X(START_CAPTURE) X(CANCEL_CAPTURE) X(CAPTURING) X(EATING) \
	X(ABOUT_TO_HIT) X(DESTROYED_FRONT) X(DESTROYED_RIGHT) X(DESTROYED_BACK) X(DESTROYED_LEFT) \
	X(WEAPONLOCK_PRIMARY) X(WEAPONLOCK_SECONDARY) X(WEAPONLOCK_TERTIARY) X(WEAPONLOCK_QUATERNARY) \
	X(WEAPONLOCK_QUINARY) X(GUARDING) X(LEVELED) X(MOUNTED) X(RESURRECTED) X(ATTACHED) X(DRAFTED) X(BASE_BUILD) \
	X(REACT_1) X(REACT_2) X(REACT_3) X(REACT_4) X(REACT_5) X(REACT_6) X(HIT_REACTION) X(HIT_LEVEL_1) \
	X(HIT_LEVEL_2) X(HIT_LEVEL_3) X(AIM_STRAIGHT) X(AIM_LOW) X(AIM_NEAR) X(AIM_FAR) X(PASSENGER_VARIATION_1) \
	X(PASSENGER_VARIATION_2) X(PASSENGER_VARIATION_3) X(PASSENGER_VARIATION_4) X(PASSENGER_VARIATION_5) \
	X(SPECIAL_POWER_1) X(SPECIAL_POWER_2) X(SPECIAL_POWER_3) X(SPECIALPOWER2_READY) X(SPECIALPOWER3_READY) \
	X(SPECIALPOWER4_READY) X(SPECIALPOWER5_READY) X(SPECIALPOWER6_READY) X(SPECIALPOWER7_READY) \
	X(SPECIALPOWER8_READY) X(SPECIALPOWER9_READY) X(USING_SPECIAL_ABILITY) X(DEFLECT_SPECIAL_POWER) X(RIDERLESS) \
	X(HORDE_EMPTY) X(PRIMARY_FORMATION) X(ALTERNATE_FORMATION) X(CAPTURE_100) X(CAPTURE_75) X(CAPTURE_50) \
	X(CAPTURE_25) X(CAPTURE_0) X(INVISIBLE_STEALTH) X(INVISIBLE_CAMOUFLAGE) X(TURRET_ANGLE_0) X(TURRET_ANGLE_90) \
	X(TURRET_ANGLE_180) X(TURRET_ANGLE_270) X(ARMORSET_VETERAN) X(ARMORSET_ELITE) X(ARMORSET_HERO) \
	X(ARMORSET_WEAK_VERSUS_BASEDEFENSES) X(ARMORSET_ALTERNATE_FORMATION) X(ARMORSET_MOUNTED) \
	X(ARMORSET_PLAYER_UPGRADE) X(ARMORSET_PLAYER_UPGRADE_2) X(ARMORSET_PLAYER_UPGRADE_3) X(ARMORSET_UNBESIEGEABLE) \
	X(UPGRADED_ARMOR) X(EMOTION_TAUNTING) X(EMOTION_DOOM) X(EMOTION_POINTING) X(EMOTION_GUNG_HO) \
	X(EMOTION_LOOK_TO_SKY) X(EMOTION_AMUSED) X(EMOTION_MORALE_HIGH) X(EMOTION_MORALE_LOW) X(EMOTION_COWER) \
	X(EMOTION_DISSIDENT) X(EMOTION_UNCONTROLLABLY_AFRAID) X(EMOTION_BRACE_FOR_BEING_CRUSHED) \
	X(EMOTION_CHEER_FOR_ABOUT_TO_CRUSH) X(EMOTION_ALERT) X(EMOTION_AFRAID) X(EMOTION_TERROR) X(EMOTION_PANIC) \
	X(INVULNERABLE) X(SPECIAL_ENEMY_NEAR) X(UNCONTROLLABLE) X(LEASHED_RETURNING) X(SAIL_FLAPPING) \
	X(SAIL_BLOWN_RIGHT) X(SAIL_BLOWN_LEFT) X(PARALYZED) X(UNDERPOWERED) X(TIBERIUM_GROWING) \
	X(MARKED_FOR_HUNT_TACTIC) X(MARKED_FOR_NO_SKIRMISH_RECRUIT) X(LOCOMOTOR_FREEFALL) X(LOCOMOTOR_WANDER) \
	X(LOCOMOTOR_PANIC) X(LOCOMOTOR_SUPERSONIC) X(LOCOMOTOR_MOUNTED) X(LOCOMOTOR_ENRAGED) X(LOCOMOTOR_SCARED) \
	X(LOCOMOTOR_CONTAINED) X(LOCOMOTOR_COMBO) X(LOCOMOTOR_COMBO2) X(LOCOMOTOR_COMBO3) X(LOCOMOTOR_WALL_SCALING) \
	X(LOCOMOTOR_CHANGING_FIRINGARC) X(LOCOMOTOR_BURNINGDEATH) X(USING_COMBO_LOCOMOTOR) X(VEHICLE_CRUSH_LEFT) \
	X(VEHICLE_CRUSH_RIGHT) X(VEHICLE_CRUSH_CENTER) X(HEALTH_PERCENT_0) X(HEALTH_PERCENT_25) X(HEALTH_PERCENT_50) \
	X(HEALTH_PERCENT_75) X(HEALTH_PERCENT_100) X(REPAIRING_DISABLED) X(PLAYER_POWER_1) X(FROZEN) X(CHRONORIFT) \
	X(INFILTRATED_DISABLE) X(INFILTRATED_RADAR_FREEZE) X(INFILTRATED_STEAL_MONEY) X(INFILTRATED_VISION) \
	X(INFILTRATED_ENERGY) X(INFILTRATED_RESET) X(INFILTRATED_VISION_UNITS) X(WEAPONSLOTID_06) X(WEAPONSLOTID_07) \
	X(WEAPONSLOTID_08) X(WEAPONSLOTID_09) X(WEAPONSLOTID_10) X(BUILD_PLACEMENT_HINT) X(DEATH_6) X(DEATH_7) \
	X(DEATH_8) X(DEATH_11) X(DEATH_12) X(DEATH_13) X(DEATH_14) X(DEATH_15) X(SUCKED_UP_HIGH) \
	X(POPULATION_FULL) X(POPULATION_SLIGHTLY_LOW) X(POPULATION_LOW) X(POPULATION_REALLY_LOW) X(POPULATION_ZERO) \
	X(UNREST_FULL) X(UNREST_SLIGHTLY_LOW) X(UNREST_LOW) X(UNREST_REALLY_LOW) X(UNREST_ZERO) \
	X(TIBERIUM_FULL) X(TIBERIUM_SLIGHTLY_LOW) X(TIBERIUM_LOW) X(TIBERIUM_REALLY_LOW) X(TIBERIUM_ZERO) \
	X(BASE_TIER_1) X(BASE_TIER_2) X(BASE_TIER_3) X(BASE_POWER) X(BASE_DEFENSES) \
	X(BASE_STRATEGIC_BUILDING_1) X(BASE_STRATEGIC_BUILDING_2) X(BASE_STRATEGIC_BUILDING_3) \
	X(BASE_STRATEGIC_BUILDING_4) X(BASE_STRATEGIC_BUILDING_5)

#define SAGE_MODEL_CONDITIONS(X) \
	SAGE_MODEL_CONDITIONS_SET(X) \
	SAGE_MODEL_CONDITIONS_DATA(X)
