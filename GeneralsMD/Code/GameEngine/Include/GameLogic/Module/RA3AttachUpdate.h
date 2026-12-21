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
// RA3AttachUpdate.h -- OpenCNC (Red Alert 3, R5.9): Red Alert 3's AttachUpdate. A weapon's Attach effect (Red Alert 3's
// AttachNugget) puts the object that fired it onto its target, the parent: the terror drone into a vehicle, the burst
// drone onto one. While attached it stays where the parent is (STICK_TO_PARENT), the parent has ParentStatus
// (VEHICLE_ATTACHED BOOBY_TRAPPED), it has AttachedStatus and ATTACHED (Red Alert 3's statuses: RA3WeaponStatuses; its
// weapons depend on ATTACHED), its AttachedConditions; with UNATTACKABLE or ENCLOSED it cannot be targeted nor
// selected, nor collide (the engine's MASKED UNSELECTABLE NO_COLLISIONS), and with HIDDEN it is not drawn. One that
// fights (the terror drone) attacks its parent. It lets go when the parent dies of its doing (its last damage; Red
// Alert 3 tells by the death type, INTERNAL_DESTRUCTION, which the engine does not have) and dies with it otherwise
// (DIE_WHEN_PARENT_DIES_FROM_NOT_ME); it dies when the
// parent gets a ForbiddenParentStatus (UNDERGOING_REPAIR) unless it has one of IgnoreForbiddenParentStatus
// (DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS); it lets go when the parent is left empty (DETACH_WHEN_PARENT_UNMANNED), when it
// is told to move (MOVE_ORDER_FORCES_DETACH), when it is idle (DETACH_WHEN_IDLE). ONE_ATTACH_PER_PARENT: not onto a
// parent that already has a ParentStatus.
//
// (R6.6 (3)) One that finds its parents itself (FIND_BEST_PARENT, SCAN_FOR_NEW_PARENT_WHEN_DETACHED: the factories' repair
// drones): InitialAttachDelay after it is made, and every IdleScanDelay while it has none, it looks within Range of its
// master (RA3SlavedUpdate; else of itself) for the objects its Filter takes (UNCONTAINED_ONLY: not inside anything),
// damaged when it lets go of them healed (DETACH_WHEN_PARENT_HEALED), the ones with a ParentStatusToPrefer first, then
// the most damaged, then the nearest; it marks the one it chose (ParentStatus), goes to it and attaches once within
// CloseEnoughRange (USE_GEOMETRY: of its edge); attached, the parent also has ParentStatusAttached. It lets go when the
// parent is healed, or out of its master's Range (DETACH_WHEN_PARENT_OUT_OF_SLAVE_RANGE; with
// PARENT_MUST_BE_FULL_HEALTH_TO_DETACH not before the parent is healed), and looks again.
//
// (multi-game 1.3.17c2) A Command & Conquer 3 booby trap (the games' BoobyTrapUpdate, the Saboteur's: one that finds its
// parent where it is made): when its parent has one of FireConditionsOnParent (GARRISONED: someone in its garrison) it
// fires SpecialWeapon at the parent and is gone; one who would get into the parent (an engineer taking it) gives it
// PreventEnteringStatusOnParent first and stays out (BOOBY_TRAP_EXPLODE, which sets it off). Not for its player's allies
// (the one getting in, or whose the parent is then: a garrison's) unless AllowTriggerOnAllies.
//
//   Behavior = RA3AttachUpdate ModuleTag_RA3Attach
//     ParentStatus = VEHICLE_ATTACHED BOOBY_TRAPPED
//     AttachedStatus = IGNORE_AI_COMMAND ENCLOSED NON_AUTOACQUIRABLE UNATTACKABLE
//     AttachedConditions = HIDDEN
//     ForbiddenParentStatus = UNDERGOING_REPAIR
//     IgnoreForbiddenParentStatus = UNDER_IRON_CURTAIN
//     Flags = ONE_ATTACH_PER_PARENT STICK_TO_PARENT DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS DIE_WHEN_PARENT_DIES_FROM_NOT_ME
//     AttachFX = ...
//     DetachFX = FX_JAP_BurstDrone_Detach
//   End
//
//   Behavior = RA3AttachUpdate ModuleTag_RA3Attach
//     ParentStatus = TARGETED_FOR_REPAIR
//     ParentStatusAttached = UNDERGOING_REPAIR
//     ParentStatusToPrefer = BOOBY_TRAPPED
//     Filter = ANY ALLIES +VEHICLE +AIRCRAFT +HUGE_VEHICLE
//     Range = 200
//     CloseEnoughRange = 20
//     InitialAttachDelay = 250
//     IdleScanDelay = 350
//     Flags = STICK_TO_PARENT FIND_BEST_PARENT SCAN_FOR_NEW_PARENT_WHEN_DETACHED UNCONTAINED_ONLY ONE_ATTACH_PER_PARENT ...
//   End
//
//   Behavior = RA3AttachUpdate ModuleTag_RA3Attach
//     ParentStatus = BOOBY_TRAPPED
//     Filter = NONE +NEUTRAL_TECH
//     Range = 10
//     Flags = STICK_TO_PARENT USE_GEOMETRY FIND_BEST_PARENT DIE_WHEN_PARENT_DIES_FROM_NOT_ME
//     SpecialWeapon = CC3_NODSaboteurBoobyTrapAtTechBuildingWeapon
//     FireConditionsOnParent = BOOBY_TRAP_EXPLODE
//     PreventEnteringStatusOnParent = BOOBY_TRAP_EXPLODE
//     AllowTriggerOnAllies = Yes
//   End
//
// OpenCNC (rules 4, E214 12-08, the 12-07 order's 9-2a: R48B-2 att48, E1 + E2) Red Alert 3's other flags, by the XSD's bits (RA3Flags, the
// importer's): LEECH_DAMAGE_FROM_PARENT (16) / ABSORB_ALL_DAMAGE (22) -- the parent's leech list, its hits copied to the attachment two
// frames later or taken by it whole (GGC_RA3_ATTACH_ABSORB_OLD); DIE_WHEN_DETACH_ALWAYS (13), DIE_WHEN_DETACH_FROM_PARENT_HEAL (14),
// ParentDeathTypeToListenFor (15), ForbiddenParentStatusDieDeathType (23), NoDieIfStatusActive, TELEPORT_AND_ALIGN_WITH_PARENT (18),
// ADD_BOUNCE_TO_PARENT (20), TRANSFER_ON_REPLACE_SELF (21), DEFECT_WHEN_PARENT_DEFECTS (24), ParentStatusToCopy (GGC_RA3_ATTACH_FLAGS2_OLD).
//
//   Behavior = RA3AttachUpdate ModuleTag_RA3Attach
//     ...
//     RA3Flags = 21602352
//     RA3NotLeechDamage = NONE +CRUSH +UNRESISTABLE
//     RA3NotLeechDeath = NONE +DETONATED
//   End
//
// OpenCNC (rules 4, E215 12-08, the 12-07 order's 9-2b ASSIGN_SLAVES: R48B-1 asl48, E1) RA3AssignSlavesPower (below): the factories' Repair
// Vehicle button tells each of their repair drones to take the vehicle clicked (ra3Assign), GGC_RA3_ASSIGN_SLAVES_OLD.
//
//   Behavior = RA3AssignSlavesPower ModuleTag_RA3AssignSlaves
//     SpecialPowerTemplate = RA3_SpecialPower_TargetedRepairVehicle
//     StartsReady = Yes
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/ModelState.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"
#include "GameLogic/Module/SpecialPowerModule.h"	// OpenCNC (rules 4, E215 12-08, 9-2b ASSIGN_SLAVES) RA3AssignSlavesPower
#include "GameLogic/Damage.h"	// OpenCNC (rules 4, E214 12-08, 9-2a) the leech's damage / death masks

