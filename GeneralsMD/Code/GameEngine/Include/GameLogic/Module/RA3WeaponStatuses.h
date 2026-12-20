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
// (R11.1 (2)) And the statuses the original engine sets by itself (no data sets them): where the engine does the same
// (setByEngine: NOT_IN_WORLD out of the world in a container, INSIDE_GARRISON in a garrison, IS_BEING_DRAGGED and
// GRAPPLE_UPDATE_ACTIVE on the Apocalypse tank's harpoon, HAS_SECONDARY_DAMAGE while cold is in it), or from the state
// the engine keeps (isOn: PARKED_AT_AIRFIELD an aircraft in its place at its airfield, IN_NANOHIVE inside a Nanoswarm
// Hive's dome, REALLYDAMAGED its body, INVISIBLE_DETECTED the engine's DETECTED, SURFACED_IMMOBILE an immobile thing at
// the water's surface; (multi-game 1.3.17c2) GARRISONED a building with someone in its garrison); and a status the engine has by the same name (AIRBORNE_TARGET, SOLD...) is on when the
// engine's is. GGC_RA3_ENGINESTATUS_OLD=1: none of these, as before.
//
//   Behavior = RA3WeaponStatuses ModuleTag_RA3WeaponStatuses
//     Statuses = GENERIC_TOGGLE_STATE WEAPON_UPGRADED_01
//     Initial = GENERIC_TOGGLE_STATE
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/Damage.h"	// OpenCNC (rules 4, E214 12-08, 9-2a ATTACH_ABSORB) the leeched hits
#include "GameLogic/WeaponEffect.h"	// (Route 1 R1-1 NOTIFY_FILTER_EXACT: WeaponObjectFilter m_ra3NotifyFilter)

#include <vector>

