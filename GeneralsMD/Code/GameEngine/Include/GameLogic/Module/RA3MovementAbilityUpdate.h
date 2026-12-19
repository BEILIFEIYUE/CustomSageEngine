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
// RA3MovementAbilityUpdate.h -- OpenCNC (Red Alert 3, R5.9): Red Alert 3's MovementSpecialPower, imported as the
// engine's SpecialAbility (UpdateModuleStartsAttack; its SelfAttributeModifier when it triggers: SpecialPowerModule)
// and this. When the power is used it triggers at once (its reload starts); for Duration the object has its
// Conditions, its statuses (Status: Red Alert 3's names, RA3WeaponStatuses, and the engine's of that name) and its
// locomotor set (LocomotorSet: the King Oni's charge, the Shogun battleship's ram: SET_NORMAL_UPGRADED). A Targeted one
// goes to its target meanwhile (a unit: where it is) and is done when it stops there. Then it stays busy (the power in
// use) for BusyDurationOnExit. The Japanese engineer's sprint is not targeted: only its speed (the modifier).
//
//   Behavior = RA3MovementAbilityUpdate ModuleTag_RA3Movement1
//     SpecialPowerTemplate = RA3_SpecialPower_TriggerRushAttack
//     Targeted = Yes
//     Duration = 4000
//     BusyDurationOnExit = 0
//     Conditions = USER_6
//     Status = SPECIALABILITY_ACTIVE NO_SQUISHCOLLIDE_DELAY
//     LocomotorSet = SET_NORMAL_UPGRADED
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "Common/ModelState.h"
#include "GameLogic/Module/SpecialPowerUpdateModule.h"

#include <vector>

class SpecialPowerTemplate;