#include <vector>

class FXList;
class WeaponTemplate;

//-------------------------------------------------------------------------------------------------
class RA3AttachUpdateModuleData : public UpdateModuleData
{
public:
	enum Flag
	{
		ONE_ATTACH_PER_PARENT = 1 << 0,
		STICK_TO_PARENT = 1 << 1,
		DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS = 1 << 2,
		DIE_WHEN_PARENT_DIES_FROM_NOT_ME = 1 << 3,
		DETACH_WHEN_PARENT_UNMANNED = 1 << 4,
		MOVE_ORDER_FORCES_DETACH = 1 << 5,
		DETACH_WHEN_IDLE = 1 << 6,
		// (R6.6 (3)) finding its parents itself
		DETACH_WHEN_PARENT_HEALED = 1 << 7,
		PARENT_MUST_BE_FULL_HEALTH_TO_DETACH = 1 << 8,
		DETACH_WHEN_PARENT_OUT_OF_SLAVE_RANGE = 1 << 9,
		FIND_BEST_PARENT = 1 << 10,
		SCAN_FOR_NEW_PARENT_WHEN_DETACHED = 1 << 11,
		UNCONTAINED_ONLY = 1 << 12,
		USE_GEOMETRY = 1 << 13,
		// (rules 4, M-36) TELEPORT: put on its parent (all of Red Alert 3's but the repair drones); a STICK_TO_PARENT one
		// without it flies after its parent (GGC_RA3_ATTACH_MOVEGATE_OLD)
		TELEPORT = 1 << 14,
	};

