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
// RA3SpecialAbilityUpdate.h -- CustomSageEngine (Red Alert 3, R5.9): Red Alert 3's SpecialAbilityUpdate and
// WeaponFireSpecialAbilityUpdate. Its special power (a SpecialPowerModule with UpdateModuleStartsAttack), at a unit, at
// a place or at none (around itself): the object goes within StartAbilityRange of the target, unpacks (UnpackTime,
// UnpackConditions on), triggers the power (its reload starts, its SelfAttributeModifier: SpecialPowerModule; statuses
// on: TriggerStatus) and fires its special weapon once, if it has one (at the target, the place, or where it stands);
// then packs (PackTime, busy at least BusyTime) and clears the statuses ExitClearStatus. Yuriko's psychic blast,
// Natasha's pilot snipe, the war bear's roar (a weapon); the Imperial Warrior's banzai, the Shinobi's smoke bomb (none).
// (R5.13) FaceTarget (the default): in range, it first turns to face a unit or a place it is aimed at (at most 3 s: the
// Akula's ultra torpedoes go straight ahead); StartAbilityRange 0: its weapon's range.
// (Red Alert 3's DominateEnemySpecialPower) DominateRadius: when it triggers, the objects within it that DominateFilter
// takes become its owner's (the spy's bribe), DominatedFX on each.
//
//   Behavior = RA3SpecialAbilityUpdate ModuleTag_RA3SpecialAbility1
//     SpecialPowerTemplate = RA3_SpecialPower_PilotSnipe
//     Weapon = RA3_SovietCommandoPilotSnipeWeapon    ; none: it only triggers
//     StartAbilityRange = 500
//     UnpackTime = 1000
//     PackTime = 0
//     BusyTime = 200
//     UnpackConditions = USER_1
//     FaceTarget = No                                 ; (the carrier's EMP missile)
//     TriggerSound = SOV_Sickle_MoveLeapMS
//     TriggerStatus = UNATTACKABLE                    ; Red Alert 3's names (RA3WeaponStatuses), and the engine's
//     ExitClearStatus = UNATTACKABLE
//     DominateRadius = 65                             ; (the spy's bribe)
//     DominateFilter = ANY ENEMIES +VEHICLE +INFANTRY
//     DominatedFX = FX_AlliedBribeHit
//     ReplaceWith = JapanPowerPlant                   ; (R6.4: ReplaceSelfSpecialAbility) once packed, that instead of it
//     ReplaceUnpackTime = 2000                        ; how long the new building unpacks (NewObjectUnpackTime); 0: its own
//     ReplaceOptions = CHECK_BUILD_ASSISTANT DISABLE_DURING_REPLACE COPY_UPGRADES DISABLE_NEW_OBJECT_DURING_UNPACK
//   End
// (R6.4) Red Alert 3's ReplaceSelfSpecialAbility: a Japanese nanocore, an MCV, a Sputnik goes to the place, packs
// (PackTime: held, DISABLE_DURING_REPLACE) and becomes the building there (the construction yard, the outpost),
// which unpacks under construction (RA3StructureUnpackUpdate); CHECK_BUILD_ASSISTANT: only on free ground it may build
// on (else nothing happens); a construction yard packs into its MCV (held while it "unpacks":
// DISABLE_NEW_OBJECT_DURING_UNPACK); COPY_UPGRADES: its object upgrades go with it.
// (CustomSageEngine, multi-game 1.3.10: Command & Conquer 3's ChainedButton) ChainedPower: once it has triggered, the object uses
// that power of its own at the same target (the unit, the place, or none): the Zone Troopers walk within jump range
// (SpecialPowerGetToJumpJetRange), then jump (SpecialPowerJumpJetDispatch).
//     ChainedPower = CC3_SpecialPowerJumpJetDispatch
// (CustomSageEngine, multi-game 1.3.10b: Command & Conquer 3's SwitchLocomotorsSpecialAbilityUpdate, the Shadows' gliders)
// SwitchLocomotors = FLY: once it triggers, its upgraded locomotor set (the flying one: it rises to the locomotor's
// height); LAND: it glides down within LandingRange of the place (lower the nearer), lands once it triggers there and
// then has its own set again (then it packs: its ExitClearStatus off).
//     SwitchLocomotors = LAND
//     LandingRange = 320
// (CustomSageEngine, multi-game 1.3.17a: Command & Conquer 3's TeleportSpecialAbilityUpdate, the Shock Troopers' blink packs, the
// Firehawk's stratofighter booster) Teleport: once it triggers it is at the place (at most TeleportMaxDistance away
// along the way there; TeleportHeight above the ground: an aircraft), SourceWeapon fired where it was and
// DestinationWeapon where it is; a squad's members there too, each at its place (CC3HordeContain::membersTeleport).
//     Teleport = Yes
//     TeleportMaxDistance = 750
//     TeleportHeight = 0
//     SourceWeapon = CC3_AlienShockTrooperBlinkWeapon
//     DestinationWeapon = CC3_AlienShockTrooperBlinkWeapon2
// ---------------------------------------------------------------------------

#pragma once

#include "Common/ModelState.h"
#include "GameLogic/Module/RA3SpecialPowerModule.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/RA3ObjectFilter.h"
#include "GameLogic/WeaponEffect.h"

#include <vector>