//-------------------------------------------------------------------------------------------------
class RA3WeaponStatusesModuleData : public UpdateModuleData
{
public:
	std::vector<AsciiString> m_statuses;
	std::vector<AsciiString> m_initial;
	std::vector<AsciiString> m_rules4Statuses;	///< (rules 4, E103 AP1-3) those of m_statuses whose flags turn only under rules 4
	// OpenCNC (rules 4, E145 12-04, the weapon package two: BHR-2) its ChargeWeaponUpdate's (none: 0 frames)
	Int m_ra3ChargeFrames = 0;	///< trunc(trunc(ChargeTime) x 15)
	Int m_ra3OverChargeFrames = 0;	///< trunc(trunc(OverChargeTime) x 15)
	Real m_ra3OverChargePercent = 0.0f;	///< OverChargePercent (0.4: 40 %)
	std::vector<AsciiString> m_ra3ChargeRequired;	///< ObjectStatusValidation RequiredStatus
	std::vector<AsciiString> m_ra3ChargeForbidden;	///< ObjectStatusValidation ForbiddenStatus
	// OpenCNC (rules 4, E148 12-05, the launch-point and garrison package C: AttackAssist; R44B-14 / R45B-9) its
	// NotifyWhenAttackingBehavior's (the initiator, 7C4400; radius 0: none) and AttackAssistResponseBehavior's (the responder,
	// 7C34D0 / 72AD40), kept here (no module of their own: the pool table stays 790)
	Real m_ra3NotifyRadius = 0.0f;	///< NotifyRadius
	Int m_ra3NotifyMax = 100;	///< MaxFriendsToNotify
	Int m_ra3NotifySlotType = 0;	///< WeaponSlotType (STAND-IN: WeaponSlotID not compared, ours a slot a type)
	Bool m_ra3NotifyMobile = FALSE;	///< HasMobileFriends
	Bool m_ra3NotifyIgnoreDisabled = FALSE;	///< IgnoreDisabledStatus
	std::vector<AsciiString> m_ra3NotifyFriends;	///< AcceptableFriends' IncludeThing (STAND-IN when GGC_RA3_NOTIFY_FILTER_EXACT_OLD=1)
	WeaponObjectFilter m_ra3NotifyFilter;	///< (Route 1 R1-1 NOTIFY_FILTER_EXACT: 0x71C650 full AcceptableFriends ObjectFilter)
	AsciiString m_ra3NotifyAssistModuleId;	///< AssistResponseModuleId
	Bool m_ra3Assist = FALSE;	///< an AttackAssistResponseBehavior
	std::vector<AsciiString> m_ra3AssistStatus;	///< its ObjectStatus (Red Alert 3's names)
	Int m_ra3AssistSlotType = -1;	///< its WeaponSlotType (-1: none given)
	// OpenCNC (rules 4, E150 12-05, the OCL package 2 6B: PPW-11; R45A-13) its InvalidTargetsDeathUpdate's data, kept by this module (no
	// module of its own: the pool table stays 790); read only under rules 4
	Bool m_ra3InvalidTargetsDeath = FALSE;	///< it has an InvalidTargetsDeathUpdate
	std::vector<AsciiString> m_ra3InvalidStatus;	///< its InvalidStatus
	// OpenCNC (rules 4, E154 12-06, the package 10D: BHR-11; R45A-13) its OCLMonitorUpdate's data, kept by this module (no module of
	// its own: the pool table stays 790); read only under rules 4 (GGC_RA3_OCLMONITOR_OLD)
	Bool m_ra3Monitor = FALSE;	///< it has an OCLMonitorUpdate
	UnsignedInt m_ra3MonitorOptions = 0;	///< its Options: 1 MASTER, 2 KILL_WHEN_RELEASED, 4 RELEASE_WHEN_MASTER_CHANGES_TARGET
	std::vector<AsciiString> m_ra3MonitorRequired;	///< its RequiredMasterObjectStatus
	// OpenCNC (rules 4, E187 12-07, the damage package: NBM-6 / R44C-10; 6E3490 / 72C4F0, E1) its HitReactionBehavior's data (the
	// peacekeeper's, the conscript's), kept by this module (no module of its own: the pool table stays 790); read only under rules 4
	// (GGC_RA3_HIT_REACTION_OLD). The XSD's defaults: 0 s, 0, false
	Bool m_ra3HitReact = FALSE;	///< it has a HitReactionBehavior
	Int m_ra3HitLightFrames = 0;	///< LightDamageHitReactionLifeTimer, trunc(seconds x 15) (72C4F0: no game speed)
	Int m_ra3HitMediumFrames = 0;	///< MediumDamageHitReactionLifeTimer
	Int m_ra3HitHeavyFrames = 0;	///< HeavyDamageHitReactionLifeTimer (the peacekeeper's and the conscript's 2 s: 30)
	Real m_ra3HitLight = 0.0f;	///< LightDamageHitReactionThreshold (against the hit's amount, DamageInfo +0x38)
	Real m_ra3HitMedium = 0.0f;	///< MediumDamageHitReactionThreshold
	Real m_ra3HitHeavy = 0.0f;	///< HeavyDamageHitReactionThreshold (all 0 in the data: every hit a heavy one)
	UnsignedInt m_ra3HitDeaths = 0xffffffffu;	///< RequiredDeathTypes as the engine's DeathTypeFlags (all: none given)
	std::vector<AsciiString> m_ra3HitRequired;	///< ObjectStatusValidation RequiredStatus (any one of them: the peacekeeper's GENERIC_TOGGLE_STATE)
	std::vector<AsciiString> m_ra3HitForbidden;	///< ObjectStatusValidation ForbiddenStatus (any one of them on: not)
	Bool m_ra3HitRotate = FALSE;	///< RotateToSourceWhenDamaged
	Bool m_ra3HitIgnoreIdle = FALSE;	///< RotateToSourceIgnoreIdleCheck
	Bool m_ra3HitGoIdle = FALSE;	///< GoIdleWhenDamaged
	// OpenCNC (rules 4, E201 12-07, 8b-2 AIM_WEAPON: MCB1-1; 7020E0, E1) its AimWeapon's data (the Javelin's, the Flak trooper's), kept by
	// this module (no module of its own: the pool table stays 790); read only under rules 4 (GGC_RA3_AIM_WEAPON_OLD). The XSD's defaults
	Bool m_ra3Aim = FALSE;	///< it has an AimWeapon (AimWeaponBehaviorModuleData)
	Real m_ra3AimLow = -0.4f;	///< AimLowThreshold (AIM_LOW: the engine has none, not used)
	Real m_ra3AimHigh = 0.4f;	///< AimHighThreshold
	Real m_ra3AimNear = 0.0f;	///< AimNearDistance (AIM_NEAR: the engine has none, not used)
	Real m_ra3AimFar = 0.0f;	///< AimFarDistance (AIM_FAR: the engine has none, not used)
	// OpenCNC (rules 4, Phase 1C EMOTION_TRACKER: 0x756AA0 / 0x73C500 / 0x4DB510 / 0x4DE410 / 0x4ED8E0, E1 + E2)
	// EmotionTrackerUpdate hosted here so GgcPoolTable stays 790 and m_sleepyUpdates is unperturbed in rules-3 replays.
	std::vector<AsciiString> m_ra3Emotions;	///< AddEmotion template names in authored order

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
	/// whether the status (Red Alert 3's name) is on: set, (R11.1 (2)) the engine's of the same name, or from the
	/// engine's state (the header)
	static Bool isOn(const Object *obj, const char *status);
	/// OpenCNC: whether the status is active for native weapon slot condition evaluation (respects Rules4Statuses gating)
	static Bool isOnForWeaponSlot(const Object *obj, const char *status);
	/// (R11.2 (4)) by Red Alert 3's index (statusIndex)
	static Bool isOn(const Object *obj, Int index);
	/// (R11.1 (2)) a status the original engine sets by itself, on or off (set), unless GGC_RA3_ENGINESTATUS_OLD=1
	static void setByEngine(Object *obj, const char *status, Bool on);
	/// (R11.1 (2)) whether the statuses the original engine sets are on (not GGC_RA3_ENGINESTATUS_OLD=1)
	static Bool engineStatuses();
	/// (11-02 audit) whether a Red Alert 3 status the data sets may also set the engine's status of that name (its
	/// bit): not those the engine keeps itself, nor IGNORING_STEALTH (a different meaning). GGC_RA3_MIRROR_OLD=1: all
	static Bool mirrorsToEngine(Int engineBit);
	/// Red Alert 3's index of a status name (Sage::ObjectStatusNames), -1 when unknown
	static Int statusIndex(const char *status);