	std::vector<AsciiString> m_parentStatus;
	std::vector<AsciiString> m_attachedStatus;
	ModelConditionFlags m_attachedConditions;
	Bool m_hidden = FALSE;              ///< (AttachedConditions HIDDEN)
	std::vector<AsciiString> m_forbiddenParentStatus;
	std::vector<AsciiString> m_ignoreForbiddenParentStatus;
	UnsignedInt m_flags = STICK_TO_PARENT;
	const FXList *m_attachFX = nullptr;
	const FXList *m_detachFX = nullptr;
	// (R6.6 (3)) finding its parents itself
	std::vector<AsciiString> m_parentStatusAttached;
	std::vector<AsciiString> m_parentStatusToPrefer;
	WeaponObjectFilter m_filter;
	Real m_range = 0.0f;
	Real m_closeEnoughRange = 1000.0f;
	UnsignedInt m_initialAttachDelay = 0;   ///< frames
	UnsignedInt m_idleScanDelay = 10;       ///< frames
	UnsignedInt m_ra3IdleScanFrames = 10;   ///< (rules 4, M-36) IdleScanDelay's frames cut down (7A9D30), not rounded up
	/// (R6.7) MoneyGainAttachUpdate (ON_DETACH_PARENT_DEAD: the Production Kickbacks): when the parent dies, its player gets
	/// this part of what the parent cost (0: none)
	Real m_moneyOnParentDeath = 0.0f;
	/// OpenCNC (rules 4, E154 12-05, the package 10 B1: AM-13 / R43B-19; 7227A0, E1) RA3LeechModifier: its ModifierToLeechFromParent
	/// (the point defence drone's: the two target painters' modifiers)
	std::vector<AsciiString> m_ra3LeechModifiers;
	/// (R11.1 (2)) its MoneyGainObjectStatusValidation: no money for a parent with one of MoneyForbiddenStatus (NO_REFUND:
	/// a captured building), or without one of MoneyRequiredStatus when that is set
	std::vector<AsciiString> m_moneyRequiredStatus;
	std::vector<AsciiString> m_moneyForbiddenStatus;
	/// (multi-game 1.3.17c2) a booby trap: what it fires, the parent's statuses that set it off, the one it gives the parent
	/// when someone would get in, whether its player's allies set it off too
	const WeaponTemplate *m_specialWeapon = nullptr;
	std::vector<AsciiString> m_fireConditionsOnParent;
	std::vector<AsciiString> m_preventEnteringStatusOnParent;
	Bool m_allowTriggerOnAllies = FALSE;
	/// OpenCNC (rules 4, E214 12-08, the 12-07 order's 9-2a: R48B-2 att48 1, E2) Red Alert 3's Flags by the XSD's bits (data +264; RA3Flags, the
	/// importer's: read only by GGC_RA3_ATTACH_ABSORB_OLD's / GGC_RA3_ATTACH_FLAGS2_OLD's new ways)
	enum RA3Bit
	{
		RA3_SAME_PLAYER_ONLY = 2,
		RA3_DIE_WHEN_DETACH_ALWAYS = 13,
		RA3_DIE_WHEN_DETACH_FROM_PARENT_HEAL = 14,
		RA3_DIE_WHEN_PARENT_DIES_FROM_NOT_ME = 15,
		RA3_LEECH_DAMAGE_FROM_PARENT = 16,
		RA3_TELEPORT_AND_ALIGN_WITH_PARENT = 18,
		RA3_ADD_BOUNCE_TO_PARENT = 20,
		RA3_TRANSFER_ON_REPLACE_SELF = 21,
		RA3_ABSORB_ALL_DAMAGE = 22,
		RA3_DIE_WHEN_PARENT_HAS_FORBIDDEN_STATUS = 23,
		RA3_DEFECT_WHEN_PARENT_DEFECTS = 24,
	};
	UnsignedInt m_ra3Flags = 0;           ///< (E214) RA3Flags
	Bool m_ra3HasFlags = FALSE;           ///< (E214) RA3Flags given (Red Alert 3 / Uprising, a switch of 9-2a unset at the import)
	DamageTypeFlags m_ra3NotLeechDamage;  ///< (E214, ABSORB: data +312) DamageTypesToNotLeech
	DeathTypeFlags m_ra3NotLeechDeath = 0;    ///< (E214, ABSORB: data +316) DeathTypesToNotLeech
	std::vector<AsciiString> m_ra3ParentStatusToCopy;   ///< (E214, FLAGS2: data +208) ParentStatusToCopy
	Int m_ra3ParentDeath = -1;            ///< (E214, FLAGS2: data +268) ParentDeathTypeToListenFor (-1: ALL, or none of the engine's)
	Int m_ra3ForbiddenDeath = 0;          ///< (E214, FLAGS2: data +320) ForbiddenParentStatusDieDeathType (DEATH_NORMAL)
	std::vector<AsciiString> m_ra3NoDieIfStatus;    ///< (E214, FLAGS2: data +272) NoDieIfStatusActive
	UnsignedInt m_ra3BounceFrames = 4;    ///< (E214, FLAGS2: data +308) trunc(BounceTimeout x 15) (the XSD's 0.33 s: 4)
	Real m_ra3BounceAmount = 0.2f;        ///< (E214, FLAGS2: data +304) BounceAmount (the drawable's; not drawn)
	AsciiString m_ra3SourceId;            ///< Original <AttachUpdate id="..."> tag or hash for AttachNugget.AttachModuleId
	AsciiString m_ra3ParentOwnerAttachEva;
	AsciiString m_ra3ParentAllyAttachEva;
	AsciiString m_ra3ParentEnemyAttachEva;
	AsciiString m_ra3ParentOwnerDiedEva;
	AsciiString m_ra3ParentAllyDiedEva;
	AsciiString m_ra3ParentEnemyDiedEva;