class AIUpdateInterface;
class SageChildMachine;
class SageFXList;
class RA3ObjectCreationList;
class RA3SpecialPowerTemplate;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3SpecialAbilityUpdateModuleData : public UpdateModuleData
{
public:
	const RA3SpecialPowerTemplate *m_specialPowerTemplate = nullptr;
	const WeaponTemplate *m_weapon = nullptr;
	Real m_startAbilityRange = 10000000.0f;
	UnsignedInt m_unpackTime = 0;       ///< frames
	UnsignedInt m_packTime = 0;
	UnsignedInt m_busyTime = 0;
	ModelConditionFlags m_unpackConditions;
	ModelConditionFlags m_activeConditions;      ///< (IDA round 9, 9.3.5) ActiveModelCondition: from the order to its end
	ModelConditionFlags m_unpackingConditions;   ///< (2026-10-29) only while it unpacks (UNPACKING)
	ModelConditionFlags m_packingConditions;     ///< (2026-10-29) while it packs up (PACKING: the bear's roar)
	ModelConditionFlags m_specialWeaponConditions;	///< CustomSageEngine (rules 4, MC-1 L2) WhichSpecialWeapon's SPECIAL_WEAPON_n: from its unpacking's start to its end
	Bool m_faceTarget = TRUE;           ///< (R5.13)
	Int m_weaponSlotId = -1;            ///< (2026-10-29) its weapon fired from this game slot's bones (-1: the engine PRIMARY's)
	Int m_weaponSlotOrdering = 0;       ///< (its WeaponSlotType: 0 PRIMARY ...)
	AsciiString m_triggerSound;
	std::vector<AsciiString> m_triggerStatus;	///< on when it triggers
	std::vector<AsciiString> m_exitClearStatus;	///< off when it is done
	std::vector<AsciiString> m_replaceWith;	///< (R6.4) ReplaceSelfSpecialAbility: what it becomes (the first)
	const RA3ObjectCreationList *m_projectileReplaceOCL = nullptr; ///< Uprising ProjectileReplaceSelfSpecialAbility OtherObjectCreationList
	UnsignedInt m_replaceUnpackTime = 0;		///< frames; 0: the new one's own
	Int m_ra3ReplaceUnpackFrames = -1;		///< (Route 1 R1-1, 0x7D8FA0/0x7DB8D0) truncated (int)(seconds * 15.0f); -1: use m_replaceUnpackTime
	UnsignedInt m_replaceOptions = 0;		///< REPLACE_* bits
	std::vector<AsciiString> m_assemble;	///< (R6.4 (3)) AssembleStructureSpecialAbilityUpdate: the building it puts up there
	UnsignedInt m_assemblyTime = 0;		///< frames it is under construction
	AsciiString m_assemblyCondition;	///< its model condition meanwhile
	Bool m_busyDuringAssembly = FALSE;	///< held meanwhile
	const RA3SpecialPowerTemplate *m_chainedPower = nullptr;	///< (multi-game 1.3.10) used next, at the same target
	Int m_switchLocomotors = SWITCH_NONE;	///< (multi-game 1.3.10b) SWITCH_*
	Real m_landingRange = 0.0f;		///< (multi-game 1.3.10b) it glides down from there
	Bool m_teleport = FALSE;			///< (multi-game 1.3.17a) it is at the place once it triggers
	Real m_teleportMaxDistance = 0.0f;	///< (0: any distance)
	Real m_teleportHeight = 0.0f;		///< above the ground there
	const WeaponTemplate *m_sourceWeapon = nullptr;		///< fired where it was
	const WeaponTemplate *m_destinationWeapon = nullptr;	///< fired where it is
	Bool m_reconstitute = FALSE;	///< (IDA round 13, 13.5) Options RECONSTITUTE_STORED_COMMAND: AIUpdateInterface::ra3StoreCommand
	Bool m_mustFinish = FALSE;		///< (S3-3) Options MUST_FINISH_ABILITY: a command does not call it off
	Bool m_busyDuringUnpack = FALSE;	///< (S3-3) Options BUSY_DURING_UNPACK: not called off while it unpacks
	Bool m_busyDuringPack = FALSE;	///< (S3-3) Options BUSY_DURING_PACK: not called off while it packs
	/// (the BUSY package, B1; the coordinator 11-18) BusyForDuration as the original's 15 a second, truncated (frames; 7CBA60:
	/// trunc(Busy x 15) from the trigger): rules 4 unless CSE_RA3_ABILITY_BUSY_OLD=1 (m_busyTime: the old way's, rounded up)
	UnsignedInt m_busyTimeR4 = 0;
	/// (B2) FreezeAfterTriggerDuration (frames: 7BBFD0 truncates the seconds to whole ones first, then x 15): rules 4 unless
	/// CSE_RA3_ABILITY_FREEZE_OLD=1
	UnsignedInt m_freezeTime = 0;
	std::vector<AsciiString> m_triggerStatusR4;	///< (B3) WeaponFire's SetObjectStatusOnTrigger: rules 4 unless CSE_RA3_ABILITY_TRIGSTATUS_OLD=1
	std::vector<AsciiString> m_exitClearStatusR4;	///< (B3) its ClearObjectStatusOnExit
	UnsignedInt m_abilityOptions[2] = { 0, 0 };	///< (B4) Options' bits (AbilityOptions): rules 4 unless CSE_RA3_ABILITY_OPTPARSE_OLD=1
	/// (rules 4, F-13; R34-05, E1: md+0x38) ParalyzeDurationWhenAborted (frames: trunc(seconds x 15), 773E10): its unit busy
	/// that long after an abort (AIUpdateInterface::ra3BusyFor); rules 4 unless CSE_RA3_SCRAMBLE96_OLD=1
	UnsignedInt m_paralyzeAbortTime = 0;
	/// CustomSageEngine (rules 4, E147 12-04, the RP11 package (b); R46T-2: 70A300 reads the data's +0xF8, E2) ClearTriggerDistance (XSD
	/// ReplaceSelfSpecialAbility.xsd: 120; the importer writes it): CLEAR_LOCATION's early clearing within it (3D) of the place;
	/// read in rules 4 unless CSE_RA3_REPLACE_EARLY_CLEAR_OLD=1
	Real m_clearTriggerDistance = 120.0f;
	Real m_dominateRadius = 0.0f;
	RA3ObjectFilter m_dominateFilter;
	const SageFXList *m_dominatedFX = nullptr;
	/// Uprising BeamSpecialAbilityUpdate (0x7D0140 / 0x7D0330: Future Tank X-1 Riot Beam criss-cross sweep)
	UnsignedInt m_beamDuration = 0;         ///< frames (> 0 enables BeamSpecialAbilityUpdate STATE_BEAM)
	Real m_beamSweepDistance = 0.0f;        ///< SweepDistance (e.g. 40)
	UnsignedInt m_beamDamageInterval = 0;   ///< frames between beam weapon firings (0: every frame)
	UnsignedInt m_beamOptions = 0;          ///< bit 0: SWEEP_CRISSCROSS, bit 1: DIAGONAL_SWEEPING, bit 2: FIRES_MULTIPLE_LASERS
	std::vector<Int> m_beamLaserIds;        ///< LaserState IDs lit during sweep (e.g. 101 102)
	Bool m_beamDissipateOnDead = FALSE;     ///< DissapateWhenTargetDead
	/// (740440, 6DB1E0) PreparationTime: between its unpacking and its trigger, frames (written for the monitored abilities only)
	UnsignedInt m_prepTime = 0;
	/// (7BBFD0, 773E10) StartRechargeOnExit: its power reloads from its end, not its trigger; called off: it does not
	Bool m_rechargeOnExit = FALSE;
	/// (Command & Conquer 3's ActivateModuleSpecialPower, 5FCBC2) the powers of its object it sets off as it triggers, and where
	struct Activated
	{
		const RA3SpecialPowerTemplate *power;
		Int at;	///< 0 SELF_POSITION, 1 TARGET_POSITION, 2 TARGET_OBJECT
	};
	std::vector<Activated> m_activated;
	UnsignedInt m_persistentPrepTime = 0;	///< frames; it gets ready and triggers again, m_persistentCount times in all
	Int m_persistentCount = -1;	///< below 0: without end
	UnsignedInt m_preTriggerUnstealth = 0;	///< frames before its unpacking is done
	Real m_timeVariation = 0.0f;
	Int m_packingVariation = 0;	///< 1 to 6: PACKING_TYPE_n
	AsciiString m_packSound;
	AsciiString m_unpackSound;
	UnsignedInt m_paralyzeDoneTime = 0;
	Int m_triggerXP = 0;
	AsciiString m_triggerModifier;
	UnsignedInt m_triggerModifierTime = 0;
	Real m_fleeRange = 0.0f;
	UnsignedInt m_minimumUnpackTime = 0;    ///< Uprising RU1-17 (0x0076E7E0): MinimumUnpackTimeAfterSpecialPowerInitiation frames
	UnsignedInt m_requireAndSpendTiberium = 0; ///< CC3 1.9 0x5DB743 / 0x623B90 (+204): RequireAndSpendTiberiumOnCaster