	/// the status's index (its flag RA3_STATUS_<index + 1>), -1 when not listed
	Int slotOf(const char *status) const;

	virtual void onObjectCreated() override;
	virtual UpdateSleepTime update() override;
	/// (rules 4, MC-1) while a timed model condition runs, updated whatever disables the object (its end on time)
	virtual DisabledMaskType getDisabledTypesToProcess() const override;

	/// OpenCNC (rules 4, MC-1, R41A-17; the original's timed model conditions, 734FC0: one per number, set again the later end
	/// kept, cleared at its end by the timer, which wakes the object) a model condition on from now till the frame `until`
	/// (RA3SpecialAbilityUpdate::replaceSelf: UNPACKING for NewObjectUnpackTime); FALSE when the object has none of these
	/// modules (then nothing)
	static Bool setTimedCondition(Object *obj, Int condition, UnsignedInt until);
	/// OpenCNC (rules 4, E103 11-30, AP2-3; R42A-10: 7BDF60 / 742590, E1) a status (Red Alert 3's index) on from the frame from
	/// (at once when not ahead) till the frame until, then off whoever else has it on (the Reload's exit clears 15
	/// IS_RELOADING_WEAPON whatever other weapon still reloads); FALSE when the object has none of these modules, the index is
	/// not one of Red Alert 3's or until is not ahead (then nothing)
	static Bool setTimedStatus(Object *obj, Int index, UnsignedInt from, UnsignedInt until);
	/// OpenCNC (rules 4, result-A package 3 D; KO-3 / R41B-8: mc40.c 841E40, E1) a POWERED_POWERS_ONLY object's (the airfields')
	/// "its player low on power", as the low-power callback writes it (the original's object byte +0x300; its reader E0: kept
	/// only, not saved, not in the CRC)
	static void setRA3PowersOnlyLow(Object *obj, Bool low);
	static Bool isRA3PowersOnlyLow(const Object *obj);
	/// OpenCNC (rules 4, E145 12-04, the weapon package two: BHR-2; R45C-3: 73C140, E1 + E2) the object's ChargeWeaponUpdate, kept
	/// here: 177 CHARGING_WEAPON its charge 0 -> 1 over its ChargeFrames, then 178 OVERCHARGING_WEAPON 1 -> 1 + OverChargePercent
	/// over its OverChargeFrames; only while its validation holds (else looked at again in 15 frames). The weapon's PreFire and shot
	/// read it (Weapon::preFireWeapon / privateFireWeapon). GGC_RA3_CHARGE_WEAPON_OLD=1: none of it
	static Bool hasCharge(const Object *obj);
	static Real chargeOf(const Object *obj);
	/// 6F0ED0's reset: 177 / 178 off, the charge 0 from now, looked at the next frame
	static void chargeReset(Object *obj);
	/// OpenCNC (rules 4, E148 12-05, 4C: 7C34D0, the responder's start) at the initiator's call: alive, not assisting, idle or
	/// at the initiator already -> assisting it: its ObjectStatus on, its slot locked, an attack on the initiator from the AI
	/// (STAND-IN: a forced one, the initiator being an ally; the original's command 11); the initiator UNDERPOWERED -> 7C2E80:
	/// enabled, USER_POWERED_DOWN off, 200 IGNORING_POWER_DOWN on. FALSE: not taken (GGC_RA3_ATTACK_ASSIST_OLD=1: never)
	static Bool assistStart(Object *responder, Object *initiator);
	/// (4C: 72AD40, the responder's stop) assisting -> its ObjectStatus off, not assisting (200 left alone); FALSE: it was not
	static Bool assistStop(Object *responder);
	/// OpenCNC (rules 4, E202 12-07, 8b-3 ASSIST_EXACT: R47T-9, 71C650's off: 72AD40 on each friend in turn, assisting or not, E2 + E3)
	/// the friend's stop from the initiator's "off": assistStop's exact way, then its AI's target and its turrets' none (717480(friend,
	/// 0)); a target not its enemy not taken back by its attack (AIUpdateInterface::ra3NoteAssistDropped). TRUE: an assist module's
	static Bool assistOff(Object *responder);
	static Bool ra3AssistExactOn();	///< (E202) rules 4, ATTACK_ASSIST on, unless GGC_RA3_ASSIST_EXACT_OLD=1
	/// OpenCNC (rules 4, E150 12-05, the OCL package 2 6B; R45A-13: 784940 -> 770720 / 7AAD90, E1) a DestinationOCL's object with an
	/// InvalidTargetsDeathUpdate gets the ids its power's OCL made: looked at the next frame, then every 15; none of them there, alive
	/// and without its InvalidStatus -> it dies. GGC_RA3_PP_BEACONDEATH_OLD=1: nothing
	static void ra3BeaconTake(Object *beacon, const std::vector<ObjectID> &targets);
	static Bool ra3BeaconDeathOn();	///< rules 4 and GGC_RA3_PP_BEACONDEATH_OLD not 1
	/// OpenCNC (rules 4, E154 12-06, the package 10D: BHR-11; R45A-13: 784940 / 771310, E1) the owner's OCLMonitorUpdate takes an object its
	/// OCLSpecialPower's OCL made: watched when it watches none (its present target kept; looked at from the next frame), else the object
	/// is destroyed at once (FALSE: Natasha's next bomber while the first flies; the power's charge spent all the same). TRUE and nothing
	/// when the owner has no monitor or GGC_RA3_OCLMONITOR_OLD=1
	static Bool ra3MonitorTake(Object *owner, Object *made);
	/// OpenCNC (rules 4, E219 12-08 / 12-09, 10'-d MONITOR_SAME_FRAME: t26 part N f7787, E3: 7AB730 after the weapon's update) the master's
	/// IS_FIRING_WEAPON just taken off by its AI (AIUpdateInterface: ra3NoteFiring's end; the fire round: after its shots, 14 still off): its
	/// monitor looks now (771170: the bomber let go in that frame), not at this module's next update. GGC_RA3_MONITOR_SAME_FRAME_OLD=1 (or not rules 4, nothing watched): nothing
	static void ra3MonitorFiringOff(Object *master);
	static Bool ra3MonitorOn();	///< rules 4 and GGC_RA3_OCLMONITOR_OLD not 1
	/// OpenCNC (rules 4, E178 12-06, R44C-7: the body's protector list +0xD4, 765470 / 72F4D0, E1 + E2) the owners of the shields and black
	/// hole armors protecting it: one added (IN_SHIELD_SPHERE on), one removed (off when none is left); saved (version 10, not in the CRC)
	static void protectorAdd(Object *obj, ObjectID protector);
	static void protectorRemove(Object *obj, ObjectID protector);
	static const std::vector<ObjectID> *protectors(const Object *obj);
	/// OpenCNC (rules 4, E178 12-06, MCB1-5: 757060's slot target +60) the black hole armor's owner a weapon without a turret was turned on,
	/// and the frame (RA3MagneticEffectUpdate::ra3TurnedTo); saved (version 10, not in the CRC)
	static void turnedToSet(Object *obj, ObjectID armor, UnsignedInt frame);
	static ObjectID turnedTo(const Object *obj, UnsignedInt *frame);
	/// OpenCNC (rules 4, E187 12-07, the damage package: NBM-6 / R44C-10; 72C4F0, E1) its HitReactionBehavior's onDamage, called by
	/// ActiveBody::attemptDamage with the damage modules (its health went down: 7D2310's step 9): its ObjectStatusValidation (6EA2A0),
	/// RequiredDeathTypes, then only after its until (now > until): the hit's amount against Heavy / Medium / Light (the first it reaches;
	/// none: nothing), that level's frames (0: nothing): until = now + frames; GoIdleWhenDamaged: command 5 from the AI (54B0A0, through
	/// RA3Orders as an effect's); RotateToSourceWhenDamaged with a source, and IgnoreIdleCheck or idle (76C560: the dead count as idle):
	/// the AI's locomotor goal the angle to the source (6EFBF0: AI +0x224 = 3, +0x228 = atan2; nothing woken); this module woken at
	/// until (703F20: until back to 0). STAND-IN: the model conditions 274 HIT_REACTION / 275..277 HIT_LEVEL_n (703EC0) not set (the
	/// engine has none; the client's animation). GGC_RA3_HIT_REACTION_OLD=1 or not rules 4: nothing
	static void ra3HitReaction(Object *obj, const DamageInfo *damageInfo);
	static Bool ra3HitReactionOn();	///< (NBM-6) a Red Alert 3 game of rules 4, GGC_RA3_HIT_REACTION_OLD not 1
	/// (rules 4, E187 12-07, NBM-6; a test's look, expect <u> hituntil) its HitReactionBehavior's until (0: none going on, or ended and woken)
	static UnsignedInt ra3HitUntil(const Object *obj);
	/// (rules 4, E187 12-07, NBM-6; 7EEE50 -> 6FB400, E2: the native idle's enter leaves the locomotor goal alone) AIIdleState's first
	/// update asks before it clears the goal: a turn ra3HitReaction asked for (the conscript's GoIdleWhenDamaged, then its turn) and still
	/// the goal (an angle) is kept; asked once (the mark cleared)
	static Bool ra3HitKeepsTurn(Object *obj);
	/// (rules 4, E195 12-07, NBM-6) the same mark, not consumed: AIUpdateInterface::update's cleanup of a completed move (the stop of
	/// GoIdleWhenDamaged ended the move this frame) keeps such an angle goal (the original's 6EFBF0 only writes AI +0x224, E1)
	static Bool ra3HitTurnPending(const Object *obj);
	/// OpenCNC (rules 4, E214 12-08, 9-2a ATTACH_ABSORB: R48B-2 3; the body's leech list +0xE0, 765410 / 74DC80, E1 + E2) the attachments
	/// leeching its damage (RA3AttachUpdate::ra3Select / ra3Unregister): one added at the end (not twice), one removed; saved (version 13,
	/// not in the CRC)
	static void ra3LeecherAdd(Object *obj, ObjectID leecher);
	static void ra3LeecherRemove(Object *obj, ObjectID leecher);
	static const std::vector<ObjectID> *ra3Leechers(const Object *obj);
	/// OpenCNC (rules 4, E214 12-08, 9-2a ATTACH_ABSORB: 79EA10 / 78E360, E1) a leeched hit for it at the frame due: its update's first step
	/// then (Object::attemptDamage); saved (version 13, not in the CRC)
	static void ra3LeechQueue(Object *obj, const DamageInfoInput &in, UnsignedInt due);
	/// OpenCNC (rules 4, Phase 1C EMOTION_TRACKER: 0x756AA0 / 0x73C500 / 0x4DB510 / 0x4DE410 / 0x4ED8E0, E1 + E2)
	static Bool ra3TriggerEmotion(Object *obj, Int emotionType);
	static Bool ra3IsEmotionPreventingPlayerCommands(const Object *obj);
	static Int ra3ActiveEmotionIndex(const Object *obj);

private:
	enum { STATUS_WORDS = 8 };	///< 256 bits: Red Alert 3 has 223 statuses
	UnsignedInt m_on[STATUS_WORDS];
	std::vector<std::pair<Int, UnsignedInt> > m_timedConditions;	///< (rules 4, MC-1) setTimedCondition's: (model condition, its end)
	struct TimedStatus { Int index; UnsignedInt from; UnsignedInt until; Bool started; };
	std::vector<TimedStatus> m_timedStatuses;	///< (rules 4, E103 AP2-3) setTimedStatus's (saved, version 4; not in the CRC)
	Real m_ra3Charge = 0.0f;	///< (E145 12-04, BHR-2) the charge (saved, version 5)
	UnsignedInt m_ra3ChargeStart = 0;	///< (E145 12-04, BHR-2) its start frame (saved, version 5)
	UnsignedInt m_ra3ChargeDue = 0;	///< (E145 12-04, BHR-2) the frame the charge is looked at next (0: none; saved, version 5)
	UnsignedInt ra3ChargeStep();	///< (E145 12-04, BHR-2) 73C140's update: the frame it is due again (0: not)
	Bool m_ra3NotifyOn = FALSE;	///< (E148 12-05, 4C) the initiator's "on" (+0x41; saved, version 7)
	Int m_ra3NotifyCount = 0;	///< (4C) the friends told and assisting (saved, version 7)
	Bool m_ra3Assisting = FALSE;	///< (4C) the responder assisting (saved, version 7)
	ObjectID m_ra3AssistTarget = INVALID_ID;	///< (4C) whom (saved, version 7)
	Bool ra3Notifies() const;	///< (4C) an initiator, GGC_RA3_NOTIFY_ATTACK_OLD not set
	void ra3NotifyStep();	///< (4C) 7C4400
	void ra3NotifyFriends(Bool on);	///< (4C) 71C650
	/// (rules 4, E103) the first frame the module must run for its timed items: first, or a timed status's start / end before it
	UnsignedInt nextDue(UnsignedInt first) const;
	Bool m_powersOnlyLow = FALSE;	///< (rules 4, result-A package 3 D) setRA3PowersOnlyLow
	// OpenCNC (rules 4, E150 12-05, the OCL package 2 6B) (saved, version 6; not in the CRC)
	std::vector<ObjectID> m_ra3BeaconTargets;	///< the InvalidTargetsDeathUpdate's ids
	UnsignedInt m_ra3BeaconDue = 0;	///< the frame it looks next (0: none)
	UnsignedInt ra3BeaconStep();	///< 7AAD90: the frame it is due again (0: not)
	// OpenCNC (rules 4, E154 12-06, the package 10D: BHR-11) (saved, version 9; not in the CRC)
	std::vector<ObjectID> m_ra3Watched;	///< the OCLMonitorUpdate's watched ids
	ObjectID m_ra3WatchedTarget = INVALID_ID;	///< its master's target when it took them (771310: kept when it had none)
	UnsignedInt m_ra3MonitorDue = 0;	///< the frame it looks next (0: none)
	UnsignedInt ra3MonitorStep();	///< 7AB730 (the master's): the frame it is due again (0: not)
	std::vector<ObjectID> m_ra3Protectors;	///< (rules 4, E178 12-06, R44C-7) protectorAdd's, in order (saved, version 10; not in the CRC)
	ObjectID m_ra3TurnedTo = INVALID_ID;	///< (rules 4, E178 12-06, MCB1-5) turnedToSet's (saved, version 10; not in the CRC)
	UnsignedInt m_ra3TurnedFrame = 0;
	UnsignedInt m_ra3HitUntil = 0;	///< (rules 4, E187 12-07, NBM-6: HitReactionBehavior +0x2C) ra3HitReaction's until (saved, version 11; not in the CRC)
	Bool m_ra3HitKeepTurn = FALSE;	///< (rules 4, E187 12-07, NBM-6) ra3HitReaction turned it: kept through the idle's first update once (saved, version 11)
	UnsignedInt m_ra3AimDue = 0;	///< (rules 4, E201 12-07, 8b-2 AIM_WEAPON) the frame its AimWeapon looks next (0: none; saved, version 12)
	UnsignedInt ra3AimStep();	///< (E201) 7020E0: AIM_HIGH on / off by the AI's target; the frame it is due again
	static Bool ra3AimWeaponOn();	///< (E201) a Red Alert 3 game of rules 4, GGC_RA3_AIM_WEAPON_OLD not 1
	std::vector<ObjectID> m_ra3Leechers;	///< (rules 4, E214 12-08, 9-2a) ra3LeecherAdd's, in order (saved, version 13; not in the CRC)
	struct RA3LeechHit { UnsignedInt due; DamageInfoInput in; };
	std::vector<RA3LeechHit> m_ra3LeechHits;	///< (E214) ra3LeechQueue's, in order (saved, version 13; not in the CRC)
	UnsignedInt ra3LeechFirstDue() const;	///< (E214) the first of them (0: none)
	void ra3LeechDeliver(UnsignedInt now);	///< (E214) those due: to the object (Object::attemptDamage)
	Int m_ra3EmotionActiveIdx = -1;	///< (rules 4, Phase 1C EMOTION_TRACKER) active index in m_ra3Emotions (-1: none; saved, version 14)
	UnsignedInt m_ra3EmotionUntil = 0;	///< end frame of active emotion (0: none)
	Bool m_ra3EmotionPreventPlayerCmds = FALSE;	///< AI+1094 PREVENT_PLAYER_COMMANDS while active
	AsciiString m_ra3EmotionAddedMod;	///< active ATTRIBUTEMODIFIER_WHILE_EMOTION_ACTIVE modifier to remove on end
	std::vector<UnsignedInt> m_ra3EmotionCooldownUntil;	///< per-entry DurationInactive cooldown end frame
	void ra3EndEmotion();
};
