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
// CC3HordeTransportContain.h -- OpenCNC (Command & Conquer 3, Kane's Wrath: multi-game 1.3.8): a transport that takes
// infantry squads (the games' HordeTransportContain: the GDI APC, the Ox and Nod transports).
//
// The engine's TransportContain with its fields (the import writes the games' module as this one), and the squads'
// members going with their squads (CC3Horde.h):
//   - a squad gets in taking the slots its TransportSlotCount says; its members get in with it (CC3HordeContain::
//     membersIn) and take none: what is inside, as the transport counts it (how full it is, its pips), is the squads and
//     the units of their own;
//   - an order to everyone to get out goes to those alone: when a squad gets out its members come out with it
//     (CC3HordeContain::membersOut) and go back to their places;
//   - passengers that may fire from it (CAN_ATTACK): each member fires from inside; killing the passengers when it dies
//     (KillPassengersOnDeath): the members die, so their squad goes.
//
//   Behavior = CC3HordeTransportContain ModuleTag_RA3Contain
//     Slots = 1
//     PassengerFilter = ANY +INFANTRY
//     PassengersAllowedToFire = Yes
//     DamagePercentToUnits = 100%
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/TransportContain.h"

//-------------------------------------------------------------------------------------------------
class CC3HordeTransportContain : public TransportContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3HordeTransportContain, "CC3HordeTransportContain" )
	MAKE_STANDARD_MODULE_MACRO( CC3HordeTransportContain )

public:
	CC3HordeTransportContain( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's module of this kind, if it has one
	static CC3HordeTransportContain *of(const Object *obj);
	/// whether the object is a squad's member (it takes no slot: its squad does)
	static Bool isSquadMember(const Object *obj);

	/// what is inside, the squads' members left out
	virtual UnsignedInt getContainCount() const override;
	/// a member: when its squad is in it (5F0AED)
	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;
	/// a squad: its members first (63FB68)
	virtual void exitObjectViaDoor( Object *exitObj, ExitDoorType exitDoor ) override;
	virtual void onContaining( Object *obj, Bool wasSelected ) override;
	virtual void onRemoving( Object *obj ) override;
	/// everyone out: the squads and the units of their own (the members go with their squads)
	virtual void orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly ) override;

protected:
	virtual Bool isSpecificRiderFreeToExit( Object *obj ) override;
};