	enum
	{
		REPLACE_CHECK_BUILD_ASSISTANT = 0x01,
		REPLACE_DISABLE_DURING_REPLACE = 0x02,
		REPLACE_COPY_UPGRADES = 0x04,
		REPLACE_DISABLE_NEW_OBJECT_DURING_UNPACK = 0x08,
		REPLACE_IGNORE_TERRAIN_RESTRICTIONS = 0x10,
		REPLACE_CLEAR_LOCATION = 0x20,
		REPLACE_OVER_ENEMIES = 0x40,
		REPLACE_TRANSFER_EXPERIENCE = 0x80,
	};
	enum { SWITCH_NONE, SWITCH_FLY, SWITCH_LAND };

	static void buildFieldParse(MultiIniFieldParse &p);
	static void parseReplaceOptions(INI *ini, void *instance, void *store, const void *userData);
	/// (the BUSY package, B4) "AbilityOptions = 12 26 28": the bits into UnsignedInt[2] (the other ability modules too)
	static void parseAbilityOptions(INI *ini, void *instance, void *store, const void *userData);
	/// (758730) a time of its data's, in milliseconds, in frames
	static UnsignedInt framesOf(UnsignedInt ms);
};

//-------------------------------------------------------------------------------------------------
class RA3SpecialAbilityUpdate : public UpdateModule,
                                public RA3SpecialPowerUpdateInterface
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3SpecialAbilityUpdate, "RA3SpecialAbilityUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3SpecialAbilityUpdate, RA3SpecialAbilityUpdateModuleData )

