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
// CC3Combine.h -- OpenCNC (Command & Conquer 3, Kane's Wrath: multi-game 1.3.17c1): buzzers on Scrin vehicles.
//
// CC3CombineUpdate (the games' CombineSpecialPower, on the buzzers; the order goes to its power's SpecialAbility, which
// leaves it to this update: UpdateModuleStartsAttack): used at a unit its Filter takes (the power template's ObjectFilter:
// the player's Seeker, Gun Walker, Devourer, Corrupter, Annihilator Tripod) that can uncombine (CC3UncombineSpecialPower) and
// has none combined with it, the buzzers go to it (holding their fire) and, within CloseEnough of its edge, combine: from then on they are where
// the vehicle is (each frame), with the status COMBINED_ATTACHED (their weapon for it: RA3WeaponStatuses) and the model
// condition COMBINED_CHILD, not to be selected, targeted (MASKED) or bumped into, and they hold their position (the stance:
// what is in their weapon's range from the vehicle); the vehicle has COMBINED_PARENT (its model shows the swarm). They let go when the vehicle uncombines or dies (alive: put down next to
// it).
//
//   Behavior = CC3CombineUpdate ModuleTag_CC3Combine
//     SpecialPowerTemplate = CC3_SpecialPowerCombineWithUnit
//     Filter = NONE SAME_PLAYER +THING:CC3_AlienSeekerTank +THING:CC3_AlienGunWalker ...
//   End
//
// CC3UncombineSpecialPower (UncombineSpecialPower, on the vehicles): the buzzers combined with it let go.
//
//   Behavior = CC3UncombineSpecialPower ModuleTag_CC3Uncombine
//     SpecialPowerTemplate = CC3_SpecialPowerUncombineWithUnit
//     StartsReady = Yes
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/SpecialPowerModule.h"
#include "GameLogic/Module/SpecialPowerUpdateModule.h"
#include "GameLogic/WeaponEffect.h"

//-------------------------------------------------------------------------------------------------
class CC3CombineUpdateModuleData : public UpdateModuleData
{
public:
	const SpecialPowerTemplate *m_specialPowerTemplate = nullptr;
	WeaponObjectFilter m_filter;
	Real m_closeEnough = 20.0f;	///< from the vehicle's edge

	CC3CombineUpdateModuleData() {}
	static void buildFieldParse(MultiIniFieldParse &p);
};

//-------------------------------------------------------------------------------------------------
class CC3CombineUpdate : public SpecialPowerUpdateModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3CombineUpdate, "CC3CombineUpdate" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3CombineUpdate, CC3CombineUpdateModuleData )

public:
	CC3CombineUpdate( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static CC3CombineUpdate *of( const Object *obj );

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
	virtual Bool isPowerCurrentlyInUse( const CommandButton * = nullptr ) const override { return m_state == STATE_APPROACH; }

	virtual UpdateSleepTime update() override;
	virtual DisabledMaskType getDisabledTypesToProcess() const override { return DISABLEDMASK_ALL; }
	virtual void onDelete() override;

	/// the vehicle it is combined with (INVALID_ID: none)
	ObjectID getParent() const { return m_state == STATE_COMBINED ? m_target : INVALID_ID; }
	/// it lets go of its vehicle (put down next to it)
	void uncombine();

private:
	enum { STATE_IDLE, STATE_APPROACH, STATE_COMBINED };

	/// whether it may combine with that vehicle now
	Bool mayCombineWith( const Object *vehicle ) const;
	void combine( Object *vehicle );
	/// the statuses and conditions of being combined, on or off (on the vehicle too, if there is one)
	void setCombined( Object *vehicle, Bool on );

	Int m_state;
	ObjectID m_target;		///< the vehicle it goes to, or is combined with
	UnsignedInt m_nextMove;	///< (approaching) when it is sent on again
	Int m_savedStance;		///< its stance before (on its way it holds its fire, combined its position)
};

//-------------------------------------------------------------------------------------------------
class CC3UncombineSpecialPower : public SpecialPowerModule
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3UncombineSpecialPower, "CC3UncombineSpecialPower" )
	MAKE_STANDARD_MODULE_MACRO( CC3UncombineSpecialPower )

public:
	CC3UncombineSpecialPower( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's, if it has one
	static CC3UncombineSpecialPower *of( const Object *obj );

	virtual void doSpecialPower( UnsignedInt commandOptions ) override;

	/// the buzzers combined with it (INVALID_ID: none)
	ObjectID getChild() const;
	void setChild( ObjectID child ) { m_child = child; }

private:
	ObjectID m_child;
};
