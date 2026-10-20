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
// ---------------------------------------------------------------------------

#pragma once

#include "Common/ModelState.h"
#include "GameLogic/Module/UpdateModule.h"

#include <vector>

class FXList;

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

	virtual UpdateSleepTime update() override;
	virtual void onDelete() override;

private:
	void setAttached(Object *parent, Bool on);
	void detach(Object *parent);
	Bool parentHasForbiddenStatus(const Object *parent) const;

	ObjectID m_parent;
	Bool m_lastHitMine;         ///< the parent's last damage was its own (as of the last frame)
};