	Bool scans() const { return (m_flags & (FIND_BEST_PARENT | SCAN_FOR_NEW_PARENT_WHEN_DETACHED)) != 0; }
	Bool ra3Bit(Int bit) const { return ((m_ra3Flags >> bit) & 1u) != 0; }	///< (E214) one of RA3Flags' bits

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3AttachUpdate : public UpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AttachUpdate, "RA3AttachUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3AttachUpdate, RA3AttachUpdateModuleData )

public:
	RA3AttachUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's attach module, if it has one
	static RA3AttachUpdate *of(const Object *obj);
	static RA3AttachUpdate *ofId(const Object *obj, const AsciiString &sourceId);

	/// onto that parent (the Attach effect); FALSE when it cannot
	Bool attachTo(Object *parent);
	/// Uprising SlavesAttackNugget: detach from current parent when retargeted
	void forceDetach() { if (m_parent != INVALID_ID) detach(TheGameLogic->findObjectByID(m_parent)); }
	ObjectID getParentID() const { return m_parent; }
	/// (R6.6 (3)) on its way to a parent it chose
	Bool isGoingTo() const { return m_goingTo != INVALID_ID; }
	/// OpenCNC (rules 4, M-36 / V-03; IDA round 39 B R39B-19 / R39B-34, E1 + E3) the original's status 102 (7980F0 / 7A9BE0):
	/// a parent chosen (going to it) or attached
	Bool ra3HasParent() const { return m_parent != INVALID_ID || m_goingTo != INVALID_ID; }
	/// (rules 4, M-36; 73B730) attached, within CloseEnoughRange of its parent (their bounding spheres in 3D)
	Bool ra3CloseToParent() const;
	/// (multi-game 1.3.17c2) whether a booby trap on that container keeps the rider out (it goes off: the trap's status on
	/// the container); FALSE at once for a container without BOOBY_TRAPPED
	static Bool trapKeepsOut(Object *container, const Object *rider);
	/// OpenCNC (rules 4, E214 12-08, 9-2a ATTACH_ABSORB: R48B-2 4; 7D2310's first step, E1) Object::attemptDamage's first: the victim's leech
	/// list (RA3WeaponStatuses::ra3Leechers) in order; TRUE: an absorber took the hit (the victim takes nothing). FALSE at once without a list
	/// or with GGC_RA3_ATTACH_ABSORB_OLD=1
	static Bool ra3LeechDamage(Object *victim, DamageInfo *damageInfo);
	/// OpenCNC (Empire Playtest-2 E1, IDA 0x005389D0 -> 0x00538890 Object_scanFlag400000): first living attached child with
	/// RA3_ABSORB_ALL_DAMAGE (bit 22, 0x400000, e.g. JapanPointDefenseDrone), returning health / maxHealth (> 0) for the second health bar.
	static Bool activeAbsorbDroneRatioOf(const Object *obj, Real &outRatio);
	static Bool ra3AbsorbOn();	///< (E214) a Red Alert 3 game of rules 4, GGC_RA3_ATTACH_ABSORB_OLD not 1
	/// OpenCNC (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2: R48B-2 8; 7D8FA0, E1) replaceSelf: the replaced one's attachments with
	/// TRANSFER_ON_REPLACE_SELF told to take the new one (ra3Assign; STAND-IN: found in the object list's order, ours has no parent's list)
	static void ra3TransferOnReplace(Object *oldObj, Object *newObj);
	/// OpenCNC (Phase 1B-3, GGC_RA3_ATTACH_PARITY_1B3_OLD: 7AEDB0 -> 7B7CA0, E1 + E2) synchronous defection of attached/chosen DEFECT_WHEN_PARENT_DEFECTS children
	static void ra3OnParentTeamChanged(Object *parent, Team *newTeam);
	/// OpenCNC (Route 1 Batch R1-3, GGC_RA3_ATTACH_DIE_SYNC_OLD: 79ECB0 -> 73BBC0 -> 7A9BE0(0), E1 + E2) synchronous parent-death detach/kill
	static Bool ra3AttachDieSyncOn();
	static void ra3OnParentDied(Object *parent, const DamageInfo *damageInfo);
	/// OpenCNC (rules 4, E214 12-08, 9-2a: R48B-1 2; 73B5E0, E1) told to take that parent: kept (+0x30), the parent's ParentStatus on at once;
	/// taken at its next update (ra3PickAssigned). STAND-IN: one without a parent is not run at once, woken
	void ra3Assign(Object *target);
	/// OpenCNC (rules 4, E215 12-08, 9-2b ASSIGN_SLAVES: R48B-1 2; 73B5E0, E1) ra3Assign, and one without a chosen parent (+0x2C) takes it at
	/// once: 73B5E0 runs its update then, whose first step (7980F0 -> 797AF0's assigned way) is ra3PickAssigned, run here alone; its update
	/// not run again this frame (setWakeTick(next frame): m_ra3PickedAtOnce). STAND-IN: the rest of that update (the follow's first
	/// order) at its next frame's update
	void ra3AssignAtOnce(Object *target);
	Bool ra3Flags2On() const;	///< (E214) RA3Flags given, a Red Alert 3 game of rules 4, GGC_RA3_ATTACH_FLAGS2_OLD not 1

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	void setAttached(Object *parent, Bool on);
	void detach(Object *parent);
	Bool parentHasForbiddenStatus(const Object *parent) const;
	// (R6.6 (3)) finding its parents itself
	const Object *scanCenter() const;
	Bool wanted(const Object *target, const Object *center, Bool mine, Bool ra3 = FALSE) const;
	void claim(Object *target, Bool on);
	UpdateSleepTime scan();
	UpdateSleepTime afterDetach();
	// (rules 4, M-36) the original's scan and approach (GGC_RA3_ATTACH_SCAN_OLD), its follow (GGC_RA3_ATTACH_MOVEGATE_OLD)
	Bool ra3ScanOn() const;
	Bool ra3GateOn() const;
	UpdateSleepTime ra3Scan();
	UpdateSleepTime ra3LetGo(Object *target);
	Bool ra3OutOfSlaveRange(const Object *target) const;
	Bool ra3HealedDetach(const Object *target) const;
	void ra3Follow(Object *target);
	void ra3HeightBack();
	// (rules 4, E154 12-05, the package 10 B1: AM-13; 7227A0) its parent's leeched modifiers (GGC_RA3_ATTACH_LEECHMOD_OLD)
	void ra3Leech(Object *parent);
	// (multi-game 1.3.17c2) a booby trap
	Bool allows(const Object *who) const;
	Bool setOffBy(const Object *parent) const;
	void goOff(Object *parent);
	// OpenCNC (rules 4, E214 12-08, 9-2a: R48B-2) the choice's part (7980F0), the leech list's out (76F780), the death at a detach (73BC40),
	// the follow's part (73B7F0 / 6F0860), the assigned parent (797AF0), the defect (7B7CA0)
	void ra3Select(Object *target);
	void ra3Unregister(Object *parent);
	UpdateSleepTime ra3AfterDetach(Int reason, Bool listened = FALSE);
	UpdateSleepTime ra3ParentGone(Object *parent);
	UpdateSleepTime ra3DieLaterStep();
	Bool ra3NoDie() const;
	void ra3BounceStep(Object *parent);
	void ra3CopyStatus(Object *parent);
	void ra3Stick(Object *parent);
	void ra3EachUpdate(Object *parent);
	void ra3PickAssigned();

