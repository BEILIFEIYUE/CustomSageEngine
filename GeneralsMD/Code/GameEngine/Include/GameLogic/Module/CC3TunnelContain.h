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
// CC3TunnelContain.h -- OpenCNC (Command & Conquer 3, Kane's Wrath: multi-game 1.3.16b): the subway (the games'
// TunnelContain: SubwayNode).
//
// The engine's tunnel network (TunnelContain: one list for all of a player's tunnels, in at one, out at any) the
// games' way:
//   - who may get in: its PassengerFilter and who owns it (OpenContain's rules: the owner's own units only), not every
//     unit but aircraft;
//   - how many: its ContainMax, the squads' members left out (they go with their squads: CC3Horde.h);
//   - no healing inside;
//   - everyone out at one station: the squads and the units of their own, the members with their squads, out of that
//     one (wherever they got in);
//   - the last station of a network destroyed or taken: those inside come out of it alive (EjectPassengersOnDeath),
//     no cave-in;
//   - out at its ExitOffset (in its own frame), on foot from its middle (the stations have no ExitStart / ExitEnd bones:
//     OpenContain's way out ends in their middle, inside the building).
//
//   Behavior = CC3TunnelContain ModuleTag_RA3Contain
//     ContainMax = 3
//     PassengerFilter = ANY +INFANTRY +CAVALRY +BANNER -MONSTER -COMBO_HORDE -SUMMONED
//     AllowAlliesInside = No
//     AllowEnemiesInside = No
//     AllowNeutralInside = No
//     AllowOwnPlayerInsideOverride = Yes
//     ExitOffset = X:80 Y:0 Z:0
//   End
// ---------------------------------------------------------------------------

#pragma once

#include "GameLogic/Module/TunnelContain.h"

//-------------------------------------------------------------------------------------------------
class CC3TunnelContainModuleData : public TunnelContainModuleData
{
public:
	Coord3D m_exitOffset;	///< where they come out, from its middle, turned as it is (ExitOffset)

	Coord3D m_entryPosition;	///< where one gets in and comes out at (as a garrison's: CC3HordeGarrisonContain.h)
	UnsignedInt m_exitDelay;	///< frames between two that come out

	CC3TunnelContainModuleData() : m_exitDelay(0)
	{
		m_entryPosition.zero();
		m_exitOffset.zero();
	}

	static void buildFieldParse( MultiIniFieldParse &p )
	{
		TunnelContainModuleData::buildFieldParse( p );
		static const FieldParse dataFieldParse[] =
		{
			{ "ExitOffset", INI::parseCoord3D, nullptr, offsetof( CC3TunnelContainModuleData, m_exitOffset ) },
			{ "EntryPosition", INI::parseCoord3D, nullptr, offsetof( CC3TunnelContainModuleData, m_entryPosition ) },
			{ "ExitDelayFrames", INI::parseUnsignedInt, nullptr, offsetof( CC3TunnelContainModuleData, m_exitDelay ) },
			{ nullptr, nullptr, nullptr, 0 }
		};
		p.add( dataFieldParse );
	}
};

//-------------------------------------------------------------------------------------------------
class CC3TunnelContain : public TunnelContain
{
	MEMORY_POOL_GLUE_WITH_USERLOOKUP_CREATE( CC3TunnelContain, "CC3TunnelContain" )
	MAKE_STANDARD_MODULE_MACRO_WITH_MODULE_DATA( CC3TunnelContain, CC3TunnelContainModuleData )

public:
	CC3TunnelContain( Thing *thing, const ModuleData *moduleData );
	// virtual destructor prototype provided by memory pool declaration

	/// the object's module of this kind, if it has one
	static CC3TunnelContain *of(const Object *obj);

	virtual Bool isValidContainerFor( const Object *obj, Bool checkCapacity ) const override;
	/// what is inside the network, the squads' members left out
	virtual UnsignedInt getContainCount() const override;
	virtual Int getContainMax() const override;
	virtual void onContaining( Object *obj, Bool wasSelected ) override;
	virtual void onRemoving( Object *obj ) override;
	/// everyone in the network out of this one: the squads and the units of their own (the members go with their squads)
	virtual void orderAllPassengersToExit( CommandSourceType commandSource, Bool instantly ) override;
	/// out at its ExitOffset
	virtual void exitObjectViaDoor( Object *exitObj, ExitDoorType exitDoor ) override;
	virtual Bool isExitBusy() const override;
	virtual void onDie( const DamageInfo *damageInfo ) override;
	virtual void onCapture( Player *oldOwner, Player *newOwner ) override;
	virtual UpdateSleepTime update() override;

private:
	UnsignedInt m_exitBusyUntil;

	/// everyone in the network the player has (this the last station of it) out of this one, now
	void ejectAll( Player *owner );
	/// one out of it (in the world at its middle): on foot to its way out
	void walkOut( Object *obj );
};
