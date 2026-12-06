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
// ---------------------------------------------------------------------------

#pragma once

#include "Common/ModelState.h"
#include "GameLogic/Module/UpdateModule.h"
#include "GameLogic/WeaponEffect.h"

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

	Bool scans() const { return (m_flags & (FIND_BEST_PARENT | SCAN_FOR_NEW_PARENT_WHEN_DETACHED)) != 0; }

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

	/// onto that parent (the Attach effect); FALSE when it cannot
	Bool attachTo(Object *parent);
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

	ObjectID m_parent;
	Bool m_lastHitMine;         ///< the parent's last damage was its own (as of the last frame)
	ObjectID m_goingTo;         ///< (R6.6 (3)) the parent it chose and goes to
	UnsignedInt m_nextScan;     ///< (R6.6 (3)) when it looks again
	Bool m_triggered;           ///< (multi-game 1.3.17c2) a booby trap someone would get past: it goes off
	Coord3D m_ra3LastOrder;     ///< (rules 4, M-36: 73B7F0's +0x38) where its last follow order sent it
	Bool m_ra3HasOrder;         ///< (rules 4, M-36) m_ra3LastOrder holds one (else its AI's goal is taken)
	UnsignedInt m_ra3ChoseFrame; ///< (rules 4, M-36: 7980F0's +0x48) the frame it chose its parent
};