	ObjectID m_parent;
	Bool m_lastHitMine;         ///< the parent's last damage was its own (as of the last frame)
	ObjectID m_goingTo;         ///< (R6.6 (3)) the parent it chose and goes to
	UnsignedInt m_nextScan;     ///< (R6.6 (3)) when it looks again
	Bool m_triggered;           ///< (multi-game 1.3.17c2) a booby trap someone would get past: it goes off
	Coord3D m_ra3LastOrder;     ///< (rules 4, M-36: 73B7F0's +0x38) where its last follow order sent it
	Bool m_ra3HasOrder;         ///< (rules 4, M-36) m_ra3LastOrder holds one (else its AI's goal is taken)
	UnsignedInt m_ra3ChoseFrame; ///< (rules 4, M-36: 7980F0's +0x48) the frame it chose its parent
	// OpenCNC (rules 4, E214 12-08, 9-2a ATTACH_FLAGS2) (saved, version 5)
	ObjectID m_ra3Assigned = INVALID_ID;  ///< (73B5E0's +0x30) the parent it was told to take (ra3Assign)
	UnsignedInt m_ra3BounceTimer = 0;     ///< (6F0860's +0x44) the bounce's frames left
	UnsignedInt m_ra3BounceFrame = 0;     ///< the frame + 1 of its last bounce step (one a frame)
	Bool m_ra3DieLater = FALSE;           ///< (73BC40's +0x4D) a death NoDieIfStatusActive holds off
	UnsignedInt m_ra3ParentTeam = 0;      ///< (7B7CA0) its parent's team id as last seen (0: none yet)
	Bool m_ra3ParentAirborne = FALSE;     ///< (Phase 1B-3: 7A9D30's +0x4E) parent had AIRBORNE_TARGET on last attached update
	UnsignedInt m_ra3PickedAtOnce = 0;	///< OpenCNC (rules 4, E215 12-08, 9-2b) the frame + 1 of ra3AssignAtOnce's pick (its update off that frame); not saved (a frame's)
};