//-------------------------------------------------------------------------------------------------
class RA3MovementAbilityUpdateModuleData : public UpdateModuleData
{
public:
	const SpecialPowerTemplate *m_specialPowerTemplate = nullptr;
	Bool m_targeted = FALSE;
	UnsignedInt m_duration = 0;         ///< frames
	UnsignedInt m_busyOnExit = 0;
	ModelConditionFlags m_conditions;
	std::vector<AsciiString> m_statuses;
	Int m_locomotorSet = -1;            ///< LocomotorSetType, -1 none
	/// OpenCNC (rules 4, E269 12-16, the fifth cycle's no. 5: RAM_BOUNCE; R52A-9, the module data's +0x1DC / +0x1E0 / +0x1E4 with the XSD's
	/// defaults, E2) CollisionBounceHeight / CollisionBounceDistance / CollisionBounceSpeedScalar: the back-off at the ram's 4th contact
	/// (the King Oni writes none: 20 / 50 / 0.5; the Shogun battleship's: 0 / 25). Read under rules 4 only
	Real m_ra3BounceHeight = 20.0f;
	Real m_ra3BounceDistance = 50.0f;
	Real m_ra3BounceSpeedScalar = 0.5f;

	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class RA3MovementAbilityUpdate : public SpecialPowerUpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( RA3MovementAbilityUpdate, "RA3MovementAbilityUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( RA3MovementAbilityUpdate, RA3MovementAbilityUpdateModuleData )

public:
	RA3MovementAbilityUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	virtual SpecialPowerUpdateInterface *getSpecialPowerUpdateInterface() override { return this; }

	// SpecialPowerUpdateInterface
	virtual Bool initiateIntentToDoSpecialPower( const SpecialPowerTemplate *specialPowerTemplate, const Object *targetObj,
		const Coord3D *targetPos, const Waypoint *way, UnsignedInt commandOptions ) override;
	virtual Bool isSpecialAbility() const override { return TRUE; }
	virtual Bool isSpecialPower() const override { return TRUE; }
	virtual Bool isActive() const override { return m_state != STATE_IDLE; }
	virtual CommandOption getCommandOption() const override { return (CommandOption)0; }
	virtual Bool doesSpecialPowerHaveOverridableDestinationActive() const override { return FALSE; }
	virtual Bool doesSpecialPowerHaveOverridableDestination() const override { return FALSE; }
	virtual void setSpecialPowerOverridableDestination( const Coord3D * ) override {}
	virtual Bool isPowerCurrentlyInUse( const CommandButton * = nullptr ) const override { return m_state != STATE_IDLE; }
	virtual Bool ra3IsForPower( const SpecialPowerTemplate *sp ) const override { return sp != nullptr && getRA3MovementAbilityUpdateModuleData()->m_specialPowerTemplate == sp; }

	virtual UpdateSleepTime update() override;
	/// OpenCNC (rules 4, E258 12-14, the fourth cycle's no. 8 RAM_COLLIDE_FIRE: WP16, R51-68 = R51C-68-1 / -2, 7C8940 the MovementSpecialPower's
	/// collide interface, E2) a contact the partition reports between obj and other (PartitionContactList::processContactList, both ways):
	/// obj's ram, if armed for contacts (its target a unit, the new way), takes it (ra3Contact); nothing while no ram is armed
	static void ra3OnContact(Object *obj, Object *other);
	/// (E258, RAM_COLLIDE_FIRE) a Red Alert 3 game of rules 4, GGC_RA3_RAM_COLLIDE_FIRE_OLD not 1
	static Bool ra3RamCollideFireOn();
	/// OpenCNC (rules 4, E269 12-16, the fifth cycle's no. 5 "the King Oni's ram and the bridge parts") its switches, each a Red Alert 3
	/// game of rules 4 and its GGC_RA3_*_OLD not 1: GGC_RA3_RAM_MOVE_OBJECT_OLD (the move to the object, the object ignored; the ends
	/// without an idle order), GGC_RA3_RAM_BOUNCE_OLD (the back-off at the 4th contact), GGC_RA3_RAM_CONTACT_PAIR_OLD (its own pair
	/// tested each frame, one contact a pair a frame)
	static Bool ra3RamMoveObjectOn();
	static Bool ra3RamBounceOn();
	static Bool ra3RamContactPairOn();
	/// (E269, RAM_CONTACT_PAIR; R52A-7: 9980E0 tests each pair once a frame, 6FBE70(other, 2), E2 + E3 t52e's 44.8 / 43.7 / 36.5; D0 3-B: our
	/// partition's cells bring the pair in late or never) after the partition's contacts (PartitionManager::update): each armed ram whose
	/// target was not reported this frame tests its own pair (ra3PairMeets) and takes the contact. Nothing while no ram is armed
	static void ra3SweepRams();

private:
	enum State { STATE_IDLE, STATE_MOVING, STATE_BUSY };

	void apply( Bool on );
	void endMovement();
	void ra3Contact(Object *other);	///< (rules 4, E258 12-14, RAM_COLLIDE_FIRE) a contact with other while it rams
	void ra3Arm(Bool on);	///< (E258) armed for contacts or not (counted in s_ra3Rams)
	static Int s_ra3Rams;	///< (E258) the rams armed for contacts now (0: the partition's contacts not looked at)

	Int m_state;
	ObjectID m_target;
	Coord3D m_targetPos;
	UnsignedInt m_stateEnd;     ///< frame the movement or the busy time ends
	UnsignedInt m_nextOrder;    ///< (targeted) from this frame, if it stands still it is blocked
	Bool m_ordered;             ///< (targeted) told where to go
	Bool m_ra3Counted = FALSE;	///< (rules 4, E258 12-14, RAM_COLLIDE_FIRE) armed for contacts (saved, version 2)
	Bool m_ra3Fire = FALSE;	///< (E258) its one shot still to come (the module's +0x7E)
	Int m_ra3Hits = 0;	///< (E258) its contacts with its target so far (the module's +0x80)
	// OpenCNC (rules 4, E269 12-16, the fifth cycle's no. 5)
	Bool ra3MovesToObject() const;	///< (RAM_MOVE_OBJECT) armed, the new way, its target a living unit (not a STRUCTURE: STAND-IN, the HEAD's)
	void ra3Bounce();	///< (RAM_BOUNCE) 7C8A46-7C8B50: thrown back before the 4th contact's idle order and end
	Bool ra3PairMeets(Object *target);	///< (RAM_CONTACT_PAIR) its shape and its target's meet, or the contact bound holds
	UnsignedInt m_ra3ContactFrame = 0;	///< (RAM_CONTACT_PAIR) the frame of its last contact taken (a frame's own: not saved)
	Bool m_ra3EndNoIdle = FALSE;	///< (RAM_MOVE_OBJECT) set by update just before endMovement: this end gives no idle order (not saved)
	ObjectID m_ra3ArmedID = INVALID_ID;	///< (RAM_CONTACT_PAIR) its object's ID in s_ra3RamIDs while armed (made again by ra3Arm at a load)
	static std::vector<ObjectID> s_ra3RamIDs;	///< (RAM_CONTACT_PAIR) the armed rams' objects, by ID (ra3SweepRams)
};