public:
	RA3SpecialAbilityUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	// RA3SpecialPowerUpdateInterface
	virtual Bool initiateIntentToDoSpecialPower( const RA3SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool isSpecialAbility() const override { return TRUE; }
	virtual Bool isSpecialPower() const override { return TRUE; }
	virtual Bool isActive() const override { return m_state != STATE_IDLE || m_stage != STAGE_NONE; }	///< (51C070)
	virtual Bool isPowerCurrentlyInUse() const override { return isActive() && !ra3CanRetriggerReplace(); }
	Bool ra3IsForPower( const RA3SpecialPowerTemplate *sp ) const { return sp != nullptr && getRA3SpecialAbilityUpdateModuleData()->m_specialPowerTemplate == sp; }
	const RA3SpecialPowerTemplate *ra3ChainedPower() const { return getRA3SpecialAbilityUpdateModuleData()->m_chainedPower; }	///< (ChainedButton's) used next
	virtual Bool ra3CanUseAt( const Coord3D *at, Real angle ) const override;
	Bool ra3CanRetriggerReplace() const;

	virtual UpdateSleepTime update() override;

	// what its machine asks and has it do (RA3FsmTableAbility.inl)
	static RA3SpecialAbilityUpdate *ofPower( Object *obj, UnsignedInt power );
	/// the order 96 that waited in the unit's slot (RA3AIUpdateInterface::ra3KeepPowerState)
	static void takeUnitFor( Object *obj, UnsignedInt power, Object *target );
	/// the module as an ability, or null: a toggle, EjectPassengers, the time belt and the capture are none while they go their old way
	static RA3SpecialAbilityUpdate *of( BehaviorModule *module );
	Bool inStartRange( const Coord3D *from = nullptr ) const;
	Bool approachSpot( const Coord3D &goal, Coord3D &spot ) const { return ra3ApproachSpot( goal, spot ); }
	Bool mustBeInRange() const;
	Bool facesTarget() const;
	void sawTargetAt( const Coord3D &at ) { m_walkGoal = at; }
	const Coord3D &targetSeenAt() const { return m_walkGoal; }
	void noteFailed( Int why );
	Bool needsUnpacking() const;
	Bool needsPacking() const;
	virtual void startUnpacking();
	virtual void startPacking();
	virtual Bool stepAnimation();
	virtual void startPreparing();
	virtual Bool isPrepared();
	void stopPreparing();
	virtual void trigger();
	Bool preparesAgain();
	void finished();

	/// (S3-3, IDA round 11 11.6) a command of the player's or a script's has come (AIUpdateInterface::aiDoCommand): the
	/// object's abilities going on are called off, as the original's main machine leaving state 96 cancels the ability
	/// (when it may be: not MUST_FINISH_ABILITY, not in a BUSY_DURING_* stage), without packing first
	static void onCommand(Object *obj);
	/// one of its abilities is turning it to its target (87)
	static Bool turnsNow( const Object *obj );
	/// (rules 4, F7) state 96's questions (IDA round 22 B 22.4.1): an ability of this power going on (7EEA00's module,
	/// its vt[1]: 70A540 -> the update module's +36 interface [2] isActive, IDA round 23 B 23.4.6), and calling it off
	/// as 96 is left (7EEA40 -> 773E10(0, 1): callOff's rules; isSpecialAbility && isActive, 23.4.6)
	static Bool activeFor(Object *obj, UnsignedInt powerID);
	static void callOffFor(Object *obj, UnsignedInt powerID, Bool orderDriven = TRUE);
	/// CustomSageEngine (rules 4, E187 12-07, the damage package: NBM-7 / R44C-11; 7CEAB0 -> 727AC0 -> 6F6040 -> vt+144 773E10(0, 1), E1 + E2)
	/// a cold level with OnEnterCancelSpecialAbilities entered (RA3SecondaryDamageTracker): each of obj's abilities whose machine is in
	/// 99 Unpack .. 102 Pack (ours STATE_UNPACK, STATE_PACK) aborted (ra3Abort), but one packing up (the module's +56 1 / 3: 774230 /
	/// 758550) whose power has no reload (839C50 0: the toggles, the Unpack / PackReplaceSelf ...). TRUE if one was
	static Bool ra3CancelForFreeze(Object *obj);
	/// CustomSageEngine (rules 4, E256 12-14, the fourth cycle's no. 6 CANCEL_ABILITY_CMD; R51-18 = R51B-63..65, E2) a game of rules 4 with
	/// CSE_RA3_CANCEL_ABILITY_CMD_OLD not 1: a player's power command calls the unit's abilities off first (RA3Commands.cpp
	/// ra3CancelForPress: ra3CancelForFreeze and the toggles'), and a command of any source but the computer's calls one off (onCommand;
	/// AIUpdateInterface::aiDoCommand)
	static Bool ra3CancelCmdOn();
	/// (rules 4, e19_exp) canReplaceHere's check at a place: what it becomes turned by replaceAngle's rule for the angle asked
	/// (INVALID_ANGLE: the building's PlacementViewAngle, else its own facing), with canReplaceHere's options; asked by the AI's
	/// choice of where a unit unpacks, as a safeguard (RA3AIPlayer::findExpansionPlace; canReplaceHere checks where it stops)
	Bool canReplaceAt( const Coord3D &where, Real angle ) const;
	/// (rules 4, e19_exp) obj's ability that makes it into building (its first ReplaceWith), or null
	static const RA3SpecialAbilityUpdate *replacingInto( const Object *obj, const ThingTemplate *building );
	/// CustomSageEngine (E121 11-30, the interface package BTN-1; r43_result_A-cont 8-1, R43A-12: AD5510 -> 6EB150, AD4B60 -> 6EAA00, E1) the
	/// building obj's ability of this power puts down where the player places it: an Unpack's (ReplaceSelfSpecialAbility) first
	/// ReplaceWith that is a STRUCTURE, an AssembleStructure's first Assemble that is one; null if none. For the interface only
	static const ThingTemplate *placedBuilding( const Object *obj, const RA3SpecialPowerTemplate *sp );
	/// CustomSageEngine (E121 11-30, BTN-1; R43A-12: B15000 / B14C70 -> A94B00 -> 5535F0, E1: the build assistant, the unit the builder) the
	/// legal build code of the building obj's ability places (placedBuilding) at `at`, turned `angle`: an Unpack's options as
	/// replaceCode's (NO_OBJECT_OVERLAP, IGNORE_BUILDER, TERRAIN_RESTRICTIONS unless REPLACE_IGNORE_TERRAIN_RESTRICTIONS), an
	/// AssembleStructure's as canAssembleThere's; -1 when none of its abilities places that building. (B14C70 passes 0xC0CAB: the ground, and
	/// the units and others' cells, 0xC0821, as ours; its other bits ask nothing there: 2 is for a DOZER, 8, 0x80 and 0x400 for what 2 and 4 look at, E1) For the interface only (the logic asks canReplaceHere / canAssembleThere)
	static Int unpackCode( const Object *obj, const ThingTemplate *building, const Coord3D &at, Real angle );
	/// (the BUSY package, B1) a status on or off by Red Alert 3's name (RA3WeaponStatuses, and the engine's of that name where
	/// it mirrors): AIUpdateInterface's busy time (IGNORE_AI_COMMAND)
	static void setNamedStatus(Object *obj, const char *status, Bool on);
	/// CustomSageEngine (rules 4, S-A1b) set by AIUpdateInterface::ra3GiveKeptCommand around a kept power's order given back when the
	/// busy time is over: its first steps (the unpack's start) the next frame, not this one (t35a, E3: 1021's kamikaze re-sent
	/// at 2260 unpacks from 2261, triggers 2268); off again after the order
	static void setReexecDelay(Bool on) { s_reexecDelay = on; }
	static Bool s_reexecDelay;	///< (S-A1b) see setReexecDelay (within one call: not saved)
	/// (the BUSY package, B4) rules 4 unless CSE_RA3_ABILITY_OPTPARSE_OLD=1: its Options from AbilityOptions
	static Bool optParseOn();
	/// CustomSageEngine (rules 4, Allied Playtest-17 #8: ra3_1.12.game.i64 0x007385D0 -> 0x00558D20, E1 + E2)
	/// WeaponFireSpecialAbilityUpdate::isValidTargetLocation min/max range gate for ground targeting (CSE_RA3_SP_MIN_RANGE_CURSOR_OLD unset).
	static Bool spMinRangeCursorOn();
	static Bool isValidTargetLocation( const Object *caster, const RA3SpecialPowerTemplate *sp, const Coord3D &targetPos );
	/// CustomSageEngine (rules 4, SM-17; IDA R34-14, E1 + E2) the Options' approach and range bits (FAIL_WITH_INVALID_APPROACH 30,
	/// USE_OBJECT_GEOMETRY_FOR_WITHIN_RANGE_CHECK 20, LOSE_STEALTH_ON_TRIGGER 9) and the walk into range of the ability machine
	/// 8107C0 (its 1 / 110: no 10 s give-up): rules 4 with OPTPARSE unless CSE_RA3_ABILITY_RANGEBITS_OLD=1 (RA3EjectPassengersUpdate
	/// too)
	static Bool rangeBitsOn();
	/// CustomSageEngine (rules 4, F-13 = S-A5b; IDA R37-13, E1: 7EDA50, 7EEA40, 773E10 909-943) an ability whose unit may not use its
	/// power now (6FB480: SCRAMBLED without CAN_NOT_BE_SCRAMBLED, or NO_SPECIAL_ABILITY) is aborted at any stage: rules 4
	/// unless CSE_RA3_SCRAMBLE96_OLD=1
	static Bool scramble96On();
	/// CustomSageEngine (rules 4, E179 12-06, the command give-back package: M-13's rest) giveCommandBack's RECONSTITUTE give-back (773E10 ->
	/// 76D5D0) for obj, used by the family's modules that keep its command otherwise (RA3TimeBeltUpdate, RA3EjectPassengersUpdate): the
	/// repeated-command memory forgotten (GB-7), the stored command pending and given now when the gate lets it (S-A4)
	static void ra3GiveBackStored( Object *obj );
	/// CustomSageEngine (rules 4, MC-1 L2; busy34.c 76C3E0 / 785870, E1) SPECIAL_WEAPON_n (SpecialWeaponConditions) on as it starts
	/// unpacking, off as it ends (finish; the Sickle's leap: its ExtraCrushLevels' crusher level 11): rules 4 unless
	/// CSE_RA3_SPECIAL_WEAPON_MC_OLD=1
	static Bool specialWeaponMcOn();
	/// CustomSageEngine (rules 4, MC-1, R41A-17; pa30.c 7D8FA0, E1) what it becomes has UNPACKING for NewObjectUnpackTime (the original's
	/// timed model condition: RA3WeaponStatuses::setTimedCondition): rules 4 unless CSE_RA3_REPLACE_UNPACK201_OLD=1
	static Bool replaceUnpack201On();
	/// CustomSageEngine (Uprising RU1-14 / RU1-17): CSE_RAU_COMPAT_OLD / CSE_RAU_PROJ_REPLACE_OLD gate
	static Bool rauProjReplaceOn();
	/// CustomSageEngine (Uprising RU1-17, 0x0073BD40 / 0x0075CE30): sets/clears SPECIAL_POWER_SELECTED status + model condition and notes selection frame
	static void rauNotePowerSelected( Object *obj, const RA3SpecialPowerTemplate *sp, Bool selected );
	/// (rules 4, e19_exp) the last time it ended without doing it at a place (no room there, or it got no nearer): the place it
	/// was given and the frame (FALSE: never); read by the AI (RA3AIPlayer::updateExpansion; not saved)
	Bool lastFailedAt( Coord3D &pos, UnsignedInt &frame, Int *why = nullptr ) const
	{ pos = m_failPos; frame = m_failFrame; if (why) *why = m_failWhy; return m_failFrame != 0; }
	/// (Command & Conquer 3 1.9: 6411DE, 6354C6, 631D60) a glider lands as the original's. CSE_CC3_GLIDE_LAND_OLD=1: lower the nearer it is,
	/// as before (and with CSE_CC3_FLY_Z_OLD=1)
	static Bool cc3GlideLandOn();
	/// it is coming down to land (its MOVING_TO_DISMOUNT): the height it wants is the ground's (6267AE), it does not circle (66465C)
	static Bool cc3ComingDown( const Object *obj );
	/// (R5.13) on while held in place (the Sickle in its leap packs up meanwhile)
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return MAKE_DISABLED_MASK( DISABLED_HELD ); }

	/// (2026-10-30, test5) the angle of the order being given at a place (SpecialPowerModule::doSpecialPowerAtLocation sets
	/// it around initiateIntentToDoSpecialPower; INVALID_ANGLE otherwise): the way the building a nanocore becomes faces
	static Real s_orderAngle;