//-------------------------------------------------------------------------------------------------
/** OpenCNC (rules 4, E215 12-08, the 12-07 order's 9-2b ASSIGN_SLAVES: R48B-1 asl48 1 / 5; the module C3B298, its doSpecialPowerAtObject
	7C6920, E1) Red Alert 3's AssignSlavesTargetObjectSpecialPower: the factories' Repair Vehicle button (SpecialPower_TargetedRepairVehicle).
	At a vehicle: the power as any (its recharge; the original goes on whether it went off or not), then each living slave of its
	object's first SpawnBehavior (in its list's order) with an RA3AttachUpdate is told to take that one (RA3AttachUpdate::ra3Assign, 73B5E0:
	its ParentStatus on it at once; one without a chosen parent takes it at once, ra3AssignAtOnce, else at its next update by 797AF0's
	assigned way, and that update no look of its own). The
	original's bugs, copied (R48B-1a): one turned down (whole, out of range) leaves TARGETED_FOR_REPAIR on it (B-ASL-1); one its Filter
	turns down (an enemy's) is kept and the slave looks for no other while it is there (B-ASL-2); one attached to A told to take B keeps
	A's statuses and B gets no ParentStatusAttached (B-ASL-3). Imported only with GGC_RA3_ASSIGN_SLAVES_OLD unset; not rules 4: nothing at
	all (the HEAD's: no module) */
//-------------------------------------------------------------------------------------------------
class RA3AssignSlavesPower : public SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3AssignSlavesPower, "RA3AssignSlavesPower" )
	MAKE_STANDARD_MODULE_MACRO( RA3AssignSlavesPower )

public:
	RA3AssignSlavesPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// a Red Alert 3 game of rules 4 and GGC_RA3_ASSIGN_SLAVES_OLD not 1
	static Bool ra3On();

	virtual void doSpecialPowerAtObject( Object *obj, UnsignedInt commandOptions ) override;
};