protected:
	/// (Command & Conquer 3) it has triggered: at that object (nullptr: none), at that place
	virtual void onTriggered( Object *target, const Coord3D &at ) { (void)target; (void)at; }
	/// (758550) its packing's last frame does not end yet
	virtual Bool packHeld() const { return FALSE; }
	/// (773E10) it is over, or called off
	virtual void onEnded() { }

	// AbilityOptions' numbers
	enum { CHECK_REQUIREMENTS = 0, SKIP_PACKING_WITH_NO_TARGET = 1, FLIP_AFTER_PACKING = 6, FLIP_AFTER_UNPACKING = 7, DO_CAPTURE_FX = 8, LOSE_STEALTH = 9, INSTANT = 15,
	       IGNORE_FACING = 19, USE_OBJECT_GEOMETRY = 20, RECONSTITUTE = 26, DO_NOT_DO_AI = 27, BUSY_DURING_UNPACK = 28, BUSY_DURING_PACK = 29,
	       FAIL_WITH_INVALID_APPROACH = 30, MINIMUM_UNPACK = 31 };
	enum { STAGE_NONE, STAGE_PACKING, STAGE_UNPACKING, STAGE_PACKED, STAGE_UNPACKED };	///< (+56)

	static Bool ra3MachineOn();
	/// what Uprising's program has besides (ra3ep1_1.0.game). CSE_RAU_ABILITY_MACHINE_OLD=1: 1.12's steps alone
	static Bool uprisingSteps();
	/// it shows that it unpacks, gets ready, packs up: all but Uprising's DISGUISERs
	Bool showsStages() const;
	/// the toggles, EjectPassengers, the time belt and the capture on this machine. CSE_RA3_ABILITY_KINDS_OLD=1: each its own way, as before
	static Bool kindsOn();
	virtual Bool ownMachine() const;
	virtual Bool countsAsAbility() const { return TRUE; }
	/// its unit takes no order now: the order is kept, and given to it later
	virtual Bool keepsForLater( AIUpdateInterface *ai, const RA3SpecialPowerTemplate *power, const Object *target, const Coord3D *at, UnsignedInt options );
	virtual Bool step();														///< a frame of it; FALSE: no more
	virtual void end( Bool over, Bool aborted );
	virtual Bool isHeldUp() const { return FALSE; }	///< its packing up waits
	virtual Bool inAbortRange() const { return TRUE; }
	Bool isAtWork() const;
	void endOthers();
	/// (787EC0) its unit into 96: at once with its order, or once the unit takes orders again
	void takeUnit( AIUpdateInterface *ai, Object *target );
	SageChildMachine *abilityMachine();
	RA3SpecialPowerModule *powerModule() const;
	Object *targetObject() const;
	void show( const char *condition, Bool on );
	void showNothing();
	void showPackingType( Bool on );
	void busyTill( UnsignedInt frame );
	void uncover();
	UnsignedInt varied( UnsignedInt frames ) const;
	static Bool isThrown( const Object *obj );
	/// a place moved by the weapon's scatter
	static void scatter( Coord3D &at, const WeaponTemplate *weapon );
	UnsignedInt replaceUnpackFrames() const;
	static Bool isPlacedAsBuilding( const ThingTemplate *tt );
	UpdateSleepTime updateOld();
	Bool initiateOld( const RA3SpecialPowerTemplate *power, const Object *targetObj, const Coord3D *targetPos, const Waypoint *way, UnsignedInt options );

	SageChildMachine *m_machine = nullptr;	///< (+64)
	Int m_stage = STAGE_NONE;
	UnsignedInt m_animLeft = 0;							///< (+48) frames of its unpacking or packing up
	UnsignedInt m_prepLeft = 0;							///< (+60)
	UnsignedInt m_triggers = 0;							///< (+44)
	Int m_timesLeft = 0;										///< (+112)
	Bool m_active = FALSE;									///< (+148)
	Bool m_goesBack = FALSE;								///< (+149) to m_targetPos when it is over
	Bool m_noTarget = FALSE;								///< (+157)
	Bool m_inUpdate = FALSE;								///< (+179; not saved: only within a call)
	Bool m_replacing = FALSE;								///< (+201) triggered: it goes to its place, turns and is replaced
	static Bool s_rootLeaves;								///< its unit's machine is leaving 96

	enum State { STATE_IDLE, STATE_APPROACH, STATE_UNPACK, STATE_PACK, STATE_FACE, STATE_ASSEMBLE,
	             STATE_LAND,	///< (multi-game 1.3.10b) coming down (SWITCH_LAND)
	             STATE_REPLACE_STAGE,	///< CustomSageEngine (rules 4, E147 RP11 (a)) a ReplaceSelf triggered: to its place, turned, replaced
	             STATE_NOROOM_PACK,	///< CustomSageEngine (rules 4, E256 12-14, REPLACE_NOROOM_PACK) a ReplaceSelf with no room: its PackTime, then the end
	             STATE_BEAM,	///< Uprising BeamSpecialAbilityUpdate active sweep stage
	             STATE_PREPARE };	///< (740440) unpacked, not ready yet: m_prepTime

	/// where it is aimed now (the target's position, the place, or its own); FALSE when the target is gone
	Bool aimPoint( Coord3D &out ) const;
	void finishOld();
	/// (R6.4) the building (or unit) it becomes may stand where it is
	Bool canReplaceHere( const ThingTemplate *becomes = nullptr ) const;	///< becomes: an entry of the list; nullptr: the first
	/// (R6.4; 7D8FA0) becomes it: every entry of the list is made, then it goes itself. Command & Conquer 3: the first
	void replaceSelf();
	void replaceSelfWith( const ThingTemplate *tt, Bool last );
	void replaceSelfWithOld( const ThingTemplate *tt, Bool last );
	/// (544E30, 544E40) a building there, turned so: turned to 45 + 90 n degrees, on the grid
	static void standingPlace( const ThingTemplate *what, Coord3D &at, Real &angle );
	static Real snappedAngle( Real angle );
	static Bool snapsAsOriginal();		///< not CSE_RA3_REPLACE_SNAP_OLD=1
	/// the way what it becomes faces: the order's angle, else its own (CSE_RA3_REPLACE_SNAP_OLD=1: a building's PlacementViewAngle)
	Real replaceAngle() const;
	/// (e19_exp) replaceAngle's rule for an angle asked (INVALID_ANGLE: none)
	Real replaceAngleFor( Real asked, const ThingTemplate *becomes = nullptr ) const;
	/// (e19_exp) the build assistant's code for what it becomes at `at`, turned so (canReplaceHere's options)
	Int replaceCode( const ThingTemplate *tt, Coord3D &at, Real standAngle ) const;
	/// where what it becomes stands: the order's place (CSE_RA3_REPLACE_SNAP_OLD=1: when it came with an angle), else `pos` as it is
	void replacePlace( Coord3D &pos ) const;
	/// (R6.4 (3)) the building it puts up may stand at the place
	Bool canAssembleThere() const;
	/// (R6.4 (3)) puts it up there (under construction); null when it cannot
	Object *assemble();
	/// (multi-game 1.3.17a) Teleport: there at once (a squad's members with it)
	void teleportTo( const Coord3D &aim );
	void giveCommandBackOld();

	Int m_state;
	ObjectID m_target;
	Coord3D m_targetPos;
	Bool m_atPos;               ///< aimed at m_targetPos (else at m_target, or at none)
	Bool m_moving;              ///< told to move into range
	UnsignedInt m_stateEnd;     ///< frame the unpacking or packing ends
	Bool m_heldForReplace;      ///< (R6.4) held while it packs to be replaced
	ObjectID m_assembled;       ///< (R6.4 (3)) the building it is putting up
	Bool m_offWork;             ///< (R8.7) a miner kept from its work while it does it (to go back to it after)
	Real m_bestDistance;        ///< (R8.7) at a place: the nearest it has got to it ...
	UnsignedInt m_bestFrame;    ///< ... when
	Real m_angle;               ///< (2026-10-30) the order's angle at the place (INVALID_ANGLE: none)
	UnsignedInt m_failFrame = 0;	///< (e19_exp) lastFailedAt (not saved; not the original's: only our own computer player's old way reads it)
	Int m_failWhy = 0;				///< 0 no room there, 1 it got no nearer
	Coord3D m_failPos = { 0.0f, 0.0f, 0.0f };
	Bool m_madeBusy = FALSE;    ///< (S3-3) it made the unit's AI busy for its stages (not saved: Red Alert 3 has no saves yet)
	/// (S3-3) the unit waits for it (the original's state 96): its AI busy, not looking for targets (the old way: idle)
	void waitForItOld();
	/// (S3-3) called off by a command (not packing first); FALSE: it may not be now
	Bool callOffOld();
	/// (rules 4, F-13) its unit may not use its power now (SpecialPowerTemplate::ra3ScrambleBlocks), not an aircraft (their 96
	/// row has no 7EDA50)
	Bool ra3PowerRefused() const;
	/// (Command & Conquer 3) its options have it ask, and its power may not have its target now
	Bool cc3TargetRefused() const;
	/// (rules 4, F-13; 773E10(0, 1)) aborted: whatever MUST_FINISH / BUSY_DURING_*, no give-back, not back to idle, its walk
	/// stopped; ParalyzeDurationWhenAborted's busy time now, or (inMachine: its unit's machine is leaving 96) later this frame
	/// in its own update. FALSE: one of our stages that go on (becoming a building, putting one up, coming down)
	Bool ra3AbortOld( Bool inMachine );
	UnsignedInt m_abortBusy = 0;	///< (rules 4, F-13) the busy time left by an abort inside its unit's machine (not saved)
	/// (the BUSY package) into STATE_PACK: its length
	void startPackOld( UnsignedInt now );
	void startUnpackBusyOld( UnsignedInt now );	///< (S-A1 v3, B4) BUSY_DURING_UNPACK as the unpack starts
	/// (the BUSY package, B4) the Options: AbilityOptions' (optParseOn), else the old keys'
	Bool optBit( Int bit ) const;
	Bool mustFinish() const;
	Bool busyDuringUnpack() const;
	Bool busyDuringPack() const;
	Bool reconstitute() const;
	/// (rules 4, SM-17) 73FB70: within range (StartAbilityRange, or its weapon's) of where it is aimed (Options bit 20 at a place)
	Bool ra3InStartRangeOld( const Coord3D &aim, Real range ) const;
	/// (rules 4, SM-17) 7FDC60(157): its target object has moved off its walk's goal
	Bool ra3TargetMovedOld( const Coord3D &aim ) const;
	/// (rules 4, SM-17) its walk into range given (again), to aim
	void ra3WalkOld( AIUpdateInterface *ai, Coord3D aim, UnsignedInt now );
	enum { CC3_LAND_WAITS, CC3_LAND_THERE, CC3_LAND_OVER };
	/// (6411DE, 6354C6, 623740) a glider's way to its landing place, an update of it
	Int cc3LandApproach( Coord3D aim, Real range, UnsignedInt now );
	/// (602553) from `at` it is in range of the place
	Bool cc3LandInRange( const Coord3D &at, const Coord3D &aim, Real range ) const;
	/// (631D60) its landing is done, or given up
	void cc3LandEnded( Bool aborted );
	UnsignedInt m_landWalks = 0;	///< (+84) how often it was sent to its landing place
	Bool m_landPathSeen = FALSE;	///< (+9C) the end of its path was looked at, this time
	Bool m_landSpotSet = FALSE;
	Coord3D m_landSpot = { 0.0f, 0.0f, 0.0f };	///< (+90) the end of its path, when that is not in range
	/// CustomSageEngine (rules 4, E208 12-08, ABILITY_APPROACH_SPOT; R47T3-2: 81F800, E1 + E2) the approach spot: the first of Red Alert 3's
	/// 20-unit cells on the line from it toward aim (300 long) whose place is in its start range, the line ended by the first cell
	/// it may not stand on (or off the map). FALSE: none (the walk goes to aim)
	Bool ra3ApproachSpot( const Coord3D &aim, Coord3D &spot ) const;
	/// (E208; 7F23F0 -> 7745E0 at a cell's place) ra3InStartRange from `at` (not from where it is)
	Bool ra3InStartRangeAtOld( const Coord3D &at, const Coord3D &aim, Real range ) const;
	Coord3D m_walkGoal = { 0.0f, 0.0f, 0.0f };	///< (rules 4, SM-17) where its walk goes (not saved: Red Alert 3 has no saves yet)
	/// CustomSageEngine (rules 4, E147 12-04, the RP11 package: claude_docs/rp11pkg_1204.md; R46T-1 / R46T-5: 7D9670, E2; t46c E3) the stage
	/// after a ReplaceSelf's trigger (STATE_REPLACE_STAGE), one step an update from the next: more than 1 (2D) from its place, with
	/// an AI and a locomotor, a straight step there at the locomotor's speed, its facing and z as they are (7D7BA0(obj, place,
	/// 99999, 777A40, 0)); then a quarter of the angle to the order's a frame while | |now| - |to| | >= 0.0001 (the absolute
	/// values: B-1); then the build assistant's check at the angle it has (5535F0) and it becomes the building, turned to the
	/// order's angle (7D8FA0), or fails as R6.4's. CSE_RA3_REPLACE_SLIDE_OLD=1: replaced as it triggers, as before
	UpdateSleepTime ra3ReplaceStageOld( UnsignedInt now );
	/// (RP11 (a)) the build assistant's code for what it becomes at its place (replacePlace), turned `angle`, is LBC_OK
	/// (canReplaceHere's options)
	Bool ra3StageCanPlace( Real angle ) const;
	/// CustomSageEngine (rules 4, E147 RP11 (b); R46T-2 / R46T-6: 70A300, E2; t22d-2 f131 E3) CLEAR_LOCATION's early clearing: once an
	/// order, from the first update after the order's frame, within ClearTriggerDistance (3D) of its place: the place cleared for
	/// what it becomes, turned as the unit faces now (B-2), the unit itself left out. CSE_RA3_REPLACE_EARLY_CLEAR_OLD=1: none
	void ra3EarlyClear( UnsignedInt now );
	/// (RP11 (c)-1) its StartAbilityRange as the approach measures it (its weapon's range, a little inside, when none)
	Real ra3StartRangeOld() const;
	Bool m_stageTurning = FALSE;	///< (RP11 (a)) its turn has started (7D9670's +0xC8)
	Real m_stageNow = 0.0f;		///< (RP11 (a)) the angle it has turned to (from its facing, folded)
	Real m_stageTo = 0.0f;			///< (RP11 (a)) the order's angle (folded), or its facing when none
	Real m_stageDelta = 0.0f;		///< (RP11 (a)) the folded difference (a step: over REPLACE_TURN_STEPS)
	Bool m_earlyCleared = FALSE;	///< (RP11 (b)) cleared early for this order (70A300's +0xCA)
	UnsignedInt m_orderFrame = 0;	///< (RP11 (b)) the frame of its order
	UnsignedInt m_beamStart = 0;	///< Uprising BeamSpecialAbilityUpdate trigger frame
	UnsignedInt m_beamNextFire = 0;	///< Uprising BeamSpecialAbilityUpdate next damage frame
	UnsignedInt m_powerSelectedFrame = 0;	///< Uprising RU1-17 (0x0073BD40): frame SPECIAL_POWER_SELECTED came on (0: none)
};
